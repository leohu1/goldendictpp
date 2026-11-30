#include "gdcore_source.h"

#include "bridge/settingspath.h"

#include <QCoreApplication>
#include <QDir>
#include <QDateTime>
#include <QElapsedTimer>
#include <QSemaphore>
#include <QEventLoop>
#include <QFileInfo>
#include <QHash>
#include <QStandardPaths>

#include <string>
#include <vector>

#include "common/globalbroadcaster.hh"
#include "config.hh"
#include "dict/dictionary.hh"
#include "dict/bgl.hh"
#include "btreeidx.hh"
#include "fulltextsearch.hh"
#include "ftshelpers.hh"
#include "metadata.hh"
#include "dict/dictdfiles.hh"
#include "dict/epwing.hh"
#include "dict/dsl.hh"
#include "dict/mdx.hh"
#include "dict/sdict.hh"
#include "dict/stardict.hh"
#include "dict/xdxf.hh"

namespace {

// dictId -> upstream dictionary object, used to serve bres:// resources later.
QHash<QString, sptr<Dictionary::Class>> &registry()
{
    static QHash<QString, sptr<Dictionary::Class>> map;
    return map;
}

QString mimeForName(const QString &name)
{
    static const QHash<QString, QString> mimeMap = {
        {QStringLiteral("png"), QStringLiteral("image/png")},
        {QStringLiteral("jpg"), QStringLiteral("image/jpeg")},
        {QStringLiteral("jpeg"), QStringLiteral("image/jpeg")},
        {QStringLiteral("gif"), QStringLiteral("image/gif")},
        {QStringLiteral("webp"), QStringLiteral("image/webp")},
        {QStringLiteral("bmp"), QStringLiteral("image/bmp")},
        {QStringLiteral("svg"), QStringLiteral("image/svg+xml")},
        {QStringLiteral("css"), QStringLiteral("text/css")},
        {QStringLiteral("js"), QStringLiteral("application/javascript")},
        {QStringLiteral("woff"), QStringLiteral("font/woff")},
        {QStringLiteral("woff2"), QStringLiteral("font/woff2")},
        {QStringLiteral("ttf"), QStringLiteral("font/ttf")},
        {QStringLiteral("mp3"), QStringLiteral("audio/mpeg")},
        {QStringLiteral("ogg"), QStringLiteral("audio/ogg")},
        {QStringLiteral("wav"), QStringLiteral("audio/wav")},
    };
    return mimeMap.value(QFileInfo(name).suffix().toLower(),
                         QStringLiteral("application/octet-stream"));
}

// Upstream keeps a process-wide singleton with config/preferences; the
// dictionary layer dereferences it (Folding/antialias -> ignorePunctuation), so
// it must exist before the first lookup.
void ensureGdGlobals()
{
    static Config::Class *config = nullptr;
    if (config)
        return;
    config = new Config::Class();
    try {
        // setConfig() also loads the host whitelist, which needs a data dir that
        // a headless host may lack. The pointer is assigned first, so a failure
        // here is not fatal for lookups.
        GlobalBroadcaster::instance()->setConfig(config);
    } catch (const std::exception &e) {
        fprintf(stderr, "[gdcore] config init warning: %s\n", e.what());
    }
}

void waitFor(Dictionary::Request *request)
{
    if (!request || request->isFinished())
        return;
    QElapsedTimer timer;
    timer.start();
    while (!request->isFinished() && timer.elapsed() < 15000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

class GdcoreSource : public DictSource
{
public:
    GdcoreSource(sptr<Dictionary::Class> dict, std::string indicesDir)
        : m_dict(std::move(dict))
        , m_indicesDir(std::move(indicesDir))
    {
        if (m_dict) {
            const QString id = QString::fromStdString(m_dict->getId());
            if (!id.isEmpty())
                registry().insert(id, m_dict);
            enableFtsAndRefreshFlag();
        }
    }

    QString key() const override
    {
        return m_dict ? QString::fromStdString(m_dict->getId()) : QString();
    }

    QString name() const override
    {
        return m_dict ? QString::fromStdString(m_dict->getName()) : QString();
    }

    QString description() const override
    {
        if (!m_dict)
            return QString();
        return QStringLiteral("goldendict-ng · %1").arg(m_dict->getDescription());
    }

    int wordCount() const override { return m_dict ? int(m_dict->getWordCount()) : 0; }

    QVector<QPair<QString, QString>> lookup(const QString &word, int maxHits) const override
    {
        QVector<QPair<QString, QString>> out;
        if (!m_dict)
            return out;
        auto req = m_dict->prefixMatch(word.toStdU32String(), unsigned(maxHits));
        if (!req)
            return out;
        waitFor(req.get());
        const auto &matches = req->getAllMatches();
        for (const auto &match : matches) {
            auto article = m_dict->getArticle(match.word, {});
            if (!article)
                continue;
            waitFor(article.get());
            const auto &raw = article->getFullData();
            if (raw.empty())
                continue;
            out.append({QString::fromStdU32String(match.word),
                        QString::fromUtf8(raw.data(), int(raw.size()))});
        }
        return out;
    }

    QStringList suggestions(const QString &prefix, int max) const override
    {
        QStringList out;
        if (!m_dict)
            return out;
        auto req = m_dict->prefixMatch(prefix.toStdU32String(), unsigned(max));
        if (!req)
            return out;
        waitFor(req.get());
        for (const auto &m : req->getAllMatches()) {
            out << QString::fromStdU32String(m.word);
            if (out.size() >= max)
                break;
        }
        return out;
    }

    // ---- full text search (Xapian index maintained by upstream) ----
    bool supportsFullText() const override
    {
        return dynamic_cast<BtreeIndexing::BtreeDictionary *>(m_dict.get()) != nullptr;
    }

    bool hasFullTextIndex() const override { return m_dict && m_dict->haveFTSIndex(); }

    bool fullTextIndexIsStale() const override
    {
        auto *bt = dynamic_cast<BtreeIndexing::BtreeDictionary *>(m_dict.get());
        if (!bt || !m_dict->haveFTSIndex())
            return false;
        const QString path = QString::fromStdString(bt->ftsIndexName());
        const QFileInfo indexInfo(path);
        if (!indexInfo.exists())
            return false;
        const QDateTime indexedAt = indexInfo.lastModified();
        for (const auto &file : m_dict->getDictionaryFilenames()) {
            const QFileInfo dictInfo(QString::fromStdString(file));
            if (dictInfo.exists() && dictInfo.lastModified() > indexedAt)
                return true;
        }
        return false;
    }

    bool buildFullTextIndex(QString *error, QAtomicInt *cancel) override
    {
        auto *bt = dynamic_cast<BtreeIndexing::BtreeDictionary *>(m_dict.get());
        if (!bt) {
            if (error)
                *error = QStringLiteral("该词典不支持全文检索");
            return false;
        }
        const bool complete = m_dict->haveFTSIndex() && !FtsHelpers::ftsIndexIsOldOrBad(bt);
        const bool stale = complete && fullTextIndexIsStale();
        if (complete && !stale)
            return true;
        if (cancel && cancel->loadRelaxed() != 0) {
            if (error)
                *error = QStringLiteral("已取消");
            return false;
        }
        try {
            // A stale (dictionary newer than index) or incomplete index must be
            // discarded first: makeFTSIndex() only rebuilds when it considers
            // the index missing.
            if (!complete || stale) {
                const QString oldPath = QString::fromStdString(bt->ftsIndexName());
                const QFileInfo oldInfo(oldPath);
                if (oldInfo.isDir())
                    QDir(oldPath).removeRecursively();
                else
                    QFile::remove(oldPath);
                QDir tempDir(oldPath + QStringLiteral("_temp"));
                if (tempDir.exists())
                    tempDir.removeRecursively();
            }
            // Persist the "full-index enabled" flag first: makeFTSIndex() bails
            // out with "User abort" when canFTS() is false.
            Metadata::saveFullIndex(bt->getContainingFolder().toStdString(),
                                    bt->getMetadataFileStem(), true);
            m_dict->setFtsEnabled(true);
            // Virtual call: the format implementation builds on a duplicate
            // instance and flips the "have FTS index" flag itself.
            QElapsedTimer timer;
            timer.start();
            QAtomicInt localCancel;
            QAtomicInt &cancelFlag = cancel ? *cancel : localCancel;
            m_dict->makeFTSIndex(cancelFlag);
            const qint64 elapsedMs = timer.elapsed();
            const size_t articles = m_dict->getArticleCount();
            const double rate = elapsedMs > 0 ? double(articles) * 1000.0 / double(elapsedMs) : 0;
            fprintf(stderr,
                    "[fts] built <%s>: %lld articles in %lld ms (%.0f articles/s)\n",
                    m_dict->getName().c_str(), (long long)articles, (long long)elapsedMs, rate);
            if (cancel && cancel->loadRelaxed() != 0) {
                if (error)
                    *error = QStringLiteral("已取消");
                return false;
            }
            return m_dict->haveFTSIndex();
        } catch (const std::exception &e) {
            if (error)
                *error = QString::fromUtf8(e.what());
            return false;
        }
    }

    QStringList fullText(const QString &query, int maxResults) const override
    {
        if (!m_dict || !m_dict->haveFTSIndex())
            return {};
        auto req = m_dict->getSearchResults(query, 0, false, false);
        if (!req)
            return {};
        waitFor(req.get());
        QStringList out;
        if (req->dataSize() < qint64(sizeof(QList<FTS::FtsHeadword> *)))
            return out;
        QList<FTS::FtsHeadword> *headwords = nullptr;
        try {
            req->getDataSlice(0, sizeof(headwords), &headwords);
            if (!headwords)
                return out;
            QList<FTS::FtsHeadword> copy;
            copy.swap(*headwords);
            delete headwords;
            for (const auto &h : copy) {
                out << h.headword;
                if (maxResults > 0 && out.size() >= maxResults)
                    break;
            }
        } catch (const std::exception &e) {
            fprintf(stderr, "[gdcore] fulltext error: %s\n", e.what());
        }
        return out;
    }

    QByteArray resource(const QString &name) const override
    {
        if (!m_dict)
            return {};
        try {
            auto req = m_dict->getResource(name.toStdString());
            if (!req)
                return {};
            waitFor(req.get());
            // getFullData() throws when the resource does not exist; probe the
            // size first and copy through getDataSlice instead.
            const qint64 size = req->dataSize();
            if (size <= 0)
                return {};
            QByteArray out(int(size), Qt::Uninitialized);
            req->getDataSlice(0, size_t(size), out.data());
            return out;
        } catch (const std::exception &) {
            return {};
        }
    }

private:
    sptr<Dictionary::Class> m_dict;
    std::string m_indicesDir;

    // can_FTS is only set from outside (upstream MainWindow does it); without it
    // makeFTSIndex() aborts with "User abort" and no dictionary ever reports an
    // index. Feed in permissive FTS parameters, then refresh the ready flag.
    void enableFtsAndRefreshFlag()
    {
        Config::FullTextSearch fts;
        fts.enabled = true;
        fts.maxDictionarySize = 0;
        fts.disabledTypes.clear();
        try {
            m_dict->setFTSParameters(fts);
        } catch (const std::exception &e) {
            fprintf(stderr, "[gdcore] setFTSParameters failed: %s\n", e.what());
        }
        refreshFtsFlag();
    }

    // Upstream only sets the "has full-text index" flag inside makeFTSIndex().
    // On a fresh process that flag starts false, so a dictionary whose index is
    // already on disk would look unindexed (and would be rebuilt on every
    // search). Re-run the cheap freshness check and let makeFTSIndex() ref() the
    // flag without doing any work.
    void refreshFtsFlag()
    {
        auto *bt = dynamic_cast<BtreeIndexing::BtreeDictionary *>(m_dict.get());
        if (!bt || m_dict->haveFTSIndex() || !m_dict->canFTS())
            return;
        const QString ftsPath = QString::fromStdString(bt->ftsIndexName());
        if (!QFileInfo(ftsPath).exists())
            return;
        try {
            if (Dictionary::needToRebuildIndex(m_dict->getDictionaryFilenames(), bt->ftsIndexName())
                || FtsHelpers::ftsIndexIsOldOrBad(bt))
                return; // stale: leave it to the explicit "build index" action
            QAtomicInt cancel;
            m_dict->makeFTSIndex(cancel);
        } catch (const std::exception &e) {
            fprintf(stderr, "[gdcore] fts flag refresh failed: %s\n", e.what());
        }
    }

    // Building the Xapian index does not flip the "have FTS index" flag; that is
    // only set when the dictionary is opened. Re-open after indexing.
    void reopen()
    {
        const auto files = m_dict->getDictionaryFilenames();
        if (files.empty())
            return;
        try {
            auto fresh = makeGdcoreSources({files.front()}, m_indicesDir);
            if (fresh.empty())
                return;
            auto *other = dynamic_cast<GdcoreSource *>(fresh.front().get());
            if (!other || !other->m_dict)
                return;
            m_dict = other->m_dict;
            const QString id = QString::fromStdString(m_dict->getId());
            if (!id.isEmpty())
                registry().insert(id, m_dict);
        } catch (const std::exception &e) {
            fprintf(stderr, "[gdcore] reopen failed: %s\n", e.what());
        }
    }
};

} // namespace

std::vector<std::shared_ptr<DictSource>> makeGdcoreSources(const std::vector<std::string> &files,
                                                           const std::string &indicesDir)
{
    ensureGdGlobals();
    std::vector<std::shared_ptr<DictSource>> sources;

    struct InitStub : Dictionary::Initializing
    {
        void indexingDictionary(const std::string &) noexcept override {}
        void loadingDictionary(const std::string &) noexcept override {}
    } init;

    std::vector<std::string> mdx, bgl, epwing, xdxf, dictd, sdict;
    for (const auto &f : files) {
        const auto dot = f.find_last_of('.');
        const std::string ext = dot == std::string::npos ? std::string() : f.substr(dot + 1);
        if (ext == "mdx")
            mdx.push_back(f);
        else if (ext == "bgl")
            bgl.push_back(f);
        else if (ext == "ebz" || ext == "eb")
            epwing.push_back(f);
        else if (ext == "xdxf")
            xdxf.push_back(f);
        else if (ext == "index")
            dictd.push_back(f);
        else if (ext == "sdict")
            sdict.push_back(f);
    }

    auto collect = [&sources, &indicesDir](auto dicts) {
        for (auto &d : dicts)
            sources.push_back(std::make_shared<GdcoreSource>(d, indicesDir));
    };

    if (!mdx.empty())
        collect(Mdx::makeDictionaries(mdx, indicesDir, init));
    if (!bgl.empty())
        collect(Bgl::makeDictionaries(bgl, indicesDir, init));
    if (!epwing.empty())
        collect(Epwing::makeDictionaries(epwing, indicesDir, init));
    if (!xdxf.empty())
        collect(Xdxf::makeDictionaries(xdxf, indicesDir, init));
    if (!dictd.empty())
        collect(DictdFiles::makeDictionaries(dictd, indicesDir, init));
    if (!sdict.empty())
        collect(Sdict::makeDictionaries(sdict, indicesDir, init));
    return sources;
}

std::shared_ptr<DictSource> openGdcore(const QString &path, QString *error)
{
    // Keep the engine index next to the settings file so AQUA_SETTINGS can
    // isolate it (tests must not touch the real profile's index directory).
    const QString indexDir =
        QFileInfo(aquaSettingsPath()).absolutePath() + QStringLiteral("/gdcore-index");
    QDir().mkpath(indexDir);
    try {
        // The engine concatenates indicesDir + dictionaryId, so it must end with
        // a separator or the index DBs land next to (not inside) the directory.
        std::string indicesDir = (indexDir + QLatin1Char('/')).toStdString();
        auto sources = makeGdcoreSources({path.toStdString()}, indicesDir);
        if (!sources.empty())
            return sources.front();
        if (error)
            *error = QStringLiteral("gdcore 未返回词典对象");
    } catch (const std::exception &e) {
        if (error)
            *error = QString::fromUtf8(e.what());
    }
    return nullptr;
}

QByteArray gdcoreResource(const QString &dictId, const QString &name, QString *mime)
{
    const auto it = registry().constFind(dictId);
    if (it == registry().constEnd())
        return {};
    try {
        auto req = it.value()->getResource(name.toStdString());
        if (!req)
            return {};
        waitFor(req.get());
        const qint64 size = req->dataSize();
        if (size <= 0)
            return {};
        QByteArray out(int(size), Qt::Uninitialized);
        req->getDataSlice(0, size_t(size), out.data());
        if (mime)
            *mime = mimeForName(name);
        return out;
    } catch (const std::exception &) {
        return {};
    }
}
