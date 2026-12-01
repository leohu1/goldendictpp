#include "dictlibrary.h"
#include "bridge/settingspath.h"

#include <QDesktopServices>
#include <QDir>
#include <QHash>
#include <QSet>
#include <QAudioOutput>
#include <QBuffer>
#include <QEventLoop>
#include <QTimer>
#include <QDirIterator>
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QAudioSink>
#ifdef Q_OS_WIN
#include <objbase.h>
#endif
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QUrlQuery>
#include <QtConcurrent>
#include <QFutureWatcher>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <functional>
#include "articlehtml.h"
#include "textnormalize.h"
#include "linkutils.h"
#include "dict/formatregistry.h"
#ifdef GDPP_WITH_GDCCORE
#include "dict/gdcore/gdcore_source.h"
#else
// Without the goldendict-ng engine the built-in parsers cannot read MDD
// containers, so resource lookups simply miss (MDX/MDD require gdcore anyway).
namespace {
QByteArray gdcoreResource(const QString &, const QString &, QString * = nullptr)
{
    return {};
}
} // namespace
#endif

namespace {

const char *const kColorCycle[] = {"accent", "green", "orange", "purple", "red"};

// Defined further down; declared here because lookup() needs it.
QString firstAudioUrl(const QString &html);
QString rewriteAudioElements(const QString &html,
                            const std::function<bool(const QString &)> &available);

// Audio diagnostics are off unless AQUA_AUDIO_DEBUG is set.
bool audioDebugEnabled()
{
    static const bool on = qEnvironmentVariableIsSet("AQUA_AUDIO_DEBUG");
    return on;
}

// Headwords often carry "( noun )" / "[¹]" decorations; normalise for exact
// comparison so reverse-lookup dictionaries do not match random entries.
QString cleanHeadword(QString head)
{
    head.replace(QRegularExpression(QStringLiteral("[\\[\\](){}（）【】]")), QStringLiteral(" "));
    head = head.simplified();
    static const QRegularExpression trailing(
        QStringLiteral("\\s*[\\d\\u00b9\\u00b2\\u00b3\\u2070-\\u2079]+$"));
    head.remove(trailing);
    return head.trimmed();
}

// Generic dictionaries give better glosses than reverse/idiom/poetry indexes.
// `asciiWord` selects the language preference: English words want bilingual
// dictionaries, Chinese words want Chinese-Chinese ones.
int dictionaryWeight(const QString &name, bool asciiWord)
{
    static const QStringList penalised = {
        QStringLiteral("反查"), QStringLiteral("同义词"), QStringLiteral("近义词"),
        QStringLiteral("词林"), QStringLiteral("诗词"), QStringLiteral("搜韵"),
        QStringLiteral("分类"), QStringLiteral("成语")};
    int score = 10;
    for (const QString &bad : penalised) {
        if (name.contains(bad)) {
            score -= 8;
            break;
        }
    }
    struct Bonus
    {
        const char *needle;
        int bonus;
    };
    static const Bonus chineseBonuses[] = {
        {"现代汉语词典", 14}, {"辞海", 11}, {"大辞海", 11}, {"汉典", 6}, {"國語", 8}, {"国語", 8}};
    static const Bonus asciiBonuses[] = {
        {"英汉", 16}, {"汉英", 12}, {"双解", 14}, {"高阶", 12}, {"牛津", 8},
        {"Merriam", 6}, {"Oxford", 6}};
    const Bonus *table = asciiWord ? asciiBonuses : chineseBonuses;
    const int count = asciiWord ? int(std::size(asciiBonuses)) : int(std::size(chineseBonuses));
    for (int i = 0; i < count; ++i) {
        if (name.contains(QString::fromUtf8(table[i].needle))) {
            score += table[i].bonus;
            break;
        }
    }
    // A Chinese-Chinese dictionary is a poor fit for an English headword and
    // vice versa; keep such hits as a last resort.
    if (asciiWord && name.contains(QStringLiteral("现代汉语")))
        score -= 6;
    if (!asciiWord && (name.contains(QStringLiteral("英汉")) || name.contains(QStringLiteral("高阶"))))
        score -= 6;
    return score;
}

// MDict 词典把图片/样式放进 .mdd；这里把文章里引用到的资源内联成 data URI，
// WebEngine 无需自定义 scheme 即可显示（体积小、实现简单）。
QString sniffMime(const QByteArray &data)
{
    if (data.size() >= 8 && data.startsWith("\x89PNG"))
        return QStringLiteral("image/png");
    if (data.size() >= 3 && data.startsWith("\xFF\xD8\xFF"))
        return QStringLiteral("image/jpeg");
    if (data.startsWith("GIF8"))
        return QStringLiteral("image/gif");
    if (data.size() >= 12 && data.startsWith("RIFF") && data.mid(8, 4) == "WEBP")
        return QStringLiteral("image/webp");
    if (data.startsWith("RIFF"))
        return QStringLiteral("audio/wav");
    if (data.startsWith("ID3") || (data.size() > 2 && quint8(data[0]) == 0xFF && (quint8(data[1]) & 0xE0) == 0xE0))
        return QStringLiteral("audio/mpeg");
    if (data.startsWith("OggS"))
        return QStringLiteral("audio/ogg");
    if (data.size() > 5 && (data.startsWith("<?xml") || data.startsWith("<svg")))
        return QStringLiteral("image/svg+xml");
    return QStringLiteral("application/octet-stream");
}

// Some dictionaries (Oxford OALD9, LEAD) ship XML-flavoured markup: links are
// written as <xhtml:a href="d:apple">word</xhtml:a>. Browsers ignore unknown
// tags, so those links are dead until the namespace prefix is stripped.
QString normalizeDictMarkup(const QString &html)
{
    static const QRegularExpression xhtmlTag(
        QStringLiteral("<\\s*(/?)\\s*xhtml:([A-Za-z][\\w.-]*)"),
        QRegularExpression::CaseInsensitiveOption);
    if (!html.contains(QLatin1String("xhtml:"), Qt::CaseInsensitive))
        return html;
    QString out;
    qsizetype last = 0;
    auto it = xhtmlTag.globalMatch(html);
    while (it.hasNext()) {
        const auto m = it.next();
        out += html.mid(last, m.capturedStart() - last);
        out += QLatin1Char('<') + m.captured(1) + m.captured(2);
        last = m.capturedEnd();
    }
    if (last == 0)
        return html;
    out += html.mid(last);

    // Oxford/LEAD word links use single-letter schemes (d:apple, x:word, xi:word).
    // Chromium parses "d:apple" as the Windows drive path D:\apple, so rewrite
    // them into entry:// (a scheme our link resolver understands).
    static const QRegularExpression shortScheme(
        QStringLiteral("(href\\s*=\\s*[\"'])\\s*(?:d|x|xi|v):([^\"']*)([\"'])"),
        QRegularExpression::CaseInsensitiveOption);
    out.replace(shortScheme, QStringLiteral("\\1entry://\\2\\3"));

    // Dictionary-internal help/example links are dead ends in a reader; neutralise
    // them so Chromium does not try to open them as files.
    static const QRegularExpression deadScheme(
        QStringLiteral("(href\\s*=\\s*[\"'])\\s*(?:help\\w*|addexample|addid):[^\"']*([\"'])"),
        QRegularExpression::CaseInsensitiveOption);
    out.replace(deadScheme, QStringLiteral("\\1#\\2"));
    return out;
}

// MDict dictionaries keep pictures/audio in the .mdd; references may be relative
// paths, MDD names without an extension, or bres:// URLs. Inline what we can
// fetch as data URIs so WebEngine renders it without extra scheme plumbing.
QString inlineArticleResources(const QString &html, const DictSource *source)
{
    if (!source)
        return html;
    static const QRegularExpression re(
        QStringLiteral("(src|href)\\s*=\\s*([\"'])([^\"']+)\\2"));
    static const QStringList exts = {QStringLiteral(""), QStringLiteral(".png"),
                                     QStringLiteral(".jpg"), QStringLiteral(".jpeg"),
                                     QStringLiteral(".gif"), QStringLiteral(".webp"),
                                     QStringLiteral(".svg"), QStringLiteral(".bmp"),
                                     QStringLiteral(".ico"), QStringLiteral(".tif"),
                                     QStringLiteral(".tiff"), QStringLiteral(".mp3"),
                                     QStringLiteral(".wav"), QStringLiteral(".ogg")};

    QString out;
    qsizetype last = 0;
    auto it = re.globalMatch(html);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString url = m.captured(3);
        if (url.isEmpty() || url.startsWith(QLatin1String("data:"))
            || url.startsWith(QLatin1String("entry:")) || url.startsWith(QLatin1String("gdlookup:"))
            || url.startsWith(QLatin1String("sound:")) || url.startsWith(QLatin1String("snd:"))
            || url.startsWith(QLatin1String("mailto:")) || url.startsWith(QLatin1Char('#'))) {
            continue;
        }
        // Pronunciation links must stay as gdau://…: inlining the audio bytes
        // turns them into data: URIs, which the navigation handler correctly
        // ignores — so clicking a speaker did nothing.
        {
            const QString lower = url.toLower();
            const bool audioExt = lower.endsWith(QLatin1String(".spx"))
                || lower.endsWith(QLatin1String(".mp3")) || lower.endsWith(QLatin1String(".wav"))
                || lower.endsWith(QLatin1String(".ogg")) || lower.endsWith(QLatin1String(".opus"))
                || lower.endsWith(QLatin1String(".flac"));
            if (audioExt && url.contains(QLatin1String("://")))
                continue;
        }
        // bres:// / gdau:// carry the owning dictionary id; fetch the bytes here
        // and inline them. (Chromium refuses custom-scheme sub-resources when the
        // document origin is file://, which is how loadHtml() renders us.)
        QByteArray data;
        if (url.startsWith(QLatin1String("bres://")) || url.startsWith(QLatin1String("gdau://"))
            || url.startsWith(QLatin1String("gico://"))) {

#ifdef GDPP_WITH_GDCCORE
            const int sep = url.indexOf(QLatin1String("://"));
            const QString rest = url.mid(sep + 3);
            const int slash = rest.indexOf(QLatin1Char('/'));
            const QString dictId = slash > 0 ? rest.left(slash) : rest;
            QString path = slash > 0 ? rest.mid(slash + 1) : QString();
            path = QUrl::fromPercentEncoding(path.toUtf8());
            QString mime;
            data = gdcoreResource(dictId, path, &mime);
            if (data.isEmpty() && !path.startsWith(QLatin1Char('/')))
                data = gdcoreResource(dictId, QLatin1Char('/') + path, &mime);
            if (!data.isEmpty()) {
                const QString uri = QStringLiteral("data:%1;base64,%2")
                                        .arg(mime.isEmpty() ? sniffMime(data) : mime,
                                             QString::fromLatin1(data.toBase64()));
                out += html.mid(last, m.capturedStart(3) - last) + uri;
                last = m.capturedEnd(3);
            }
#endif
            continue;
        }
        if (url.contains(QLatin1String("://")))
            continue;
        QString name = url;
        if (!name.isEmpty() && !name.contains(QLatin1Char('.'))) {
            // Extension-less MDD key: try the usual container extensions.
            for (const QString &ext : exts) {
                if (ext.isEmpty())
                    continue;
                data = source->resource(name + ext);
                if (!data.isEmpty())
                    break;
            }
        }
        if (data.isEmpty())
            data = source->resource(url);
        if (data.isEmpty() && !url.startsWith(QLatin1Char('/')))
            data = source->resource(QLatin1Char('/') + url);
        if (data.isEmpty())
            continue;
        const QString uri = QStringLiteral("data:%1;base64,%2")
                                .arg(sniffMime(data), QString::fromLatin1(data.toBase64()));
        out += html.mid(last, m.capturedStart(3) - last) + uri;
        last = m.capturedEnd(3);
    }
    if (last == 0)
        return html;
    out += html.mid(last);
    return out;
}
QString colorForIndex(int index)
{
    return QString::fromLatin1(kColorCycle[index % 5]);
}

