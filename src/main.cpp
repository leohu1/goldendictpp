#include <QApplication>
#include <QLocale>
#include <QTranslator>
#include <QEventLoop>
#include <QThread>
#include <QElapsedTimer>
#include <QTimer>
#include <QSharedPointer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>
#include <QSharedPointer>

#include "bridge/aquaapp.h"
#include "bridge/chipdraghelper.h"
#include "bridge/aquatheme.h"
#include "bridge/favoritescontroller.h"
#include "bridge/historycontroller.h"
#include "semantic/semanticsearch.h"
#include "bridge/lookupcontroller.h"
#include "bridge/settingspath.h"

#ifdef GDPP_WITH_GDCCORE
#include <QQuickWebEngineProfile>
#include <QWebEngineUrlScheme>
#include "dict/gdcore/bres_scheme_handler.h"
#endif
#include "core/articlehtml.h"
#include "core/dictlibrary.h"
#include "dict/mdict/mdict.h"

#ifdef GDPP_WITH_WEBENGINE
#include <QtWebEngineQuick/QtWebEngineQuick>
#endif

namespace {

int grabAndSave(QQuickWindow *window, const QString &path)
{
    const QImage image = window->grabWindow();
    if (image.isNull() || !image.save(path, "PNG")) {
        fprintf(stderr, "grab FAILED (%dx%d) -> %s\n", image.width(), image.height(),
                qPrintable(path));
        fflush(stderr);
        return 4;
    }
    fprintf(stdout, "grab %dx%d -> %s\n", image.width(), image.height(), qPrintable(path));
    fprintf(stdout, "theme dark=%d materials=%d dicts=%d/%d\n",
            int(window->property("darkMode").toBool()),
            int(window->property("materialsOn").toBool()),
            window->property("dictsOn").toInt(), window->property("dictsTotal").toInt());
    fflush(stdout);
    return 0;
}

QQuickWindow *findWindowByTitle(const QString &title)
{
    for (auto *w : QGuiApplication::allWindows()) {
        auto *qw = qobject_cast<QQuickWindow *>(w);
        if (qw && qw->isVisible() && qw->title() == title)
            return qw;
    }
    return nullptr;
}

QString defaultLogPath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
        .filePath(QStringLiteral("aqua-smoke.log"));
}

void fileMessageHandler(QtMsgType type, const QMessageLogContext &, const QString &message)
{
    const char *level = "info";
    switch (type) {
    case QtDebugMsg:
        level = "debug";
        break;
    case QtInfoMsg:
        level = "info";
        break;
    case QtWarningMsg:
        level = "warn";
        break;
    case QtCriticalMsg:
        level = "critical";
        break;
    case QtFatalMsg:
        level = "fatal";
        break;
    }
    const QString path = qEnvironmentVariable("AQUA_LOG", defaultLogPath());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        QTextStream out(&file);
        out << level << ": " << message << '\n';
    }
    if (type != QtDebugMsg && type != QtInfoMsg)
        fprintf(stderr, "%s: %s\n", level, qPrintable(message));
}

} // namespace