// QML's FolderDialog hands us a URL ("file:///F:/DICT"); stored settings from
// older builds may contain the same. Normalise everything to a local path so
// QDir/QDirIterator actually see the folder.
QString localFolder(const QString &input)
{
    QString path = input.trimmed();
    if (path.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        const QUrl url(path);
        path = url.toLocalFile();
    }
    if (path.isEmpty())
        return {};
    path = QDir::cleanPath(path);
    // QDir::cleanPath keeps a drive-root trailing slash ("F:/"); strip it for
    // consistent comparisons, keeping the root itself intact.
    while (path.size() > 3 && path.endsWith(QLatin1Char('/')))
        path.chop(1);
    return path;
}

QString formatBytes(qint64 bytes)
{
    if (bytes <= 0)
        return QStringLiteral("0 B");
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(qint64(bytes / 1024.0 + 0.5));
    if (bytes < 1024ll * 1024 * 1024)
        return QStringLiteral("%1 MB").arg(bytes / 1024.0 / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(bytes / 1024.0 / 1024.0 / 1024.0, 0, 'f', 2);
}

} // namespace

DictLibrary::DictLibrary(QObject *parent)
    : QAbstractListModel(parent)
    , m_settings(aquaSettingsPath(), QSettings::IniFormat)
{
    m_audioDeviceId = m_settings.value(QStringLiteral("audio/device")).toString();
    m_folders = m_settings.value(QStringLiteral("dictFolders")).toStringList();
    {
        // Normalise legacy/persisted entries (older builds stored file:// URLs).
        QStringList normalised;
        for (const QString &raw : m_folders) {
            const QString clean = localFolder(raw);
            if (!clean.isEmpty() && !normalised.contains(clean))
                normalised << clean;
        }
        m_folders = normalised;
    }
    const QString defaultFolder =
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
        + QStringLiteral("/AquaDicts");
    if (m_folders.isEmpty())
        m_folders << defaultFolder;
    if (!QFileInfo::exists(defaultFolder))
        QDir().mkpath(defaultFolder);

    const QString env = qEnvironmentVariable("AQUA_DICTS");
    if (!env.isEmpty()) {
        const auto parts = env.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        for (const QString &p : parts) {
            if (!m_folders.contains(p))
                m_folders << p;
        }
    }
    // Load persisted groups (name -> member dictionary paths) before scanning so
    // the active group filter is available to the first lookup.
    const QStringList storedGroups =
        m_settings.value(QStringLiteral("groups/names")).toStringList();
    for (const QString &name : storedGroups) {
        if (name.isEmpty())
            continue;
        m_groups.insert(name, m_settings.value(QStringLiteral("groups/") + name).toStringList());
    }
    m_activeGroup = m_settings.value(QStringLiteral("groups/active")).toString();

    rescan();
    applySavedOrder();
}

int DictLibrary::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_dicts.size();
}

QVariant DictLibrary::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_dicts.size())
        return {};
    const DictHandle &d = m_dicts.at(index.row());
    switch (role) {
    case NameRole:
        return d.name;
    case ColorKeyRole:
        return d.colorKey;
    case EnabledRole:
        return d.enabled;
    case WordCountRole:
        return d.source ? d.source->wordCount() : 0;
    case PathRole:
        return d.ifoPath;
    case SizeRole:
        return formatBytes(d.fileSize);
    case FolderRole:
        return QFileInfo(d.ifoPath).absolutePath();
    case DescriptionRole:
        return d.source ? d.source->description() : QString();
    default:
        return {};
    }
}

QHash<int, QByteArray> DictLibrary::roleNames() const
{
    return {{NameRole, "name"},
            {ColorKeyRole, "colorKey"},
            {EnabledRole, "enabled"},
            {WordCountRole, "wordCount"},
            {PathRole, "path"},
            {SizeRole, "size"},
            {FolderRole, "folder"},
            {DescriptionRole, "description"}};
}

int DictLibrary::totalCount() const
{
    return m_dicts.size();
}

int DictLibrary::enabledCount() const
{
    int n = 0;
    for (const auto &d : m_dicts)
        n += d.enabled ? 1 : 0;
    return n;
}

int DictLibrary::totalWords() const
{
    qint64 n = 0;
    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source)
            continue;
        n += d.source->wordCount();
    }
    return int(n);
}

QString DictLibrary::lastScanText() const
{
    if (!m_lastScan.isValid())
        return QStringLiteral("尚未扫描");
    const QDate today = QDate::currentDate();
    QString when;
    if (m_lastScan.date() == today)
        when = QStringLiteral("今天 ") + m_lastScan.toString(QStringLiteral("HH:mm"));
    else
        when = m_lastScan.toString(QStringLiteral("MM-dd HH:mm"));
    return QStringLiteral("%1 · %2 本词典").arg(when).arg(m_dicts.size());
}

void DictLibrary::addFolder(const QString &path)
{
    const QString clean = localFolder(path);
    if (clean.isEmpty() || m_folders.contains(clean))
        return;
    if (!QDir(clean).exists()) {
        m_lastError = QStringLiteral("文件夹不存在：%1").arg(clean);
        bumpRevision();
        emit countChanged();
        return;
    }
    m_folders << clean;
    persist();
    rescanAsync();
}

void DictLibrary::removeFolder(const QString &path)
{
    const QString clean = localFolder(path);
    if (!m_folders.contains(clean))
        return;
    m_folders.removeAll(clean);
    persist();
    rescanAsync();
}

void DictLibrary::removeFolderAt(int index)
{
    if (index < 0 || index >= m_folders.size())
        return;
    removeFolder(m_folders.at(index));
}

void DictLibrary::rescan()
{
    const QStringList disabled =
        m_settings.value(QStringLiteral("disabledDicts")).toStringList();

    QVector<DictHandle> loaded;
    QStringList errors;

    for (const QString &folder : m_folders) {
        if (!QDir(folder).exists())
            continue;
        QDirIterator it(folder, DictFormats::fileGlobs(), QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            DictHandle handle;
            handle.ifoPath = it.next();
            handle.fileSize = QFileInfo(handle.ifoPath).size();
            handle.enabled = !disabled.contains(handle.ifoPath);
            QStringList error;
            if (!loadHandle(handle, &error)) {
                errors << QStringLiteral("%1: %2")
                              .arg(QFileInfo(handle.ifoPath).fileName(), error.join(QStringLiteral("; ")));
                continue;
            }
            if (handle.enabled)
                handle.colorKey = colorForIndex(loaded.size());
            loaded.append(handle);
        }
    }

    beginResetModel();
    m_dicts = loaded;
    m_lastError = errors.join(QStringLiteral("\n"));
    endResetModel();

    m_lastScan = QDateTime::currentDateTime();
    bumpRevision();
    emit countChanged();
}

void DictLibrary::rescanAsync()
{
    if (m_scanning) {
        m_scanPending.storeRelease(1);
        return;
    }
    m_scanning = true;
    m_scanCancel.storeRelease(0);
    m_scanStatus = QStringLiteral("正在扫描词典…");
    emit scanningChanged();
    const int generation = ++m_scanGeneration;
    const QStringList folders = m_folders;
    const QStringList disabled =
        m_settings.value(QStringLiteral("disabledDicts")).toStringList();

    QtConcurrent::run([this, folders, disabled, generation] {
        QVector<DictHandle> loaded;
        QStringList errors;
        int found = 0;
        for (const QString &folder : folders) {
            if (m_scanCancel.loadAcquire() != 0)
                break;
            if (!QDir(folder).exists())
                continue;
            QDirIterator it(folder, DictFormats::fileGlobs(), QDir::Files,
                            QDirIterator::Subdirectories);
            while (it.hasNext()) {
                if (m_scanCancel.loadAcquire() != 0)
                    break;
                DictHandle handle;
                handle.ifoPath = it.next();
                handle.fileSize = QFileInfo(handle.ifoPath).size();
                handle.enabled = !disabled.contains(handle.ifoPath);
                QStringList error;
                if (!loadHandle(handle, &error)) {
                    errors << QStringLiteral("%1: %2")
                                  .arg(QFileInfo(handle.ifoPath).fileName(),
                                       error.join(QStringLiteral("; ")));
                    continue;
                }
                loaded.append(handle);
                ++found;
                if (found % 8 == 0) {
                    const int progress = found;
                    QMetaObject::invokeMethod(this, [this, generation, progress] {
                        if (generation != m_scanGeneration)
                            return;
                        m_scanStatus = QStringLiteral("正在扫描词典 %1 本…").arg(progress);
                        emit scanningChanged();
                    }, Qt::QueuedConnection);
                }
            }
        }
        const bool cancelled = m_scanCancel.loadAcquire() != 0;
        QMetaObject::invokeMethod(this, [this, loaded, errors, cancelled, generation]() mutable {
            if (generation != m_scanGeneration)
                return;
            if (cancelled) {
                m_scanning = false;
                m_scanStatus = QStringLiteral("已取消词典扫描");
                emit scanningChanged();
                return;
            }
            commitScanResult(std::move(loaded), errors, generation);
        }, Qt::QueuedConnection);
    });
}

void DictLibrary::commitScanResult(QVector<DictHandle> loaded, const QStringList &errors,
                                  int generation)
{
    if (generation != m_scanGeneration)
        return;
    int enabledIdx = 0;
    for (auto &d : loaded)
        d.colorKey = d.enabled ? colorForIndex(enabledIdx++) : QStringLiteral("label3");
    beginResetModel();
    m_dicts = std::move(loaded);
    m_lastError = errors.join(QStringLiteral("\n"));
    endResetModel();
    m_lastScan = QDateTime::currentDateTime();
    m_scanning = false;
    m_scanStatus.clear();
    emit scanningChanged();
    bumpRevision();
    emit countChanged();
    if (m_scanPending.loadAcquire() != 0) {
        m_scanPending.storeRelease(0);
        rescanAsync();
    }
}

void DictLibrary::cancelScan()
{
    if (!m_scanning)
        return;
    m_scanCancel.storeRelease(1);
    m_scanStatus = QStringLiteral("正在取消词典扫描…");
    emit scanningChanged();
}

bool DictLibrary::loadHandle(DictHandle &handle, QStringList *errors)
{
    QString error;
    QString formatId;
    auto source = DictFormats::open(handle.ifoPath, &error, &formatId);
    if (!source) {
        if (errors)
            *errors << error;
        handle.valid = false;
        handle.formatId.clear();
        handle.source.reset();
        return false;
    }
    handle.formatId = formatId;
    handle.source = source;
    handle.name = source->name();
    handle.valid = true;
    return true;
}

void DictLibrary::toggle(int row)
{
    if (row < 0 || row >= m_dicts.size())
        return;
    setEnabled(row, !m_dicts[row].enabled);
}

void DictLibrary::setEnabled(int row, bool enabled)
{
    if (row < 0 || row >= m_dicts.size() || m_dicts[row].enabled == enabled)
        return;

    QStringList disabled = m_settings.value(QStringLiteral("disabledDicts")).toStringList();
    if (enabled)
        disabled.removeAll(m_dicts[row].ifoPath);
    else
        disabled << m_dicts[row].ifoPath;
    m_settings.setValue(QStringLiteral("disabledDicts"), disabled);
    m_settings.sync();

    m_dicts[row].enabled = enabled;
    int enabledIdx = 0;
    for (auto &d : m_dicts)
        d.colorKey = d.enabled ? colorForIndex(enabledIdx++) : QStringLiteral("label3");

    emit dataChanged(index(0), index(m_dicts.size() - 1), {ColorKeyRole, EnabledRole});
    bumpRevision();
    emit countChanged();
}

void DictLibrary::setAllEnabled(bool enabled)
{
    for (int i = 0; i < m_dicts.size(); ++i)
        setEnabled(i, enabled);
}

void DictLibrary::openFolder(const QString &path)
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void DictLibrary::openDictionaryFolder(int row)
{
    if (row < 0 || row >= m_dicts.size())
        return;
    openFolder(QFileInfo(m_dicts[row].ifoPath).absolutePath());
}

void DictLibrary::reloadDictionary(int row)
{
    if (row < 0 || row >= m_dicts.size())
        return;
    DictHandle handle = m_dicts[row];
    QStringList error;
    if (!loadHandle(handle, &error)) {
        m_lastError = QStringLiteral("%1: %2")
                          .arg(QFileInfo(handle.ifoPath).fileName(),
                               error.join(QStringLiteral("; ")));
        bumpRevision();
        emit countChanged();
        return;
    }
    m_dicts[row] = handle;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx);
    bumpRevision();
    emit countChanged();
}

int DictLibrary::dictionaryCountInFolder(const QString &folder) const
{
    int n = 0;
    for (const auto &d : m_dicts) {
        if (QFileInfo(d.ifoPath).absolutePath().startsWith(folder))
            ++n;
    }
    return n;
}

QString DictLibrary::dictionaryPathInFolder(const QString &folder) const
{
    for (const auto &d : m_dicts) {
        if (QFileInfo(d.ifoPath).absolutePath().startsWith(folder))
            return d.ifoPath;
    }
    return {};
}

QVariantList DictLibrary::items(const QString &filter) const
{
    QVariantList list;
    for (int row = 0; row < m_dicts.size(); ++row) {
        const DictHandle &d = m_dicts.at(row);
        if (!filter.isEmpty() && !d.name.contains(filter, Qt::CaseInsensitive)
            && !d.ifoPath.contains(filter, Qt::CaseInsensitive)) {
            continue;
        }
        const QModelIndex idx = index(row);
        list << QVariantMap{{QStringLiteral("row"), row},
                            {QStringLiteral("name"), d.name},
                            {QStringLiteral("colorKey"), d.colorKey},
                            {QStringLiteral("enabled"), d.enabled},
                            {QStringLiteral("wordCount"), data(idx, WordCountRole)},
                            {QStringLiteral("size"), data(idx, SizeRole)},
                            {QStringLiteral("path"), d.ifoPath}};
    }
    return list;
}

QString DictLibrary::defaultFolder() const
{
    return m_folders.isEmpty() ? QString() : m_folders.first();
}

void DictLibrary::persist()
{
    m_settings.setValue(QStringLiteral("dictFolders"), m_folders);
    m_settings.setValue(QStringLiteral("groups/names"), m_groups.keys());
    for (auto it = m_groups.cbegin(); it != m_groups.cend(); ++it)
        m_settings.setValue(QStringLiteral("groups/") + it.key(), it.value());
    m_settings.setValue(QStringLiteral("groups/active"), m_activeGroup);
    QStringList order;
    order.reserve(m_dicts.size());
    for (const auto &d : m_dicts)
        order << d.ifoPath;
    m_settings.setValue(QStringLiteral("dictOrder"), order);
    // Explicit sync: diagnostic paths terminate with _exit() and never run
    // QSettings' destructor, which is where the write buffer would flush.
    m_settings.sync();
}

void DictLibrary::bumpRevision()
{
    ++m_revision;
}

QVector<ArticleSection> DictLibrary::lookup(const QString &word, int maxPerDict) const
{
    // Merge hits from the spelling as typed and from normalized variants
    // (full-width → half-width, case, Simplified ↔ Traditional, English
    // inflections). One section per dictionary, earliest variant wins, so a
    // partial exact match (e.g. only 2 dictionaries have "apples") is enriched
    // with the lemma "apple" instead of stopping there.
    const QString trimmed = word.trimmed();
    const QStringList variants = TextNormalize::queryVariants(trimmed);
    QVector<ArticleSection> sections;
    QSet<QString> seenDicts;
    QStringList contributors;

    for (const QString &variant : variants) {
        if (sections.size() >= 12)
            break;
        const QVector<ArticleSection> found = lookupExact(variant, maxPerDict);
        if (found.isEmpty())
            continue;
        contributors << variant;
        for (const ArticleSection &section : found) {
            if (seenDicts.contains(section.dictName))
                continue;
            seenDicts.insert(section.dictName);
            sections.append(section);
        }
    }
    if (sections.isEmpty())
        return sections;

    QString used;
    for (const QString &variant : contributors) {
        if (variant.compare(trimmed, Qt::CaseInsensitive) != 0) {
            used = variant;
            break;
        }
    }
    if (!used.isEmpty()) {
        const QString note = QStringLiteral(
                                 "<div class=\"lookup-note\">已按「%1」检索 "
                                 "<a href=\"entry://%2\">跳到该词条</a></div>")
                                 .arg(used.toHtmlEscaped(),
                                      QString::fromUtf8(QUrl::toPercentEncoding(used)));
        sections[0].html.prepend(ArticleHtml::rewriteCustomLinks(note));
    }
    return sections;
}

QVector<ArticleSection> DictLibrary::lookupExact(const QString &word, int maxPerDict) const
{
    QVector<ArticleSection> sections;
    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source)
            continue;
        if (!visibleInGroup(d))
            continue;
        // Fetch a few extra hits: pronunciation links often live in sibling
        // entries (apple / apple of one / …) that are not shown as cards.
        const auto hits = d.source->lookup(word, qMax(maxPerDict, 24));
        if (hits.isEmpty())
            continue;

        QString html;
        int shown = 0;
        for (const auto &hit : hits) {
            if (shown++ >= maxPerDict)
                break;
            html += QStringLiteral(
                        "<div class=\"hw-row\"><span class=\"hw\" style=\"font-size:24px\">%1</span></div>")
                        .arg(hit.first.toHtmlEscaped());
            html += inlineArticleResources(
                        ArticleHtml::rewriteCustomLinks(rewriteAudioElements(
                            normalizeDictMarkup(hit.second),
                            [this](const QString &u) {
                                return audioAvailabilityKnown(u) && audioAvailable(u);
                            })),
                        d.source.get());
            html += QStringLiteral("<hr style=\"border:0;border-top:1px solid var(--sep);margin:12px 0\">");
        }
        if (html.endsWith(QStringLiteral("<hr style=\"border:0;border-top:1px solid var(--sep);margin:12px 0\">")))
            html.chop(66);

        ArticleSection s;
        s.dictName = d.name;
        s.tag = QStringLiteral("%1 词").arg(d.source->wordCount());
        s.colorKey = d.colorKey;
        s.html = html;
        s.audioUrl = firstAudioUrl(html);
        // Hide the speaker until the container is known to hold the audio bytes.
        // Unknown URLs are probed in the background; audioProbeFinished() makes
        // the controller rebuild the page so the button can appear.
        if (!s.audioUrl.isEmpty() && !audioAvailable(s.audioUrl))
            s.audioUrl.clear();
        if (s.audioUrl.isEmpty()) {
            for (const auto &hit : hits) {
                const QString url = firstAudioUrl(hit.second);
                if (url.isEmpty())
                    continue;
                // Same rule as above: only known-available URLs may render a
                // button; unknown ones are probed in the background.
                if (audioAvailable(url)) {
                    s.audioUrl = url;
                    break;
                }
            }
        }
        sections.append(s);
    }
    return sections;
}

QStringList DictLibrary::suggestions(const QString &prefix, int max) const
{
    const QString trimmed = prefix.trimmed();
    if (trimmed.isEmpty() || max <= 0)
        return {};

    const QString folded = TextNormalize::foldForMatch(trimmed);
    struct Candidate
    {
        QString word;
        QString dict;
        int score = 0;
    };
    QHash<QString, Candidate> best;

    const auto consider = [&](const QString &word, const QString &dictName, int dictWeight,
                              const QString &matchPrefix) {
        if (word.isEmpty())
            return;
        const QString foldedWord = TextNormalize::foldForMatch(word);
        const QString foldedPrefix = TextNormalize::foldForMatch(matchPrefix);
        if (foldedPrefix.isEmpty() || !foldedWord.startsWith(foldedPrefix))
            return;
        int score = dictWeight * 2;
        if (word.compare(word, Qt::CaseSensitive) == 0) // no-op, keeps intent explicit
            score += 0;
        if (word == matchPrefix)
            score += 120;
        else if (word.startsWith(matchPrefix, Qt::CaseSensitive))
            score += 80;
        else if (word.startsWith(matchPrefix, Qt::CaseInsensitive))
            score += 50;
        else
            score += 20;
        score += qMax(0, 40 - word.size());
        const QString key = foldedWord;
        const auto existing = best.constFind(key);
        if (existing == best.constEnd() || existing->score < score)
            best.insert(key, Candidate{word, dictName, score});
    };

    // Direct prefix suggestions, plus stem-based ones for inflected English input
    // ("apples" → suggestions for "apple").
    QStringList prefixes{trimmed};
    for (const QString &lemma : TextNormalize::englishLemmas(trimmed))
        prefixes << lemma;
    if (folded != trimmed.toLower())
        prefixes << folded;

    for (const QString &matchPrefix : prefixes) {
        for (const auto &d : m_dicts) {
            if (!d.enabled || !d.valid || !d.source || !visibleInGroup(d))
                continue;
            const int weight = dictionaryWeight(d.name, TextNormalize::isAsciiWord(matchPrefix));
            for (const QString &w : d.source->suggestions(matchPrefix, max * 2))
                consider(w, d.name, weight, matchPrefix);
            if (best.size() >= max * 4)
                break;
        }
        if (!best.isEmpty() && matchPrefix == trimmed)
            break; // the original spelling already produced candidates
    }

    QVector<Candidate> ranked;
    ranked.reserve(best.size());
    for (auto it = best.cbegin(); it != best.cend(); ++it)
        ranked.append(it.value());
    std::stable_sort(ranked.begin(), ranked.end(),
                     [](const Candidate &a, const Candidate &b) {
                         if (a.score != b.score)
                             return a.score > b.score;
                         if (a.word.size() != b.word.size())
                             return a.word.size() < b.word.size();
                         return a.word < b.word;
                     });

    QStringList out;
    out.reserve(qMin(max, ranked.size()));
    for (const Candidate &c : ranked) {
        if (out.size() >= max)
            break;
        out.append(c.word);
    }
    return out;
}

// =====================================================================
// Full-text search (Xapian index maintained by the gdcore engine)
// =====================================================================

int DictLibrary::indexOfSource(const std::shared_ptr<DictSource> &source) const
{
    for (int i = 0; i < m_dicts.size(); ++i)
        if (m_dicts.at(i).source == source)
            return i;
    return -1;
}

int DictLibrary::ftsTotalCount() const
{
    int n = 0;
    for (const auto &d : m_dicts)
        if (d.enabled && d.valid && d.source && d.source->supportsFullText())
            ++n;
    return n;
}