int main(int argc, char *argv[])
{
    qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");

    const bool smoke = qEnvironmentVariableIsSet("AQUA_SMOKE");
    if (smoke) {
        if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
            qputenv("QT_QPA_PLATFORM", "offscreen");
        if (qEnvironmentVariable("QT_QPA_PLATFORM") == QLatin1String("offscreen"))
            qputenv("QSG_RHI_BACKEND", "software");
        qputenv("AQUA_MATERIALS", "0");
#ifdef GDPP_WITH_WEBENGINE
        qputenv("QTWEBENGINE_CHROMIUM_FLAGS",
                "--no-sandbox --disable-gpu --disable-gpu-compositing --disable-dev-shm-usage");
#endif
    }

    // File logging also works for interactive runs: AQUA_LOG=<path> alone is
    // enough to capture qDebug/qWarning output.
    if (smoke || qEnvironmentVariableIsSet("AQUA_LOG"))
        qInstallMessageHandler(fileMessageHandler);

    // QtWebEngineQuick::initialize() must run before QApplication is created.
    // MDD resources are inlined as data: URIs while page HTML is built (see
    // DictLibrary), so no custom bres:// scheme is registered here: Chromium
    // blocks custom-scheme sub-resources for file:// documents, which is how
    // loadHtml() renders the article.
#ifdef GDPP_WITH_WEBENGINE
    QtWebEngineQuick::initialize();
#endif

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Aqua"));
    QApplication::setOrganizationName(QStringLiteral("GoldenDictPP"));
    QApplication::setApplicationVersion(QStringLiteral("0.2.0-m2"));


    AquaTheme theme;
    AquaApp meta;
    // Language: load the bundled translation before the QML engine starts.
    QTranslator aquaTranslator;
    {
        if (qEnvironmentVariableIsSet("AQUA_LANG"))
            meta.setLanguage(qEnvironmentVariable("AQUA_LANG"));
        const QString setting = meta.language();
        QString locale = setting;
        if (locale == QLatin1String("system"))
            locale = QLocale::system().name();
        if (locale.startsWith(QLatin1String("en"), Qt::CaseInsensitive)) {
            const QString qm = QCoreApplication::applicationDirPath()
                + QStringLiteral("/translations/aqua_en_US.qm");
            if (aquaTranslator.load(qm))
                QCoreApplication::installTranslator(&aquaTranslator);
            else
                fprintf(stderr, "[aqua] translation not found: %s\n", qUtf8Printable(qm));
        }
    }

    DictLibrary library;
    LookupController lookup(&library, &theme);
    // The scan popup keeps its own lookup state so selecting a word in
    // another application does not change the main window's query/history.
    LookupController scanLookup(&library, &theme);
    HistoryController history;
    FavoritesController favorites;
    SemanticSearch semantic(&library);
    ChipDragHelper chipDrag;
    lookup.setSemanticSearch(&semantic);
    scanLookup.setSemanticSearch(&semantic);

    QObject::connect(&lookup, &LookupController::searched, &history,
                     [&lookup, &history](const QString &word) {
                         history.add(word, qMax(1, lookup.sectionCount()));
                     });

    // AQUA_FAV=<word> : add a favorite (test hook).
    if (qEnvironmentVariableIsSet("AQUA_FAV"))
        favorites.toggle(qEnvironmentVariable("AQUA_FAV"));
    // AQUA_EXPORT=history|favorites : export to Markdown and print the path.
    if (qEnvironmentVariableIsSet("AQUA_EXPORT")) {
        const QString which = qEnvironmentVariable("AQUA_EXPORT");
        const QString path = (which == QLatin1String("favorites")) ? favorites.exportToFile()
                                                                  : history.exportToFile();
        fprintf(stdout, "EXPORT %s -> <%s>\n", qUtf8Printable(which), qUtf8Printable(path));
        fflush(stdout);
    }

    // AQUA_PATHS=1 : print dictionary paths and the active group (test hook).
    if (qEnvironmentVariableIsSet("AQUA_PATHS")) {
        fprintf(stdout, "PATHS activeGroup=<%s> groups=<%s>\n",
                qUtf8Printable(library.activeGroup()),
                qUtf8Printable(library.groupNames().join(QLatin1Char('|'))));
        const auto groupMembers = library.groupMembers(library.activeGroup());
        for (const QString &m : groupMembers)
            fprintf(stdout, "  GROUPMEMBER <%s>\n", qUtf8Printable(m));
        const QStringList paths = library.dictionaryPaths();
        for (int i = 0; i < paths.size() && i < 4; ++i)
            fprintf(stdout, "  DICTPATH <%s>\n", qUtf8Printable(paths.at(i)));
        for (int i = 0; i < paths.size(); ++i) {
            if (groupMembers.contains(paths.at(i)))
                fprintf(stdout, "  MATCH <%s>\n", qUtf8Printable(paths.at(i)));
        }
        fflush(stdout);
        _exit(0);
    }

    // AQUA_QUERY=<text> : run a dictionary lookup and report sections (test hook).
    if (qEnvironmentVariableIsSet("AQUA_QUERY")) {
        const QString q = qEnvironmentVariable("AQUA_QUERY");
        const QVector<ArticleSection> sections = library.lookup(q);
        fprintf(stdout, "QUERY <%s> sections=%d html=%d\n", qUtf8Printable(q),
                int(sections.size()),
                int(sections.isEmpty() ? 0 : sections.first().html.size()));
        for (const ArticleSection &s : sections)
            fprintf(stdout, "  dict=%s tag=%s audio=%s\n", qUtf8Printable(s.dictName),
                    qUtf8Printable(s.tag), qUtf8Printable(s.audioUrl));
        if (!sections.isEmpty() && sections.first().html.contains(QLatin1String("lookup-note"))) {
            const int at = sections.first().html.indexOf(QLatin1String("已按"));
            fprintf(stdout, "  NOTE %s\n",
                    at >= 0 ? qUtf8Printable(sections.first().html.mid(at, 40))
                            : "present");
        }
        fflush(stdout);
        _exit(0);
    }
    // AQUA_SUGGEST=<prefix> : print ranked suggestions (test hook).
    if (qEnvironmentVariableIsSet("AQUA_SUGGEST")) {
        const QStringList list = library.suggestions(qEnvironmentVariable("AQUA_SUGGEST"), 8);
        fprintf(stdout, "SUGGEST <%s> ->", qUtf8Printable(qEnvironmentVariable("AQUA_SUGGEST")));
        for (const QString &w : list)
            fprintf(stdout, " [%s]", qUtf8Printable(w));
        fprintf(stdout, "\n");
        fflush(stdout);
        _exit(0);
    }

    // AQUA_RESOLVE=<url> : print how an article link would be resolved.
    if (qEnvironmentVariableIsSet("AQUA_RESOLVE")) {
        const QString url = qEnvironmentVariable("AQUA_RESOLVE");
        const QVariantMap r = meta.resolveArticleLink(url);
        fprintf(stdout, "RESOLVE <%s> action=<%s> word=<%s> anchor=<%s>\n",
                qUtf8Printable(url), qUtf8Printable(r.value(QStringLiteral("action")).toString()),
                qUtf8Printable(r.value(QStringLiteral("word")).toString()),
                qUtf8Printable(r.value(QStringLiteral("anchor")).toString()));
        fflush(stdout);
        _exit(0);
    }

    // Semantic search test hooks (optional ONNX package / online embeddings).
    if (qEnvironmentVariableIsSet("AQUA_SEMANTIC_DIR"))
        semantic.setModelDir(qEnvironmentVariable("AQUA_SEMANTIC_DIR"));
    if (qEnvironmentVariableIsSet("AQUA_SEMANTIC_MAX"))
        semantic.setVocabularyLimit(qEnvironmentVariableIntValue("AQUA_SEMANTIC_MAX"));
    if (qEnvironmentVariableIsSet("AQUA_SEMANTIC_ENDPOINT"))
        semantic.setEndpoint(qEnvironmentVariable("AQUA_SEMANTIC_ENDPOINT"));
    if (qEnvironmentVariableIsSet("AQUA_SEMANTIC_PASSWORD"))
        semantic.setApiKey(qEnvironmentVariable("AQUA_SEMANTIC_PASSWORD"));
    if (qEnvironmentVariableIsSet("AQUA_SEMANTIC_PROVIDER"))
        semantic.setProvider(qEnvironmentVariable("AQUA_SEMANTIC_PROVIDER"));
    if (qEnvironmentVariableIsSet("AQUA_SEMANTIC_TEST")) {
        semantic.testConnection();
        QElapsedTimer wait;
        wait.start();
        while (semantic.testing() && wait.elapsed() < 90000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            QThread::msleep(50);
        }
        fprintf(stdout, "SEMANTIC test -> %s\n", qUtf8Printable(semantic.lastMessage()));
        fflush(stdout);
        _exit(0);
    }
    if (qEnvironmentVariableIsSet("AQUA_SEMANTIC_BUILD")) {
        semantic.buildIndex();
        QElapsedTimer buildTimer;
        buildTimer.start();
        const int cancelAfterMs = qEnvironmentVariableIntValue("AQUA_SEMANTIC_CANCEL_MS");
        bool cancelRequested = false;
        while (semantic.busy()) {
            if (cancelAfterMs > 0 && !cancelRequested && buildTimer.elapsed() >= cancelAfterMs) {
                semantic.cancel();
                cancelRequested = true;
            }
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            QThread::msleep(50);
        }
        fprintf(stdout, "SEMANTIC build -> %s\n", qUtf8Printable(semantic.lastMessage()));
        fflush(stdout);
    }
    if (qEnvironmentVariableIsSet("AQUA_SEMANTIC_QUERY")) {
        const QString query = qEnvironmentVariable("AQUA_SEMANTIC_QUERY");
        QElapsedTimer timer;
        timer.start();
        const QStringList words = semantic.search(query, 12);
        fprintf(stdout, "SEMANTIC <%s> %.1f ms ->", qUtf8Printable(query),
                double(timer.nsecsElapsed()) / 1e6);
        for (const QString &word : words)
            fprintf(stdout, " [%s]", qUtf8Printable(word));
        fprintf(stdout, "\n");
        fflush(stdout);
        if (qEnvironmentVariableIsSet("AQUA_SEMANTIC_REPEAT")) {
            for (int round = 1; round <= 3; ++round) {
                timer.restart();
                semantic.search(query, 12);
                fprintf(stdout, "SEMANTIC repeat %d: %.1f ms\n", round,
                        double(timer.nsecsElapsed()) / 1e6);
            }
            fflush(stdout);
        }
    }
    if (qEnvironmentVariableIsSet("AQUA_SEMANTIC_BUILD")
        || qEnvironmentVariableIsSet("AQUA_SEMANTIC_QUERY"))
        _exit(0);

    // AQUA_REGEX=<pattern> : regex headword search across dictionaries.
    if (qEnvironmentVariableIsSet("AQUA_REGEX")) {
        const QString pattern = qEnvironmentVariable("AQUA_REGEX");
        QElapsedTimer timer;
        timer.start();
        const QVariantList grouped = library.regexSearch(pattern, 20);
        fprintf(stdout, "REGEX <%s> %.1f ms dicts=%lld\n", qUtf8Printable(pattern),
                double(timer.nsecsElapsed()) / 1e6, (long long)grouped.size());
        for (const QVariant &item : grouped) {
            const QVariantMap map = item.toMap();
            const QStringList words = map.value(QStringLiteral("words")).toStringList();
            fprintf(stdout, "  dict=<%s> hits=%lld first=<%s>\n",
                    qUtf8Printable(map.value(QStringLiteral("dict")).toString()),
                    (long long)words.size(),
                    qUtf8Printable(words.mid(0, 8).join(QLatin1String(" | "))));
        }
        fflush(stdout);
        _exit(0);
    }
    // AQUA_FUZZY=<word> : typo-tolerant headword search.
    if (qEnvironmentVariableIsSet("AQUA_FUZZY")) {
        const QString word = qEnvironmentVariable("AQUA_FUZZY");
        QElapsedTimer timer;
        timer.start();
        const QVariantList grouped = library.fuzzySearch(word, 10);
        fprintf(stdout, "FUZZY <%s> %.1f ms dicts=%lld\n", qUtf8Printable(word),
                double(timer.nsecsElapsed()) / 1e6, (long long)grouped.size());
        for (const QVariant &item : grouped) {
            const QVariantMap map = item.toMap();
            const QStringList words = map.value(QStringLiteral("words")).toStringList();
            fprintf(stdout, "  dict=<%s> hits=%lld first=<%s>\n",
                    qUtf8Printable(map.value(QStringLiteral("dict")).toString()),
                    (long long)words.size(),
                    qUtf8Printable(words.mid(0, 8).join(QLatin1String(" | "))));
        }
        fflush(stdout);
        _exit(0);
    }

    // AQUA_HOTKEY="Ctrl+Alt+J" : set the global scan hotkey (test hook).
    if (qEnvironmentVariableIsSet("AQUA_HOTKEY")) {
        const QString seq = qEnvironmentVariable("AQUA_HOTKEY");
        fprintf(stdout, "HOTKEY set=<%s> ok=%d current=<%s>\n", qUtf8Printable(seq),
                int(meta.setScanHotkey(seq)), qUtf8Printable(meta.scanHotkey()));
        fflush(stdout);
    }
    // AQUA_DOUBLE_COPY=1|0 : enable/disable the Ctrl+C+C trigger (test hook).
    if (qEnvironmentVariableIsSet("AQUA_DOUBLE_COPY"))
        meta.setDoubleCopyEnabled(qEnvironmentVariable("AQUA_DOUBLE_COPY") != QLatin1String("0"));

    // AQUA_CACHE_INFO=1 [+ AQUA_CLEAR_CACHE=1] : print/clear regenerable caches.
    if (qEnvironmentVariableIsSet("AQUA_CACHE_INFO")) {
        fprintf(stdout, "CACHE before: %s | %s | %s\n",
                qUtf8Printable(library.headwordCacheText()),
                qUtf8Printable(library.fullTextIndexText()),
                qUtf8Printable(semantic.indexInfo()));
        if (qEnvironmentVariableIsSet("AQUA_CLEAR_CACHE")) {
            library.clearHeadwordCache();
            semantic.clearIndex();
            fprintf(stdout, "CACHE after: %s | %s | %s\n",
                    qUtf8Printable(library.headwordCacheText()),
                    qUtf8Printable(library.fullTextIndexText()),
                    qUtf8Printable(semantic.indexInfo()));
        }
        fflush(stdout);
        _exit(0);
    }

    // AQUA_TEST_ADD_FOLDER=file:///path : simulate "add folder" with a QML URL,
    // so the FolderDialog code path can be verified headlessly.
    if (qEnvironmentVariableIsSet("AQUA_TEST_ADD_FOLDER")) {
        library.addFolder(qEnvironmentVariable("AQUA_TEST_ADD_FOLDER"));
        // The scan now runs on a worker thread; wait for it so tests/hooks that
        // run right after the add still see the final dictionary list.
        QElapsedTimer wait;
        wait.start();
        while (library.scanning() && wait.elapsed() < 120000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            QThread::msleep(20);
        }
        fprintf(stdout, "ADD_FOLDER done dicts=%d status=<%s> %.0f ms\n",
                library.totalCount(), qUtf8Printable(library.scanStatus()),
                double(wait.elapsed()));
        fflush(stdout);
        // Verify dictionaries loaded on the worker thread are usable afterwards.
        if (qEnvironmentVariableIsSet("AQUA_TEST_ADD_FOLDER_QUERY")) {
            const QString word = qEnvironmentVariable("AQUA_TEST_ADD_FOLDER_QUERY");
            const QVector<ArticleSection> sections = library.lookup(word);
            fprintf(stdout, "ADD_FOLDER query <%s> sections=%lld first=<%s>\n",
                    qUtf8Printable(word), (long long)sections.size(),
                    sections.isEmpty() ? "" : qUtf8Printable(sections.first().dictName));
            fflush(stdout);
        }
    }
    // AQUA_TEST_ADD_FOLDER_UI=<path> : add a folder after the UI is up and report
    // how long the UI thread was blocked (should now be ~0 with async scanning).
    if (qEnvironmentVariableIsSet("AQUA_TEST_ADD_FOLDER_UI")) {
        const QString folder = qEnvironmentVariable("AQUA_TEST_ADD_FOLDER_UI");
        QTimer::singleShot(3000, &library, [&library, folder] {
            struct Prof { QElapsedTimer gap; QTimer probe; qint64 maxGapMs = 0; };
            auto prof = QSharedPointer<Prof>::create();
            prof->gap.start();
            prof->probe.setInterval(10);
            QObject::connect(&prof->probe, &QTimer::timeout, [prof] {
                const qint64 now = prof->gap.restart();
                if (now > prof->maxGapMs)
                    prof->maxGapMs = now;
            });
            prof->probe.start();
            QElapsedTimer add;
            add.start();
            library.addFolder(folder);
            const double addMs = double(add.nsecsElapsed()) / 1e6;
            if (qEnvironmentVariableIsSet("AQUA_TEST_CANCEL_SCAN_MS")) {
                const int cancelMs = qEnvironmentVariableIntValue("AQUA_TEST_CANCEL_SCAN_MS");
                QTimer::singleShot(cancelMs, &library, [&library] {
                    library.cancelScan();
                });
            }
            QElapsedTimer total;
            total.start();
            QTimer *poll = new QTimer(&library);
            poll->setInterval(100);
            QObject::connect(poll, &QTimer::timeout, [&library, prof, addMs, total, folder, poll] {
                if (library.scanning() && total.elapsed() < 60000)
                    return;
                poll->stop();
                fprintf(stderr,
                        "[uiprof] addFolder(ui) %.1f ms, max gap %.0f ms, scan+commit %.0f ms, dicts=%d\n",
                        addMs, double(prof->maxGapMs), double(total.elapsed()),
                        library.totalCount());
                fflush(stderr);
            });
            poll->start();
        });
    }

    // AQUA_DICTBAR="collapsed,expanded" : set dictionary-bar heights (test hook).
    if (qEnvironmentVariableIsSet("AQUA_DICTBAR")) {
        const QStringList parts = qEnvironmentVariable("AQUA_DICTBAR").split(QLatin1Char(','));
        if (parts.size() == 2) {
            meta.setDictBarCollapsedHeight(parts.at(0).toInt());
            meta.setDictBarExpandedHeight(parts.at(1).toInt());
        }
    }

    // AQUA_MAKE_GROUP="名称:路径1|路径2" : create/populate a group (test hook).
    if (qEnvironmentVariableIsSet("AQUA_MAKE_GROUP")) {
        const QString spec = qEnvironmentVariable("AQUA_MAKE_GROUP");
        const int colon = spec.indexOf(QLatin1Char(':'));
        if (colon > 0) {
            const QString name = spec.left(colon);
            const QStringList paths = spec.mid(colon + 1).split(QLatin1Char('|'), Qt::SkipEmptyParts);
            library.createGroup(name);
            for (const QString &p : paths)
                library.setGroupMember(name, p, true);
        }
    }
    if (qEnvironmentVariableIsSet("AQUA_SET_GROUP"))
        library.setActiveGroup(qEnvironmentVariable("AQUA_SET_GROUP"));
    if (qEnvironmentVariableIsSet("AQUA_MOVE_DICT")) {
        const QStringList parts = qEnvironmentVariable("AQUA_MOVE_DICT").split(QLatin1Char(','));
        if (parts.size() == 2)
            library.moveDictionary(parts.at(0).toInt(), parts.at(1).toInt());
    }

    // AQUA_DIAG=1: print what the dictionary library could load, then exit.
    if (qEnvironmentVariableIsSet("AQUA_DIAG")) {
        {
            QSettings probe(aquaSettingsPath(), QSettings::IniFormat);
            probe.setValue(QStringLiteral("diag/probe"), 123);
            probe.sync();
            fprintf(stdout, "settings status=%d file=%s\n", int(probe.status()),
                    qPrintable(probe.fileName()));
            fprintf(stdout, "settings dictFolders=<%s>\n",
                    qPrintable(probe.value(QStringLiteral("dictFolders")).toStringList().join(
                        QLatin1String(" | "))));
        }
        fprintf(stdout, "%s\n", qPrintable(mdictRipemdSelfTest()));
        fprintf(stdout, "GROUP names=<%s> active=<%s>\n",
                qPrintable(library.groupNames().join(QLatin1String(" | "))),
                qPrintable(library.activeGroup()));
        {
            const QStringList order = library.dictionaryPaths();
            QStringList head;
            for (int i = 0; i < order.size() && i < 5; ++i)
                head << QFileInfo(order.at(i)).fileName();
            fprintf(stdout, "ORDER first5=<%s>\n", qPrintable(head.join(QLatin1String(" | "))));
        }
        fprintf(stdout, "DIAG dicts=%d enabled=%d words=%d folders=%d\n",
                library.rowCount(), library.enabledCount(), library.totalWords(),
                int(library.folders().size()));
        fprintf(stdout, "FTS ready=%d total=%d indexing=%d progress=<%s>\n",
                library.ftsReadyCount(), library.ftsTotalCount(),
                library.ftsIndexing() ? 1 : 0, qUtf8Printable(library.ftsProgressText()));
        for (int i = 0; i < library.rowCount(); ++i) {
            const QModelIndex idx = library.index(i);
            fprintf(stdout, "  [%d] %s | %d words | %s\n", i + 1,
                    qPrintable(library.data(idx, DictLibrary::NameRole).toString()),
                    library.data(idx, DictLibrary::WordCountRole).toInt(),
                    qPrintable(library.data(idx, DictLibrary::PathRole).toString()));
        }
        const QString errors = library.lastError();
        if (!errors.isEmpty())
            fprintf(stdout, "ERRORS:\n%s\n", qPrintable(errors));
        fflush(stdout);
        _exit(0);
    }

    // AQUA_LINK_PROBE=<word> : classify article hyperlinks with the UI resolver.
    if (qEnvironmentVariableIsSet("AQUA_LINK_PROBE")) {
        const QVariantMap stats =
            library.linkStats(qEnvironmentVariable("AQUA_LINK_PROBE"), 20);
        fprintf(stdout, "LINK total=%d\n", stats.value(QStringLiteral("total")).toInt());
        const QVariantMap actions = stats.value(QStringLiteral("actions")).toMap();
        fprintf(stdout, "LINK actions:");
        for (auto it = actions.cbegin(); it != actions.cend(); ++it)
            fprintf(stdout, " %s=%d", qUtf8Printable(it.key()), it.value().toInt());
        fprintf(stdout, "\nLINK schemes:");
        const QVariantMap schemes = stats.value(QStringLiteral("schemes")).toMap();
        for (auto it = schemes.cbegin(); it != schemes.cend(); ++it)
            fprintf(stdout, " %s=%d", qUtf8Printable(it.key()), it.value().toInt());
        fprintf(stdout, "\n");
        for (const QString &s : stats.value(QStringLiteral("unknown")).toStringList())
            fprintf(stdout, "LINK unhandled: %s\n", qUtf8Printable(s));
        for (const QString &s : stats.value(QStringLiteral("ignored")).toStringList())
            fprintf(stdout, "LINK ignored: %s\n", qUtf8Printable(s));
        if (qEnvironmentVariableIsSet("AQUA_AUDIO_PROBE")) {
            const QString url = stats.value(QStringLiteral("firstAudio")).toString();
            fprintf(stdout, "LINK firstAudio=%s\n", qUtf8Printable(url));
            if (!url.isEmpty())
                fprintf(stdout, "LINK play=%d\n", int(library.playArticleSound(url)));
        }
        for (const QString &m : stats.value(QStringLiteral("mappings")).toStringList())
            fprintf(stdout, "LINK map: %s\n", qUtf8Printable(m));
        fprintf(stdout, "LINK firstWordLink=%s\n",
                qUtf8Printable(stats.value(QStringLiteral("firstWordLink")).toString()));
        fflush(stdout);
        _exit(0);
    }

    // AQUA_AUDIO_DEVICE=<name substring> : select the audio output device.
    if (qEnvironmentVariableIsSet("AQUA_AUDIO_DEVICE")) {
        const QString wanted = qEnvironmentVariable("AQUA_AUDIO_DEVICE");
        for (const QVariant &v : library.audioDevices()) {
            const QVariantMap m = v.toMap();
            if (wanted.isEmpty() || m.value(QStringLiteral("name")).toString().contains(wanted)) {
                library.setAudioDevice(m.value(QStringLiteral("id")).toString());
                break;
            }
        }
    }

    // AQUA_TEST_TONE=1 : play a synthesized tone through the chosen device, then exit.
    if (qEnvironmentVariableIsSet("AQUA_TEST_TONE")) {
        fprintf(stdout, "ENDPOINT before %s\n",
                qUtf8Printable(library.audioEndpointStatus()));
        fprintf(stdout, "TONE %s\n", qUtf8Printable(library.playTestTone()));
        fprintf(stdout, "ENDPOINT after %s\n",
                qUtf8Printable(library.audioEndpointStatus()));
        fflush(stdout);
        _exit(0);
    }

    // AQUA_PLAY_WORD=<word> : look up and play the word's pronunciation, then exit.
    if (qEnvironmentVariableIsSet("AQUA_PLAY_WORD")) {
        const QString word = qEnvironmentVariable("AQUA_PLAY_WORD");
        const QVariantList glosses = library.glossesFor(word, 1);
        const bool playing = library.playWordSound(word);
        fprintf(stdout, "AUDIO word=<%s> glosses=%d play=%d\n",
                qUtf8Printable(word), int(glosses.size()), int(playing));
        fflush(stdout);
        // Give the media backend time to load/play before reporting the result.
        QEventLoop loop;
        QTimer::singleShot(2500, &loop, &QEventLoop::quit);
        loop.exec();
        fprintf(stdout, "AUDIO info=%s\n", qUtf8Printable(library.audioDebugInfo()));
        const QVariantList devices = library.audioDevices();
        fprintf(stdout, "AUDIO devices=%d selected=<%s>\n", int(devices.size()),
                qUtf8Printable(library.audioDevice()));
        for (const QVariant &v : devices) {
            const QVariantMap m = v.toMap();
            fprintf(stdout, "  %s default=%d %s\n",
                    qUtf8Printable(m.value(QStringLiteral("name")).toString()),
                    int(m.value(QStringLiteral("isDefault")).toBool()),
                    qUtf8Printable(m.value(QStringLiteral("id")).toString()));
        }
        fflush(stdout);
        _exit(0);
    }

    // AQUA_MDD_PROBE=<word> : report MDD resource statistics for that word, then exit.
    if (qEnvironmentVariableIsSet("AQUA_MDD_PROBE")) {
        const QVariantMap stats =
            library.mddStats(qEnvironmentVariable("AQUA_MDD_PROBE"), 15);
        fprintf(stdout, "MDD refs=%d relative=%d resolved=%d\n",
                stats.value(QStringLiteral("refs")).toInt(),
                stats.value(QStringLiteral("relative")).toInt(),
                stats.value(QStringLiteral("resolved")).toInt());
        const QVariantMap schemes = stats.value(QStringLiteral("schemes")).toMap();
        fprintf(stdout, "MDD bres=%d/%d\n",
                stats.value(QStringLiteral("bresResolved")).toInt(),
                stats.value(QStringLiteral("bresTotal")).toInt());
        fprintf(stdout, "MDD schemes:");
        for (auto it = schemes.cbegin(); it != schemes.cend(); ++it)
            fprintf(stdout, " %s=%d", qUtf8Printable(it.key()), it.value().toInt());
        fprintf(stdout, "\n");
        const QStringList misses = stats.value(QStringLiteral("misses")).toStringList();
        for (const QString &m : misses)
            fprintf(stdout, "MDD miss: %s\n", qUtf8Printable(m));
        fflush(stdout);
        _exit(0);
    }

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("Theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("aqua"), &meta);
    engine.rootContext()->setContextProperty(QStringLiteral("lookup"), &lookup);
    engine.rootContext()->setContextProperty(QStringLiteral("scanLookup"), &scanLookup);
    engine.rootContext()->setContextProperty(QStringLiteral("dictList"), &library);
    engine.rootContext()->setContextProperty(QStringLiteral("chipDrag"), &chipDrag);
    // AQUA_PAGE=favorites|history : open that page on startup (test hook).
    engine.rootContext()->setContextProperty(
        QStringLiteral("initialPage"),
        qEnvironmentVariable("AQUA_PAGE", QString()));
    engine.rootContext()->setContextProperty(QStringLiteral("history"), &history);
    engine.rootContext()->setContextProperty(QStringLiteral("favorites"), &favorites);
    engine.rootContext()->setContextProperty(QStringLiteral("semantic"), &semantic);
    engine.rootContext()->setContextProperty(
        QStringLiteral("hasWebEngine"),
#ifdef GDPP_WITH_WEBENGINE
        true);
#else
        false);
#endif
    engine.rootContext()->setContextProperty(
        QStringLiteral("demoScroll"),
        qEnvironmentVariable("AQUA_DEMO_SCROLL") == QLatin1String("1"));
    engine.rootContext()->setContextProperty(QStringLiteral("shotPage"),
                                              qEnvironmentVariable("AQUA_SHOT_PAGE"));

    engine.loadFromModule("Aqua", "Main");
    if (engine.rootObjects().isEmpty())
        return 2;

    meta.registerGlobalHotkey();

    // AQUA_MODE=0|1|2 : start in 词库/全文/翻译 mode (smoke tests).
    if (qEnvironmentVariableIsSet("AQUA_MODE"))
        lookup.setMode(qEnvironmentVariable("AQUA_MODE").toInt());
    // AQUA_XLATE=<text> : render the translation page for that text.
    if (qEnvironmentVariableIsSet("AQUA_XLATE")) {
        lookup.setMode(2);
        lookup.submitTranslation(qEnvironmentVariable("AQUA_XLATE"));
        fprintf(stdout, "XLATE tokens=%d html=%d\n", int(lookup.sectionCount()),
                int(lookup.pageHtml().size()));
    }
    // Re-run the current search once background FTS indexing finishes, so the
    // 全文 tab fills in without the user pressing Enter again.
    QObject::connect(&library, &DictLibrary::ftsStatusChanged, &lookup, [&lookup, &library] {
        if (!library.ftsIndexing() && lookup.mode() == 1 && !lookup.currentWord().isEmpty())
            lookup.submit(lookup.currentWord());
    });

    // AQUA_FTS_BUILD=1 : kick off full-text index building at startup.
    if (qEnvironmentVariableIsSet("AQUA_FTS_BUILD")) {
        library.buildFullTextIndexes();
        // AQUA_FTS_CANCEL_MS=<n> : cancel the build after n milliseconds.
        if (qEnvironmentVariableIsSet("AQUA_FTS_CANCEL_MS")) {
            QTimer::singleShot(qEnvironmentVariableIntValue("AQUA_FTS_CANCEL_MS"),
                               &library, [&library] { library.cancelFullTextIndexing(); });
        }
        // AQUA_FTS_WAIT=1 : block until the background indexing job finishes,
        // print the resulting status and exit (deterministic FTS tests).
        if (qEnvironmentVariableIsSet("AQUA_FTS_WAIT")) {
            while (library.ftsIndexing()) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
                QThread::msleep(100);
            }
            fprintf(stdout, "FTS ready=%d total=%d\n", library.ftsReadyCount(),
                    library.ftsTotalCount());
            fflush(stdout);
            _exit(0);
        }
    }
    // AQUA_FTS_SEARCH=<query> : query every built index and print the grouped
    // results with the elapsed time (headless FTS verification).
    if (qEnvironmentVariableIsSet("AQUA_FTS_SEARCH")) {
        const QString query = qEnvironmentVariable("AQUA_FTS_SEARCH");
        QElapsedTimer timer;
        timer.start();
        const QVariantList grouped = library.fullTextSearch(query, 20);
        const double elapsedMs = double(timer.nsecsElapsed()) / 1e6;
        fprintf(stdout, "FTS_SEARCH <%s> dicts=%lld %.1f ms\n", qUtf8Printable(query),
                (long long)grouped.size(), elapsedMs);
        for (const QVariant &item : grouped) {
            const QVariantMap group = item.toMap();
            const QStringList words = group.value(QStringLiteral("words")).toStringList();
            fprintf(stdout, "  dict=<%s> hits=%lld first=<%s>\n",
                    qUtf8Printable(group.value(QStringLiteral("dict")).toString()),
                    (long long)words.size(),
                    qUtf8Printable(words.mid(0, 5).join(QLatin1String(" | "))));
        }
        fflush(stdout);
        _exit(0);
    }

    // AQUA_WORDS="a,b" + AQUA_NAV=back|forward : exercise the history stack in
    // headless runs (submit both words, then navigate).
    if (qEnvironmentVariableIsSet("AQUA_WORDS")) {
        const QStringList words = qEnvironmentVariable("AQUA_WORDS").split(QLatin1Char(','), Qt::SkipEmptyParts);
        int delay = 400;
        for (const QString &w : words) {
            const QString word = w.trimmed();
            QTimer::singleShot(delay, &lookup, [&lookup, word] { lookup.submit(word); });
            delay += 500;
        }
        const QString nav = qEnvironmentVariable("AQUA_NAV");
        if (nav == QLatin1String("back"))
            QTimer::singleShot(delay + 400, &lookup, [&lookup] { lookup.goBack(); });
        else if (nav == QLatin1String("forward"))
            QTimer::singleShot(delay + 400, &lookup, [&lookup] { lookup.goForward(); });
    }

    // AQUA_DUMP_HTML=<file> : write the last rendered article HTML for debugging.
    if (qEnvironmentVariableIsSet("AQUA_DUMP_HTML")) {
        const QString dumpPath = qEnvironmentVariable("AQUA_DUMP_HTML");
        QObject::connect(&lookup, &LookupController::pageHtmlChanged, &lookup, [&lookup, dumpPath] {
            QFile f(dumpPath);
            if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                f.write(lookup.pageHtml().toUtf8());
        });
    }

    // AQUA_WORD=词条 : look this word up on startup (used by the smoke tests,
    // which have no way to type into the search field).
    if (qEnvironmentVariableIsSet("AQUA_WORD")) {
        const QString word = qEnvironmentVariable("AQUA_WORD");
        QTimer::singleShot(300, &lookup, [&lookup, word] {
            lookup.submit(word);
        });
    }

    if (qEnvironmentVariableIsSet("AQUA_SHOT")) {
        auto *mainWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        if (!mainWindow)
            return 3;
        const QString shotPath = qEnvironmentVariable("AQUA_SHOT");
        const QString targetTitle = qEnvironmentVariable("AQUA_SHOT_WINDOW");

        if (targetTitle == QStringLiteral("Aqua 设置"))
            meta.showSettings();
        else if (targetTitle == QStringLiteral("Aqua 取词")) {
            scanLookup.submit(lookup.currentWord());
            meta.showScanPopup();
        }

        const int settleMs = (smoke ? 5200 : 1600) + (targetTitle.isEmpty() ? 0 : 1500);
        QTimer::singleShot(settleMs, &app, [&app, mainWindow, shotPath, targetTitle, smoke] {
            QQuickWindow *window =
                targetTitle.isEmpty() ? mainWindow : findWindowByTitle(targetTitle);
            if (!window) {
                fprintf(stderr, "no window to grab (target=%s)\n", qPrintable(targetTitle));
                fflush(stderr);
                app.exit(3);
                return;
            }
            const int rc = grabAndSave(window, shotPath);
            if (smoke) {
                // Skip QApplication/WebEngine teardown: Chromium's shutdown can
                // fail-fast (0xC0000409) after the artifact is already on disk,
                // which would mask the successful result in CI.
                _exit(rc);
            }
            app.exit(rc);
        });
    }

    return app.exec();
}