int DictLibrary::ftsReadyCount() const
{
    int n = 0;
    for (const auto &d : m_dicts)
        if (d.enabled && d.valid && d.source && d.source->hasFullTextIndex())
            ++n;
    return n;
}

void DictLibrary::buildFullTextIndexes()
{
    if (m_ftsIndexing)
        return;

    m_ftsCancel.storeRelaxed(0);
    QVector<std::shared_ptr<DictSource>> todo;
    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source || !d.source->supportsFullText())
            continue;
        // Rebuild when the index is missing or older than the dictionary files.
        if (d.source->hasFullTextIndex() && !d.source->fullTextIndexIsStale())
            continue;
        todo.append(d.source);
    }

    qDebug("AQUA-FTS todo=%lld total=%d", (long long)todo.size(), ftsTotalCount());
    m_ftsIndexing = true;
    m_ftsProgressText = todo.isEmpty() ? QStringLiteral("全文索引已是最新")
                                       : QStringLiteral("准备建立全文索引…");
    emit ftsStatusChanged();
    if (todo.isEmpty()) {
        m_ftsIndexing = false;
        emit ftsStatusChanged();
        return;
    }

    const int total = todo.size();
    // Snapshot the per-dictionary workload so the progress text can show elapsed
    // time and an ETA (article counts are the only progress unit available: the
    // engine builds each dictionary in one blocking call).
    struct WorkItem
    {
        std::shared_ptr<DictSource> source;
        QString name;
        qint64 articles = 0;
    };
    QVector<WorkItem> items;
    items.reserve(total);
    for (const auto &source : todo) {
        const int row = indexOfSource(source);
        WorkItem item;
        item.source = source;
        item.name = (row >= 0) ? m_dicts.at(row).name : QString();
        item.articles = qMax(0, source ? source->wordCount() : 0);
        items.append(item);
    }
    QVector<qint64> remainingArticles(total + 1, 0);
    for (int i = total - 1; i >= 0; --i)
        remainingArticles[i] = remainingArticles[i + 1] + items.at(i).articles;

    int workers = 1;
    if (qEnvironmentVariableIsSet("AQUA_FTS_WORKERS"))
        workers = qEnvironmentVariableIntValue("AQUA_FTS_WORKERS");
    workers = qBound(1, workers, qMax(1, QThread::idealThreadCount()));
    if (workers > 1 && total > 1)
        qDebug("AQUA-FTS using %d parallel workers", workers);

    QElapsedTimer started;
    started.start();
    (void)QtConcurrent::run([this, items, total, workers, started, remainingArticles] {
        struct Result
        {
            qint64 elapsedMs = 0;
            bool cancelled = false;
        };
        QVector<Result> results(total);
        QAtomicInt nextIndex(0);
        QAtomicInt doneArticles(0);

        const auto formatDuration = [](qint64 ms) -> QString {
            const qint64 secs = ms / 1000;
            if (secs >= 60)
                return QStringLiteral("%1 分 %2 秒").arg(secs / 60).arg(secs % 60);
            return QStringLiteral("%1 秒").arg(secs);
        };

        const auto worker = [this, &items, &results, &nextIndex, &doneArticles, total,
                             started, remainingArticles, formatDuration] {
            for (;;) {
                const int i = nextIndex.fetchAndAddRelaxed(1);
                if (i >= total)
                    return;
                if (m_ftsCancel.loadRelaxed() != 0) {
                    results[i].cancelled = true;
                    return;
                }
                const WorkItem &item = items.at(i);
                const qint64 elapsed = started.elapsed();
                const qint64 done = doneArticles.loadRelaxed();
                const qint64 remaining = remainingArticles.at(i);
                const double rate = (elapsed > 0 && done > 0)
                                        ? double(done) * 1000.0 / double(elapsed)
                                        : 0.0;
                QString eta;
                if (rate > 0.0 && remaining > 0) {
                    const qint64 etaMs = qint64(double(remaining) * 1000.0 / rate);
                    eta = QStringLiteral("，预计剩余 %1").arg(formatDuration(etaMs));
                }
                const QString progressText =
                    QStringLiteral("建立全文索引 %1/%2：%3（已用 %4%5）")
                        .arg(i + 1)
                        .arg(total)
                        .arg(item.name, formatDuration(elapsed), eta);
                QMetaObject::invokeMethod(
                    this,
                    [this, progressText] {
                        m_ftsProgressText = progressText;
                        emit ftsStatusChanged();
                    },
                    Qt::QueuedConnection);

                QElapsedTimer dictTimer;
                dictTimer.start();
                QString error;
                item.source->buildFullTextIndex(&error, &m_ftsCancel);
                results[i].elapsedMs = dictTimer.elapsed();
                results[i].cancelled = error == QStringLiteral("已取消");
                if (!error.isEmpty() && !results[i].cancelled)
                    qWarning("FTS indexing failed (%s): %s", qUtf8Printable(item.name),
                             qUtf8Printable(error));
                if (!results[i].cancelled && error.isEmpty())
                    doneArticles.fetchAndAddRelaxed(item.articles);
            }
        };

        if (workers <= 1) {
            worker();
        } else {
            QThreadPool pool;
            pool.setMaxThreadCount(workers);
            QVector<QFuture<void>> tasks;
            tasks.reserve(workers);
            for (int i = 0; i < workers; ++i)
                tasks.append(QtConcurrent::run(&pool, worker));
            for (auto &task : tasks)
                task.waitForFinished();
        }

        int built = 0;
        qint64 wallMs = started.elapsed();
        for (const Result &r : results) {
            if (r.elapsedMs > 0)
                ++built;
        }
        qDebug("AQUA-FTS done: %d/%d dictionaries in %lld ms (workers=%d)", built, total,
               (long long)wallMs, workers);
        const bool cancelled = m_ftsCancel.loadRelaxed() != 0;
        QString finalText;
        if (cancelled)
            finalText = QStringLiteral("全文索引已取消（已建 %1/%2）").arg(built).arg(total);
        else
            finalText = QStringLiteral("全文索引完成：%1 本，用时 %2 秒")
                            .arg(built)
                            .arg(wallMs / 1000.0, 0, 'f', 1);
        QMetaObject::invokeMethod(
            this,
            [this, finalText] {
                m_ftsIndexing = false;
                m_ftsProgressText = finalText;
                emit ftsStatusChanged();
            },
            Qt::QueuedConnection);
    });
}

void DictLibrary::cancelFullTextIndexing()
{
    if (m_ftsIndexing)
        m_ftsCancel.storeRelaxed(1);
}

QStringList DictLibrary::fullTextForDictionary(int row, const QString &query, int max) const
{
    if (row < 0 || row >= m_dicts.size())
        return {};
    const auto &d = m_dicts.at(row);
    if (!d.source || !d.source->hasFullTextIndex())
        return {};
    return d.source->fullText(query, max);
}

namespace {

// Bounded Damerau-Levenshtein distance; returns threshold+1 once it is clear the
// strings cannot be close enough (keeps fuzzy search cheap).
int boundedEditDistance(const QString &a, const QString &b, int threshold)
{
    const int n = a.size();
    const int m = b.size();
    if (qAbs(n - m) > threshold)
        return threshold + 1;
    QVector<int> prev2, prev, cur;
    prev.resize(m + 1);
    prev2.resize(m + 1);
    cur.resize(m + 1);
    for (int j = 0; j <= m; ++j)
        prev[j] = j;
    for (int i = 1; i <= n; ++i) {
        cur[0] = i;
        int rowMin = cur[0];
        for (int j = 1; j <= m; ++j) {
            const int cost = (a.at(i - 1) == b.at(j - 1)) ? 0 : 1;
            int value = qMin(prev[j] + 1, qMin(cur[j - 1] + 1, prev[j - 1] + cost));
            if (i > 1 && j > 1 && a.at(i - 1) == b.at(j - 2)
                && a.at(i - 2) == b.at(j - 1))
                value = qMin(value, prev2[j - 2] + 1);
            cur[j] = value;
            rowMin = qMin(rowMin, value);
        }
        if (rowMin > threshold)
            return threshold + 1;
        std::swap(prev2, prev);
        std::swap(prev, cur);
    }
    return prev[m];
}

} // namespace

QVariantList DictLibrary::regexSearch(const QString &pattern, int maxPerDict)
{
    QVariantList grouped;
    const QString raw = pattern.trimmed();
    if (raw.isEmpty())
        return grouped;
    const QRegularExpression re(raw, QRegularExpression::CaseInsensitiveOption);
    if (!re.isValid())
        return grouped;
    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source || !visibleInGroup(d))
            continue;
        QStringList words;
        if (!d.source->regexHeadwords(re, maxPerDict, words) || words.isEmpty())
            continue;
        QVariantMap entry;
        entry.insert(QStringLiteral("dict"), d.name);
        entry.insert(QStringLiteral("colorKey"), d.colorKey);
        entry.insert(QStringLiteral("words"), words);
        grouped.append(entry);
    }
    return grouped;
}

QVariantList DictLibrary::fuzzySearch(const QString &word, int maxPerDict)
{
    QVariantList grouped;
    const QString raw = word.trimmed();
    if (raw.isEmpty())
        return grouped;
    const QString folded = TextNormalize::foldForMatch(raw);
    const int threshold = folded.size() <= 4 ? 1 : (folded.size() <= 8 ? 2 : 3);

    // Candidate sources per dictionary:
    //  * prefix suggestions for the first 1-3 characters,
    //  * edit-distance-1 variants of the query (deletions, transpositions and
    //    first-two-position substitutions for ASCII input) so typos in the
    //    beginning are still found.
    QStringList probeWords;
    for (int k = 1; k <= qMin(3, folded.size()); ++k)
        probeWords << folded.left(k);
    QStringList variants;
    const bool ascii = TextNormalize::isAsciiWord(raw);
    const QString lower = folded;
    for (int i = 0; i < lower.size(); ++i) {
        variants << lower.left(i) + lower.mid(i + 1); // deletion
        if (i + 1 < lower.size())
            variants << lower.left(i) + lower.at(i + 1) + lower.at(i) + lower.mid(i + 2);
    }
    if (ascii) {
        // Substitutions at the first two positions (catches "qpple").
        for (int pos = 0; pos < qMin(2, lower.size()); ++pos) {
            for (char c = 'a'; c <= 'z'; ++c) {
                QString v = lower;
                v[pos] = QLatin1Char(c);
                variants << v;
            }
        }
        // Insertions of characters already present in the query: covers doubled
        // letters such as "aple" -> "apple" without exploding the candidate set.
        for (int pos = 0; pos <= lower.size(); ++pos) {
            const int maxChar = qMin(lower.size(), 8);
            for (int c = 0; c < maxChar; ++c)
                variants << lower.left(pos) + lower.mid(c, 1) + lower.mid(pos);
        }
    }
    variants.removeDuplicates();
    probeWords << variants;

    struct Candidate
    {
        QString word;
        QString dict;
        QString colorKey;
        int distance = 999;
        int score = 999;
        int dictRow = 0;
    };
    QHash<QString, Candidate> best;

    for (int row = 0; row < m_dicts.size(); ++row) {
        const auto &d = m_dicts.at(row);
        if (!d.enabled || !d.valid || !d.source || !visibleInGroup(d))
            continue;
        for (const QString &probe : probeWords) {
            if (probe.isEmpty())
                continue;
            const QStringList suggestions = d.source->suggestions(probe, 200);
            for (const QString &candidateWord : suggestions) {
                const QString key = TextNormalize::foldForMatch(candidateWord);
                const int distance = boundedEditDistance(folded, key, threshold);
                if (distance > threshold)
                    continue;
                const auto it = best.constFind(key);
                if (it != best.constEnd() && it->distance <= distance)
                    continue;
                Candidate c;
                c.word = candidateWord;
                c.dict = d.name;
                c.colorKey = d.colorKey;
                c.distance = distance;
                c.dictRow = row;
                best.insert(key, c);
            }
        }
    }

    QVector<Candidate> ranked;
    ranked.reserve(best.size());
    for (auto it = best.cbegin(); it != best.cend(); ++it)
        ranked.append(it.value());
    // Ranking: edit distance first, then a bonus for candidates that are a single
    // adjacent transposition of the query (CJK swapped characters such as
    // 兴高 -> 高兴) and for a shared prefix, then shorter words.
    QVector<QPair<QString, Candidate>> scored;
    scored.reserve(ranked.size());
    for (const Candidate &c : ranked) {
        const QString foldedWord = TextNormalize::foldForMatch(c.word);
        int score = c.distance * 10;
        const auto isTransposition = [&folded](const QString &candidate) {
            if (candidate.size() != folded.size())
                return false;
            int first = -1;
            int count = 0;
            for (int i = 0; i < folded.size(); ++i) {
                if (candidate.at(i) == folded.at(i))
                    continue;
                if (first < 0)
                    first = i;
                if (++count > 2)
                    return false;
            }
            return count == 2 && first + 1 < folded.size()
                && candidate.at(first) == folded.at(first + 1)
                && candidate.at(first + 1) == folded.at(first);
        };
        if (isTransposition(foldedWord))
            score -= 5;
        // "Missing letter" typos (aple -> apple): the query is a subsequence.
        {
            int qi = 0;
            for (int i = 0; i < foldedWord.size() && qi < folded.size(); ++i) {
                if (foldedWord.at(i) == folded.at(qi))
                    ++qi;
            }
            if (qi == folded.size() && foldedWord.size() > folded.size())
                score -= 5;
        }
        int common = 0;
        while (common < qMin(folded.size(), foldedWord.size())
               && folded.at(common) == foldedWord.at(common))
            ++common;
        score -= qMin(common, 3);
        score += qAbs(folded.size() - foldedWord.size());
        Candidate withScore = c;
        withScore.score = score;
        scored.append({foldedWord, withScore});
    }
    std::stable_sort(scored.begin(), scored.end(),
                     [](const QPair<QString, Candidate> &a,
                        const QPair<QString, Candidate> &b) {
                         if (a.second.score != b.second.score)
                             return a.second.score < b.second.score;
                         if (a.second.word.size() != b.second.word.size())
                             return a.second.word.size() < b.second.word.size();
                         return a.second.word < b.second.word;
                     });

    QHash<QString, int> groupIndex;
    for (const auto &scoredItem : scored) {
        const Candidate &c = scoredItem.second;
        auto it = groupIndex.find(c.dict);
        if (it == groupIndex.end()) {
            QVariantMap entry;
            entry.insert(QStringLiteral("dict"), c.dict);
            entry.insert(QStringLiteral("colorKey"), c.colorKey);
            entry.insert(QStringLiteral("words"), QStringList());
            grouped.append(entry);
            it = groupIndex.insert(c.dict, grouped.size() - 1);
        }
        QVariantMap entry = grouped.at(it.value()).toMap();
        QStringList words = entry.value(QStringLiteral("words")).toStringList();
        if (words.size() >= maxPerDict)
            continue;
        words << c.word;
        entry.insert(QStringLiteral("words"), words);
        grouped[it.value()] = entry;
    }
    return grouped;
}

namespace {
qint64 directorySize(const QString &path)
{
    qint64 total = 0;
    QDirIterator it(path, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        total += QFileInfo(it.fileInfo()).size();
    }
    return total;
}

QString sizeText(qint64 bytes)
{
    if (bytes >= qint64(1024) * 1024 * 1024)
        return QStringLiteral("%1 GB").arg(double(bytes) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
    if (bytes >= 1024 * 1024)
        return QStringLiteral("%1 MB").arg(double(bytes) / (1024.0 * 1024.0), 0, 'f', 1);
    return QStringLiteral("%1 KB").arg(double(bytes) / 1024.0, 0, 'f', 0);
}
} // namespace

QString DictLibrary::headwordCacheText() const
{
    const QString dir = QFileInfo(aquaSettingsPath()).absolutePath()
        + QStringLiteral("/headwords");
    return QStringLiteral("词表缓存 %1").arg(sizeText(directorySize(dir)));
}

QString DictLibrary::fullTextIndexText() const
{
    const QString dir = QFileInfo(aquaSettingsPath()).absolutePath()
        + QStringLiteral("/gdcore-index");
    return QStringLiteral("全文索引 %1").arg(sizeText(directorySize(dir)));
}

void DictLibrary::clearHeadwordCache()
{
    const QString dir = QFileInfo(aquaSettingsPath()).absolutePath()
        + QStringLiteral("/headwords");
    QDir(dir).removeRecursively();
    bumpRevision();
    emit countChanged();
}

QStringList DictLibrary::semanticVocabulary(int maxTotal) const
{
    QStringList out;
    QSet<QString> seen;

    QVector<const DictHandle *> priority;
    QVector<const DictHandle *> rest;
    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source || !visibleInGroup(d))
            continue;
        const QString name = d.name;
        // Prefer dictionaries whose headwords are curated common vocabulary;
        // this improves semantic-search quality without a frequency corpus.
        const bool common = name.contains(QStringLiteral("现代汉语词典"))
            || name.contains(QStringLiteral("牛津高阶"))
            || name.contains(QStringLiteral("新世纪汉英"))
            || name.contains(QStringLiteral("朗文"))
            || name.contains(QStringLiteral("柯林斯"))
            || name.contains(QStringLiteral("剑桥"));
        (common ? priority : rest).append(&d);
    }

    auto sampleDict = [&](const DictHandle *d, int cap) {
        if (!d || cap <= 0 || out.size() >= maxTotal)
            return;
        QStringList words;
        if (!d->source->regexHeadwords(QRegularExpression(QStringLiteral(".*")), cap,
                                       words))
            return;
        // Sample evenly through the (sorted) headword list so one alphabetical
        // range cannot dominate the vector index.
        const int step = qMax(1, words.size() / qMax(1, cap));
        for (int i = 0; i < words.size() && out.size() < maxTotal; i += step) {
            const QString trimmed = words.at(i).trimmed();
            if (trimmed.isEmpty() || trimmed.size() > 30)
                continue;
            const QString key = trimmed.toCaseFolded();
            if (seen.contains(key))
                continue;
            seen.insert(key);
            out.append(trimmed);
        }
    };

    // 70% of the budget for common-vocabulary dictionaries, 30% for the rest.
    const int priorityBudget = priority.isEmpty() ? maxTotal : int(maxTotal * 0.7);
    const int restBudget = maxTotal - priorityBudget;
    const int priorityCap = priority.isEmpty() ? 0 : qMax(50, priorityBudget / priority.size());
    const int restCap = rest.isEmpty() ? 0 : qMax(50, restBudget / rest.size());
    for (const DictHandle *d : priority)
        sampleDict(d, priorityCap);
    for (const DictHandle *d : rest)
        sampleDict(d, restCap);
    return out;
}

QVariantList DictLibrary::fullTextSearch(const QString &query, int maxPerDict)
{
    QVariantList grouped;
    const QString q = query.trimmed();
    if (q.isEmpty())
        return grouped;
    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source || !d.source->hasFullTextIndex())
            continue;
        if (!visibleInGroup(d))
            continue;
        const QStringList words = d.source->fullText(q, maxPerDict);
        if (words.isEmpty())
            continue;
        QVariantMap entry;
        entry.insert(QStringLiteral("dict"), d.name);
        entry.insert(QStringLiteral("colorKey"), d.colorKey);
        entry.insert(QStringLiteral("words"), words);
        grouped.append(entry);
    }
    return grouped;
}
QVariantMap DictLibrary::mddStats(const QString &word, int maxSamples)
{
    QVariantMap result;
    int refs = 0, relative = 0, resolved = 0, bresTotal = 0, bresResolved = 0;
    QHash<QString, int> byScheme;
    QStringList misses;

    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source)
            continue;
        for (const auto &hit : d.source->lookup(word, 100)) {
            static const QRegularExpression re(
                QStringLiteral("(?:src|href)\\s*=\\s*[\"']([^\"']+)[\"']"));
            auto it = re.globalMatch(hit.second);
            while (it.hasNext()) {
                const QString url = it.next().captured(1).trimmed();
                if (url.isEmpty() || url.startsWith(QLatin1Char('#')))
                    continue;
                ++refs;
                const int sep = url.indexOf(QLatin1String("://"));
                if (sep > 0) {
                    const QString scheme = url.left(sep).toLower();
                    ++byScheme[scheme];
                    if (scheme == QLatin1String("bres")) {
                        const QString rest = url.mid(sep + 3);
                        const int slash = rest.indexOf(QLatin1Char('/'));
                        const QString dictId = slash > 0 ? rest.left(slash) : rest;
                        const QString path = slash > 0 ? rest.mid(slash + 1) : QString();
                        QString mime;
                        QByteArray data = gdcoreResource(dictId, path, &mime);
                        if (data.isEmpty() && !path.startsWith(QLatin1Char('/')))
                            data = gdcoreResource(dictId, QLatin1Char('/') + path, &mime);
                        ++bresTotal;
                        if (!data.isEmpty()) {
                            ++bresResolved;
                        } else if (misses.size() < maxSamples) {
                            misses << QStringLiteral("%1 | bres:%2 | %3").arg(d.name, path, mime);
                        }
                    }
                    continue;
                }
                if (url.contains(QLatin1Char(':'))) {
                    ++byScheme[QStringLiteral("other")];
                    continue;
                }
                ++relative;
                bool ok = !d.source->resource(url).isEmpty();
                if (!ok && !url.startsWith(QLatin1Char('/')))
                    ok = !d.source->resource(QLatin1Char('/') + url).isEmpty();
                if (ok) {
                    ++resolved;
                } else if (misses.size() < maxSamples) {
                    misses << QStringLiteral("%1 | %2").arg(d.name, url);
                }
            }
        }
    }

    result.insert(QStringLiteral("refs"), refs);
    result.insert(QStringLiteral("relative"), relative);
    result.insert(QStringLiteral("resolved"), resolved);
    result.insert(QStringLiteral("bresTotal"), bresTotal);
    result.insert(QStringLiteral("bresResolved"), bresResolved);
    QVariantMap schemes;
    for (auto it = byScheme.cbegin(); it != byScheme.cend(); ++it)
        schemes.insert(it.key(), it.value());
    result.insert(QStringLiteral("schemes"), schemes);
    result.insert(QStringLiteral("misses"), misses);
    return result;
}
QVariantMap DictLibrary::linkStats(const QString &word, int maxSamples)
{
    QVariantMap result;
    QHash<QString, int> actions;
    QHash<QString, int> schemes;
    QString firstAudio;
    QString firstWordLink;
    QStringList mappingSamples;
    QStringList unknownSchemeSamples;
    QStringList ignoredSamples;
    int total = 0;

    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source)
            continue;
        for (const auto &hit : d.source->lookup(word, 50)) {
            static const QRegularExpression re(
                QStringLiteral("<a\\b[^>]*href\\s*=\\s*[\"']([^\"']+)[\"']"),
                QRegularExpression::CaseInsensitiveOption);
            auto it = re.globalMatch(hit.second);
            while (it.hasNext()) {
                const QString url = it.next().captured(1).trimmed();
                if (url.isEmpty())
                    continue;
                ++total;
                const QVariantMap link = LinkUtils::resolve(url);
                const QString action = link.value(QStringLiteral("action")).toString();
                ++actions[action];
                const int sep = url.indexOf(QLatin1String("://"));
                const QString scheme =
                    sep > 0 ? url.left(sep).toLower()
                            : (url.startsWith(QLatin1Char('#')) ? QStringLiteral("anchor-raw")
                                                                 : QStringLiteral("relative"));
                ++schemes[scheme];
                if (action == QLatin1String("audio") && firstAudio.isEmpty())
                    firstAudio = url;
                if (action == QLatin1String("word") && firstWordLink.isEmpty()) {
                    const QVariantMap linkWord = LinkUtils::resolve(url);
                    firstWordLink = linkWord.value(QStringLiteral("word")).toString();
                }
                if (mappingSamples.size() < maxSamples) {
                    mappingSamples << QStringLiteral("%1 -> %2(%3)").arg(
                        url, action, link.value(QStringLiteral("word")).toString());
                }
                if (action == QLatin1String("ignore") && unknownSchemeSamples.size() < maxSamples) {
                    if (sep > 0 && scheme != QLatin1String("mailto") && scheme != QLatin1String("javascript"))
                        unknownSchemeSamples << QStringLiteral("%1 | %2").arg(d.name, url);
                    else
                        ignoredSamples << QStringLiteral("%1 | %2").arg(d.name, url);
                }
            }
        }
    }

    QVariantMap actionMap;
    for (auto it = actions.cbegin(); it != actions.cend(); ++it)
        actionMap.insert(it.key(), it.value());
    QVariantMap schemeMap;
    for (auto it = schemes.cbegin(); it != schemes.cend(); ++it)
        schemeMap.insert(it.key(), it.value());
    result.insert(QStringLiteral("total"), total);
    result.insert(QStringLiteral("actions"), actionMap);
    result.insert(QStringLiteral("schemes"), schemeMap);
    result.insert(QStringLiteral("firstAudio"), firstAudio);
    result.insert(QStringLiteral("firstWordLink"), firstWordLink);
    result.insert(QStringLiteral("unknown"), unknownSchemeSamples);
    result.insert(QStringLiteral("mappings"), mappingSamples);
    result.insert(QStringLiteral("ignored"), ignoredSamples);
    return result;
}

namespace {

// Find the first pronunciation URL inside an entry's HTML.
QString firstAudioUrl(const QString &html)
{
    static const QRegularExpression re(
        QStringLiteral("(?:gdau|audio|sound|snd)://[^\"'<>\\s\\)]+"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = re.match(html);
    return m.hasMatch() ? m.captured(0) : QString();
}

// Strip markup down to a short plain-text gloss for the translation view.
QString plainGloss(const QString &html, int maxChars = 160)
{
    QString text = html;
    static const QRegularExpression style(
        QStringLiteral("<(script|style)[^>]*>.*?</\\1>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    text.remove(style);
    text.remove(QRegularExpression(QStringLiteral("<[^>]+>")));
    text.replace(QLatin1String("&nbsp;"), QLatin1String(" "));
    text.replace(QLatin1String("&amp;"), QLatin1String("&"));
    text.replace(QLatin1String("&lt;"), QLatin1String("<"));
    text.replace(QLatin1String("&gt;"), QLatin1String(">"));
    text.replace(QLatin1String("&quot;"), QLatin1String("\""));
    text.replace(QLatin1String("&#39;"), QLatin1String("'"));
    text = text.simplified();
    if (text.size() > maxChars)
        text = text.left(maxChars).trimmed() + QStringLiteral("…");
    return text;
}

} // namespace

bool DictLibrary::startPlayback(const QByteArray &raw)
{
    if (raw.isEmpty())
        return false;

    // MDict dictionaries usually ship Speex in an Ogg container (.spx). The
    // format is inspected and logged before handing the buffer to QMediaPlayer.
    const QString format = sniffMime(raw);
    const quint64 bytes = quint64(raw.size());
    const bool oggSpeex = raw.startsWith("OggS")
        && raw.contains(QByteArray("Speex   "));

    // Preferred path: decode with QAudioDecoder and push PCM through QAudioSink —
    // the same route the settings' test tone proved audible. QMediaPlayer moves
    // its position without producing sound on this machine.
    if (playPcmViaSink(raw))
        return true;

    if (!m_player) {
        m_audioOutput = std::make_unique<QAudioOutput>();
        m_player = std::make_unique<QMediaPlayer>();
        m_player->setAudioOutput(m_audioOutput.get());
        QObject::connect(m_player.get(), &QMediaPlayer::mediaStatusChanged, m_player.get(),
                         [this](QMediaPlayer::MediaStatus status) {
                             m_audioStatus = int(status);
                             if (audioDebugEnabled()) fprintf(stderr, "[audio] status=%d\n", int(status));
                             fflush(stderr);
                         });
        QObject::connect(m_player.get(), &QMediaPlayer::errorOccurred, m_player.get(),
                         [this](QMediaPlayer::Error error, const QString &message) {
                             m_audioError = message.isEmpty()
                                 ? QStringLiteral("error %1").arg(int(error))
                                 : message;
                             if (audioDebugEnabled()) fprintf(stderr, "[audio] error=%d msg=%s\n", int(error),
                                     qUtf8Printable(message));
                             fflush(stderr);
                         });
        QObject::connect(m_player.get(), &QMediaPlayer::playbackStateChanged, m_player.get(),
                         [](QMediaPlayer::PlaybackState state) {
                             if (audioDebugEnabled()) fprintf(stderr, "[audio] playbackState=%d\n", int(state));
                             fflush(stderr);
                         });
    }

    // Route to the device the user picked (empty = system default).
    if (!m_audioDeviceId.isEmpty()) {
        const auto devices = QMediaDevices::audioOutputs();
        for (const QAudioDevice &dev : devices) {
            if (QString::fromUtf8(dev.id()) == m_audioDeviceId) {
                if (m_audioOutput->device().id() != dev.id()) {
                    if (audioDebugEnabled()) fprintf(stderr, "[audio] switching device to %s\n",
                            qUtf8Printable(dev.description()));
                    m_audioOutput->setDevice(dev);
                }
                break;
            }
        }
    }

    if (audioDebugEnabled()) fprintf(stderr, "[audio] start format=%s bytes=%llu spx=%d device=%s vol=%.2f\n",
            qUtf8Printable(format), static_cast<unsigned long long>(bytes), int(oggSpeex),
            qUtf8Printable(m_audioOutput->device().description()),
            double(m_audioOutput ? m_audioOutput->volume() : -1.0));
    fflush(stderr);

    m_audioBuffer = std::make_unique<QBuffer>();
    m_audioBuffer->setData(raw);
    m_audioBuffer->open(QIODevice::ReadOnly);
    m_player->setSourceDevice(m_audioBuffer.get(), QUrl());
    m_player->play();
    return true;
}

bool DictLibrary::playArticleSound(const QString &url)
{
    QByteArray data;
    const QString raw = url.trimmed();
    if (raw.startsWith(QLatin1String("gdau://")) || raw.startsWith(QLatin1String("audio://"))) {
#ifdef GDPP_WITH_GDCCORE
        const int sep = raw.indexOf(QLatin1String("://"));
        const QString rest = raw.mid(sep + 3);
        const int slash = rest.indexOf(QLatin1Char('/'));
        const QString dictId = slash > 0 ? rest.left(slash) : rest;
        const QString path = slash > 0 ? rest.mid(slash + 1) : QString();
        QString mime;
        data = gdcoreResource(dictId, path, &mime);
#endif
    } else {
        // sound:// / snd:// carry a bare MDD path: ask each dictionary in turn.
        QString path = raw;
        const int sep = raw.indexOf(QLatin1String("://"));
        if (sep > 0)
            path = raw.mid(sep + 3);
        path = QUrl::fromPercentEncoding(path.toUtf8());
        for (const auto &d : m_dicts) {
            if (!d.enabled || !d.valid || !d.source)
                continue;
            data = d.source->resource(path);
            if (data.isEmpty())
                data = d.source->resource(QLatin1Char('/') + path);
            if (!data.isEmpty())
                break;
        }
    }
    if (data.isEmpty()) {
        emit audioPlaybackFailed(QStringLiteral(
            "这本词典没有附带该音节的音频数据（可能缺少 Sound.mdd）"));
        return false;
    }
    return startPlayback(data);
}

bool DictLibrary::playWordSound(const QString &word)
{
    const QString trimmed = word.trimmed();
    if (trimmed.isEmpty())
        return false;

    // 1) Look the word up and use the audio link the dictionary itself emits.
    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source || !visibleInGroup(d))
            continue;
        const auto hits = d.source->lookup(trimmed, 1);
        for (const auto &hit : hits) {
            const QString url = firstAudioUrl(hit.second);
            if (!url.isEmpty() && playArticleSound(url))
                return true;
        }
        // 2) Fall back to conventional MDD resource names.
        const QStringList exts = {QStringLiteral(".spx"), QStringLiteral(".mp3"),
                                  QStringLiteral(".wav"), QStringLiteral(".ogg")};
        const QString lower = trimmed.toLower();
        for (const QString &ext : exts) {
            for (const QString &candidate : {lower + ext, lower + QLatin1Char('#') + ext,
                                             QStringLiteral("sound/") + lower + ext}) {
                const QByteArray data = d.source->resource(candidate);
                if (!data.isEmpty() && startPlayback(data))
                    return true;
            }
        }
    }
    return false;
}

QVariantList DictLibrary::glossesFor(const QString &word, int maxDicts) const
{
    QVariantList out;
    if (word.trimmed().isEmpty() || maxDicts <= 0)
        return out;

    const bool asciiWord = word.at(0).unicode() < 0x2e80;

    struct Candidate
    {
        int score = 0;
        QString dict;
        QString head;
        QString text;
        QString colorKey;
    };
    QVector<Candidate> candidates;

    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source || !visibleInGroup(d))
            continue;
        const auto hits = d.source->lookup(word, 12);
        for (const auto &hit : hits) {
            // Only exact headword matches: fuzzy/nearest hits from reverse-lookup
            // dictionaries would otherwise produce completely unrelated glosses.
            if (cleanHeadword(hit.first).compare(word, Qt::CaseInsensitive) != 0)
                continue;
            const QString text = plainGloss(hit.second);
            if (text.isEmpty())
                continue;
            Candidate c;
            c.score = dictionaryWeight(d.name, asciiWord);
            c.dict = d.name;
            c.head = hit.first;
            c.text = text;
            c.colorKey = d.colorKey;
            candidates.append(c);
            break;
        }
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate &a, const Candidate &b) { return a.score > b.score; });
    for (const Candidate &c : candidates) {
        QVariantMap item;
        item.insert(QStringLiteral("dict"), c.dict);
        item.insert(QStringLiteral("word"), c.head);
        item.insert(QStringLiteral("text"), c.text);
        item.insert(QStringLiteral("colorKey"), c.colorKey);
        out.append(item);
        if (out.size() >= maxDicts)
            break;
    }
    return out;
}
// =====================================================================
// Dictionary groups + chip ordering
// =====================================================================

// Group membership compares dictionary paths. Stored members may use native
// separators (from older settings or the AQUA_MAKE_GROUP hook) while the scan
// reports forward slashes, so compare a normalized key instead of raw strings.
static QString dictPathKey(const QString &path)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(path)).toLower();
}

static bool groupHasPath(const QStringList &members, const QString &path)
{
    const QString key = dictPathKey(path);
    for (const QString &member : members) {
        if (dictPathKey(member) == key)
            return true;
    }
    return false;
}

int DictLibrary::visibleDictCount() const
{
    int count = 0;
    for (const auto &d : m_dicts) {
        if (d.enabled && d.valid && d.source && visibleInGroup(d))
            ++count;
    }
    return count;
}

bool DictLibrary::visibleInGroup(const DictHandle &handle) const
{
    if (m_activeGroup.isEmpty())
        return true;
    const auto it = m_groups.constFind(m_activeGroup);
    if (it == m_groups.constEnd())
        return true;
    return groupHasPath(it.value(), handle.ifoPath);
}

void DictLibrary::setActiveGroup(const QString &name)
{
    const QString clean = (name == QLatin1String("全部词典")) ? QString() : name;
    if (m_activeGroup == clean)
        return;
    m_activeGroup = clean;
    m_settings.setValue(QStringLiteral("groups/active"), m_activeGroup);
    m_settings.sync();
    emit activeGroupChanged();
    emit countChanged();
}

QStringList DictLibrary::groupNames() const
{
    return m_groups.keys();
}

int DictLibrary::groupCount(const QString &name) const
{
    if (name.isEmpty() || name == QLatin1String("全部词典"))
        return enabledCount();
    const auto it = m_groups.constFind(name);
    if (it == m_groups.constEnd())
        return 0;
    int count = 0;
    for (const auto &d : m_dicts)
        if (d.enabled && groupHasPath(it.value(), d.ifoPath))
            ++count;
    return count;
}

void DictLibrary::createGroup(const QString &name)
{
    const QString clean = name.trimmed();
    if (clean.isEmpty() || m_groups.contains(clean))
        return;
    m_groups.insert(clean, QStringList());
    persist();
    emit groupsChanged();
}

void DictLibrary::deleteGroup(const QString &name)
{
    if (!m_groups.contains(name))
        return;
    m_groups.remove(name);
    if (m_activeGroup == name)
        setActiveGroup(QString());
    persist();
    emit groupsChanged();
}

QStringList DictLibrary::groupMembers(const QString &name) const
{
    return m_groups.value(name);
}

void DictLibrary::setGroupMember(const QString &name, const QString &path, bool member)
{
    if (!m_groups.contains(name))
        return;
    QStringList &members = m_groups[name];
    const QString canonical = QDir::cleanPath(QDir::fromNativeSeparators(path));
    if (member) {
        if (!groupHasPath(members, canonical))
            members << canonical;
    } else {
        const QString key = dictPathKey(canonical);
        for (int i = members.size() - 1; i >= 0; --i) {
            if (dictPathKey(members.at(i)) == key)
                members.removeAt(i);
        }
    }
    persist();
    emit groupsChanged();
    emit countChanged();
}

QStringList DictLibrary::dictionaryPaths() const
{
    QStringList paths;
    paths.reserve(m_dicts.size());
    for (const auto &d : m_dicts)
        paths << d.ifoPath;
    return paths;
}

QString DictLibrary::dictionaryPathAt(int row) const
{
    if (row < 0 || row >= m_dicts.size())
        return {};
    return m_dicts.at(row).ifoPath;
}

void DictLibrary::moveDictionary(int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= m_dicts.size() || to >= m_dicts.size())
        return;
    beginMoveRows(QModelIndex(), from, from, QModelIndex(),
                  to > from ? to + 1 : to);
    m_dicts.move(from, to);
    endMoveRows();
    persist();
    bumpRevision();
    emit countChanged();
}

void DictLibrary::applySavedOrder()
{
    const QStringList order = m_settings.value(QStringLiteral("dictOrder")).toStringList();
    if (order.isEmpty() || m_dicts.size() < 2)
        return;
    QVector<DictHandle> sorted;
    QSet<QString> used;
    sorted.reserve(m_dicts.size());
    for (const QString &path : order) {
        if (used.contains(path))
            continue;
        for (const auto &d : m_dicts) {
            if (d.ifoPath == path) {
                sorted.append(d);
                used.insert(path);
                break;
            }
        }
    }
    if (sorted.size() == m_dicts.size()) {
        m_dicts = sorted;
        bumpRevision();
    }
}

bool DictLibrary::containsWord(const QString &word) const
{
    if (word.trimmed().isEmpty())
        return false;
    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source || !visibleInGroup(d))
            continue;
        const auto hits = d.source->lookup(word, 12);
        for (const auto &hit : hits) {
            if (cleanHeadword(hit.first).compare(word, Qt::CaseInsensitive) == 0)
                return true;
        }
    }
    return false;
}

QString DictLibrary::audioDebugInfo() const
{
    QString info = QStringLiteral("status=%1").arg(m_audioStatus);
    if (!m_audioError.isEmpty())
        info += QStringLiteral(" error=%1").arg(m_audioError);
    if (m_player) {
        info += QStringLiteral(" pos=%1/%2 state=%3")
                    .arg(m_player->position())
                    .arg(m_player->duration())
                    .arg(int(m_player->playbackState()));
    } else {
        info += QStringLiteral(" player=null");
    }
    return info;
}

QVariantList DictLibrary::audioDevices() const
{
    QVariantList out;
    const QAudioDevice def = QMediaDevices::defaultAudioOutput();
    const auto devices = QMediaDevices::audioOutputs();
    for (const QAudioDevice &dev : devices) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), QString::fromUtf8(dev.id()));
        item.insert(QStringLiteral("name"), dev.description());
        item.insert(QStringLiteral("isDefault"), dev.id() == def.id());
        out.append(item);
    }
    return out;
}

QString DictLibrary::audioDevice() const
{
    return m_audioDeviceId;
}

void DictLibrary::setAudioDevice(const QString &id)
{
    if (m_audioDeviceId == id)
        return;
    m_audioDeviceId = id;
    m_settings.setValue(QStringLiteral("audio/device"), id);
    m_settings.sync();
    if (m_audioOutput) {
        const auto devices = QMediaDevices::audioOutputs();
        for (const QAudioDevice &dev : devices) {
            if (QString::fromUtf8(dev.id()) == id) {
                m_audioOutput->setDevice(dev);
                break;
            }
        }
    }
}

QString DictLibrary::playTestTone()
{
    ensureEndpointAudible();
    // Independent of QMediaPlayer: write PCM straight into a QAudioSink so the
    // state/error of the endpoint is visible even when media playback is silent.
    QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (!m_audioDeviceId.isEmpty()) {
        for (const QAudioDevice &dev : QMediaDevices::audioOutputs()) {
            if (QString::fromUtf8(dev.id()) == m_audioDeviceId) {
                device = dev;
                break;
            }
        }
    }
    if (device.isNull())
        return QStringLiteral("device=<none> (no audio output available)");

    QAudioFormat format = device.preferredFormat();
    format.setChannelCount(qMin(2, qMax(1, format.channelCount())));
    if (format.sampleFormat() != QAudioFormat::Int16
        && format.sampleFormat() != QAudioFormat::Float)
        format.setSampleFormat(QAudioFormat::Int16);
    if (!device.isFormatSupported(format))
        format = device.preferredFormat();

    const int rate = format.sampleRate() > 0 ? format.sampleRate() : 44100;
    const int channels = qMax(1, format.channelCount());
    const int totalFrames = int(rate * 0.7);
    QByteArray pcm;
    pcm.resize(totalFrames * channels
               * (format.sampleFormat() == QAudioFormat::Float ? 4 : 2));
    const double twoPi = 6.283185307179586;
    for (int i = 0; i < totalFrames; ++i) {
        const double t = double(i) / rate;
        const double env = qMin(1.0, qMin(t / 0.03, (0.7 - t) / 0.05));
        const double sample = qSin(twoPi * 440.0 * t) * 0.28 * qMax(0.0, env);
        for (int ch = 0; ch < channels; ++ch) {
            const int offset = (i * channels + ch)
                * (format.sampleFormat() == QAudioFormat::Float ? 4 : 2);
            if (format.sampleFormat() == QAudioFormat::Float) {
                const float value = float(sample);
                memcpy(pcm.data() + offset, &value, sizeof(float));
            } else {
                const qint16 value = qint16(qBound(-1.0, sample, 1.0) * 32767.0);
                memcpy(pcm.data() + offset, &value, sizeof(qint16));
            }
        }
    }

    QAudioSink sink(device, format);
    QBuffer buffer;
    buffer.setData(pcm);
    buffer.open(QIODevice::ReadOnly);
    sink.start(&buffer);
    // Let the backend actually start before sampling its state.
    QEventLoop loop;
    QTimer::singleShot(250, &loop, &QEventLoop::quit);
    loop.exec();
    const QString info = QStringLiteral("device=%1 state=%2 error=%3 bytes=%4")
                             .arg(device.description())
                             .arg(int(sink.state()))
                             .arg(int(sink.error()))
                             .arg(pcm.size());
    fprintf(stderr, "[audio] tone %s\n", qUtf8Printable(info));
    fflush(stderr);
    return info;
}

#ifdef Q_OS_WIN
// --- Windows Core Audio endpoint helpers -----------------------------------
// Qt reports an active sink even when the endpoint is muted or at 0 volume, so
// the settings' "test sound" also inspects and repairs the endpoint state.
#include <windows.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>

namespace {

IAudioEndpointVolume *endpointVolumeFor(const QString &deviceId)
{
    IMMDeviceEnumerator *enumerator = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                __uuidof(IMMDeviceEnumerator),
                                reinterpret_cast<void **>(&enumerator))))
        return nullptr;
    IMMDevice *device = nullptr;
    HRESULT hr = E_FAIL;
    if (!deviceId.isEmpty()) {
        const std::wstring wide = deviceId.toStdWString();
        hr = enumerator->GetDevice(wide.c_str(), &device);
    }
    if (FAILED(hr))
        hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
    enumerator->Release();
    if (FAILED(hr) || !device)
        return nullptr;
    IAudioEndpointVolume *volume = nullptr;
    hr = device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                          reinterpret_cast<void **>(&volume));
    device->Release();
    return FAILED(hr) ? nullptr : volume;
}

} // namespace
#endif

QString DictLibrary::audioEndpointStatus() const
{
#ifdef Q_OS_WIN
    IAudioEndpointVolume *volume = endpointVolumeFor(m_audioDeviceId);
    if (!volume)
        return QStringLiteral("endpoint=unavailable");
    BOOL muted = FALSE;
    float level = 0.0f;
    volume->GetMute(&muted);
    volume->GetMasterVolumeLevelScalar(&level);
    volume->Release();
    return QStringLiteral("muted=%1 volume=%2").arg(int(muted)).arg(double(level), 0, 'f', 2);
#else
    return QStringLiteral("endpoint=unsupported");
#endif
}

bool DictLibrary::ensureEndpointAudible()
{
#ifdef Q_OS_WIN
    IAudioEndpointVolume *volume = endpointVolumeFor(m_audioDeviceId);
    if (!volume)
        return false;
    BOOL muted = FALSE;
    volume->GetMute(&muted);
    if (muted)
        volume->SetMute(FALSE, nullptr);
    float level = 0.0f;
    volume->GetMasterVolumeLevelScalar(&level);
    if (level < 0.6f)
        volume->SetMasterVolumeLevelScalar(0.8f, nullptr);
    volume->Release();
    return true;
#else
    return false;
#endif
}

bool DictLibrary::playPcmViaSink(const QByteArray &data)
{
    const bool debug = audioDebugEnabled();

    QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (!m_audioDeviceId.isEmpty()) {
        for (const QAudioDevice &dev : QMediaDevices::audioOutputs()) {
            if (QString::fromUtf8(dev.id()) == m_audioDeviceId) {
                device = dev;
                break;
            }
        }
    }
    if (device.isNull())
        return false;

    QBuffer input;
    input.setData(data);
    input.open(QIODevice::ReadOnly);

    QAudioDecoder decoder;
    // Decode straight into the endpoint's preferred format: handing the sink a
    // format it does not support produces silence even though the sink reports
    // Idle/no-error.
    {
        QAudioFormat target = device.preferredFormat();
        if (!device.isFormatSupported(target))
            target = device.preferredFormat();
        decoder.setAudioFormat(target);
    }
    decoder.setSourceDevice(&input);

    QByteArray pcm;
    QAudioFormat format;
    bool failed = false;
    QEventLoop loop;
    QObject::connect(&decoder, &QAudioDecoder::bufferReady, &loop, [&]() {
        const QAudioBuffer buffer = decoder.read();
        if (!buffer.isValid())
            return;
        format = buffer.format();
        const int bytes = buffer.byteCount();
        if (bytes > 0)
            pcm.append(reinterpret_cast<const char *>(buffer.constData<int>()), bytes);
    });
    QObject::connect(&decoder, &QAudioDecoder::finished, &loop, &QEventLoop::quit);
    QObject::connect(&decoder, QOverload<QAudioDecoder::Error>::of(&QAudioDecoder::error),
                     &loop, [&](QAudioDecoder::Error error) {
                         failed = true;
                         if (debug)
                             fprintf(stderr, "[audio] decoder error=%d\n", int(error));
                         loop.quit();
                     });
    QTimer::singleShot(3000, &loop, &QEventLoop::quit);
    decoder.start();
    loop.exec();
    decoder.stop();

    if (failed || pcm.isEmpty() || !format.isValid()) {
        emit audioPlaybackFailed(QStringLiteral("解码失败（输出设备：%1）").arg(device.description()));
        return false;
    }

    // Peak amplitude tells us whether the clip actually contains sound.
    double peak = 0.0;
    if (format.sampleFormat() == QAudioFormat::Float) {
        const float *samples = reinterpret_cast<const float *>(pcm.constData());
        const qsizetype count = pcm.size() / qsizetype(sizeof(float));
        for (qsizetype i = 0; i < count; ++i)
            peak = qMax(peak, double(qAbs(samples[i])));
    } else if (format.sampleFormat() == QAudioFormat::Int16) {
        const qint16 *samples = reinterpret_cast<const qint16 *>(pcm.constData());
        const qsizetype count = pcm.size() / qsizetype(sizeof(qint16));
        for (qsizetype i = 0; i < count; ++i)
            peak = qMax(peak, qAbs(double(samples[i])) / 32768.0);
    } else {
        peak = -1.0; // unknown layout, cannot verify
    }

    QAudioSink sink(device, format);
    QBuffer buffer;
    buffer.setData(pcm);
    buffer.open(QIODevice::ReadOnly);
    // Immediate feedback (and the routing target) so a short clip is not missed.
    emit audioPlaybackStarted(QStringLiteral("正在播放 → %1").arg(device.description()));
    sink.start(&buffer);

    // Wait until the sink drained the buffer (or give up after 5 s).
    QEventLoop playLoop;
    QTimer::singleShot(5000, &playLoop, &QEventLoop::quit);
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &playLoop, [&]() {
        if (sink.state() == QAudio::IdleState || sink.state() == QAudio::StoppedState)
            playLoop.quit();
    });
    poll.start(40);
    playLoop.exec();
    poll.stop();

    m_lastPlaybackReport = QStringLiteral("device=%1 decoder=%2Hz/%3ch/%4 pcm=%5B peak=%6 sinkState=%7 sinkErr=%8")
                               .arg(device.description())
                               .arg(format.sampleRate())
                               .arg(format.channelCount())
                               .arg(int(format.sampleFormat()))
                               .arg(pcm.size())
                               .arg(peak, 0, 'f', 2)
                               .arg(int(sink.state()))
                               .arg(int(sink.error()));
    if (debug) {
        fprintf(stderr, "[audio] pcm %s\n", qUtf8Printable(m_lastPlaybackReport));
        fflush(stderr);
    }
    sink.stop();
    if (sink.error() != QAudio::NoError) {
        emit audioPlaybackFailed(QStringLiteral("音频设备错误 %1（%2）")
                                     .arg(int(sink.error()))
                                     .arg(device.description()));
    } else if (peak >= 0.0 && peak < 0.02) {
        emit audioPlaybackFailed(QStringLiteral("该词条音频接近静音（峰值 %1）")
                                     .arg(peak, 0, 'f', 3));
    }
    return true;
}

void DictLibrary::stopPcmPlayback()
{
    // No persistent sink is kept; each clip drains its own buffer.
}

namespace {

// Dictionaries embed their own speaker icons in many flavours: an anchor whose
// href is sound://…, an <img src="sound:…">, or an anchor whose onclick calls a
// JS helper with the audio path. Chromium runs the JS but there is no page
// bridge, so nothing plays. Rewriting them into plain anchors with an
// explicit "▶" label makes every speaker behave like the card-header button
// (real clicks then reach QML's navigation handler).
QString rewriteAudioElements(const QString &html,
                            const std::function<bool(const QString &)> &available)
{
    // Only rewrite speakers whose audio bytes are known to exist: the button must
    // never look clickable when the container has no sound (e.g. the image-only
    // Oxford package). Availability here is cache-only — the lookup path must not
    // block; unknown URLs stay as-is and are probed in the background.
    static const QRegularExpression audioScheme(
        QStringLiteral("^(?:gdau|audio|sound|snd)://"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression audioPath(
        QStringLiteral("[\"']([^\"']*(?:sound|gdau|audio|\\.spx|\\.mp3|\\.wav|\\.ogg)[^\"']*)[\"']"),
        QRegularExpression::CaseInsensitiveOption);

    QString out = html;

    // 1) <img src="sound:…"> / <img src="gdau:…"> → a labelled anchor (only when
    //    the audio data is present).
    static const QRegularExpression imgRe(
        QStringLiteral("<img\\b[^>]*\\bsrc\\s*=\\s*[\"']((?:sound|snd|gdau|audio):[^\"']+)[\"'][^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    {
        QString replaced;
        qsizetype lastImg = 0;
        auto iit = imgRe.globalMatch(out);
        while (iit.hasNext()) {
            const auto im = iit.next();
            if (!available(im.captured(1)))
                continue;
            replaced += out.mid(lastImg, im.capturedStart() - lastImg);
            replaced += QStringLiteral("<a href=\"%1\" title=\"发音\">&#9654;</a>")
                            .arg(im.captured(1).toHtmlEscaped());
            lastImg = im.capturedEnd();
        }
        if (lastImg > 0) {
            replaced += out.mid(lastImg);
            out = replaced;
        }
    }

    // 2) Anchors that already carry an audio href: replace their contents with ▶.
    static const QRegularExpression anchorRe(
        QStringLiteral("<a\\b([^>]*?)>([\\s\\S]*?)</a>"),
        QRegularExpression::CaseInsensitiveOption);
    QString result;
    qsizetype last = 0;
    auto it = anchorRe.globalMatch(out);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString attrs = m.captured(1);
        QString href;
        static const QRegularExpression hrefRe(
            QStringLiteral("\\bhref\\s*=\\s*[\"']([^\"']+)[\"']"),
            QRegularExpression::CaseInsensitiveOption);
        const auto hm = hrefRe.match(attrs);
        if (hm.hasMatch())
            href = hm.captured(1);
        QString audioUrl = href;
        if (!audioScheme.match(audioUrl).hasMatch()) {
            // 3) No audio href: look for an audio path inside onclick="…".
            static const QRegularExpression onclickRe(
                QStringLiteral("\\bonclick\\s*=\\s*\"([^\"]*)\""),
                QRegularExpression::CaseInsensitiveOption);
            const auto om = onclickRe.match(attrs);
            if (om.hasMatch()) {
                const auto pm = audioPath.match(om.captured(1));
                if (pm.hasMatch())
                    audioUrl = pm.captured(1);
            }
        }
        if (!audioScheme.match(audioUrl).hasMatch() || !available(audioUrl)) {
            continue;
        }
        result += out.mid(last, m.capturedStart() - last);
        result += QStringLiteral("<a class=\"spk\" href=\"%1\" title=\"发音\" "
                                 "style=\"padding:2px 7px;border-radius:10px;"
                                 "border:1px solid var(--sep);text-decoration:none;"
                                 "font-size:12px;color:var(--accent)\">&#9654;</a>")
                      .arg(audioUrl.toHtmlEscaped());
        last = m.capturedEnd();
    }
    if (last == 0)
        return out;
    result += out.mid(last);
    return result;
}

} // namespace

bool DictLibrary::audioAvailabilityKnown(const QString &url) const
{
    return m_audioCache.contains(url);
}

// Blocking byte probe; only ever called from a worker thread.
bool DictLibrary::probeAudioData(const QString &url) const
{
    const QString raw = url.trimmed();
    if (raw.isEmpty())
        return false;
    if (raw.startsWith(QLatin1String("gdau://")) || raw.startsWith(QLatin1String("audio://"))) {
#ifdef GDPP_WITH_GDCCORE
        const int sep = raw.indexOf(QLatin1String("://"));
        const QString rest = raw.mid(sep + 3);
        const int slash = rest.indexOf(QLatin1Char('/'));
        const QString dictId = slash > 0 ? rest.left(slash) : rest;
        QString path = slash > 0 ? rest.mid(slash + 1) : QString();
        path = QUrl::fromPercentEncoding(path.toUtf8());
        QString mime;
        return !gdcoreResource(dictId, path, &mime).isEmpty();
#else
        return false;
#endif
    }
    QString path = raw;
    const int sep = raw.indexOf(QLatin1String("://"));
    if (sep > 0)
        path = raw.mid(sep + 3);
    path = QUrl::fromPercentEncoding(path.toUtf8());
    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source)
            continue;
        if (!d.source->resource(path).isEmpty())
            return true;
        if (!d.source->resource(QLatin1Char('/') + path).isEmpty())
            return true;
    }
    return false;
}

bool DictLibrary::audioAvailable(const QString &url) const
{
    if (url.isEmpty())
        return false;
    const auto cached = m_audioCache.constFind(url);
    if (cached != m_audioCache.constEnd())
        return cached.value();
    if (m_audioProbing.contains(url))
        return false;
    m_audioProbing.insert(url);
    DictLibrary *self = const_cast<DictLibrary *>(this);
    const QString probeUrl = url;
    // Never block the UI: the probe runs on a worker and the answer is cached.
    (void)QtConcurrent::run([self, probeUrl]() {
        const bool ok = self->probeAudioData(probeUrl);
        QMetaObject::invokeMethod(self, [self, probeUrl, ok]() {
            self->m_audioProbing.remove(probeUrl);
            self->m_audioCache.insert(probeUrl, ok);
            if (audioDebugEnabled())
                fprintf(stderr, "[audio] probe %s -> %d\n", qUtf8Printable(probeUrl), int(ok));
            emit self->audioProbeFinished();
        }, Qt::QueuedConnection);
    });
    return false;
}
