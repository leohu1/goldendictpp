#include "dictlibrary.h"
#include "bridge/settingspath.h"

#include <QDesktopServices>
#include <QDir>
#include <QHash>
#include <QDirIterator>
#include <QtConcurrent>
#include <QFutureWatcher>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include "articlehtml.h"
#include "dict/formatregistry.h"

namespace {

const char *const kColorCycle[] = {"accent", "green", "orange", "purple", "red"};

// MDict 词典把图片/样式放进 .mdd；这里把文章里引用到的资源内联成 data URI，
// WebEngine 无需自定义 scheme 即可显示（体积小、实现简单）。
QString inlineArticleResources(const QString &html, const DictSource *source)
{
    if (!source)
        return html;
    static const QRegularExpression re(
        QStringLiteral("(src|href)\\s*=\\s*([\"'])([^\"']+)\\2"));
    static const QHash<QString, QString> mime = {
        {QStringLiteral("png"), QStringLiteral("image/png")},
        {QStringLiteral("jpg"), QStringLiteral("image/jpeg")},
        {QStringLiteral("jpeg"), QStringLiteral("image/jpeg")},
        {QStringLiteral("gif"), QStringLiteral("image/gif")},
        {QStringLiteral("webp"), QStringLiteral("image/webp")},
        {QStringLiteral("bmp"), QStringLiteral("image/bmp")},
        {QStringLiteral("svg"), QStringLiteral("image/svg+xml")},
        {QStringLiteral("css"), QStringLiteral("text/css")},
    };

    QString out;
    qsizetype last = 0;
    auto it = re.globalMatch(html);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString url = m.captured(3);
        if (url.isEmpty() || url.contains(QLatin1String("://")) || url.startsWith(QLatin1String("data:"))
            || url.startsWith(QLatin1String("entry:")) || url.startsWith(QLatin1String("sound:"))
            || url.startsWith(QLatin1String("#")) || url.startsWith(QLatin1String("mailto:"))) {
            continue;
        }
        const QString suffix = QFileInfo(url).suffix().toLower();
        if (!mime.contains(suffix))
            continue;
        const QByteArray data = source->resource(url);
        if (data.isEmpty())
            continue;
        const QString uri = QStringLiteral("data:%1;base64,%2")
                                .arg(mime.value(suffix), QString::fromLatin1(data.toBase64()));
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
    rescan();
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
    rescan();
}

void DictLibrary::removeFolder(const QString &path)
{
    const QString clean = localFolder(path);
    if (!m_folders.contains(clean))
        return;
    m_folders.removeAll(clean);
    persist();
    rescan();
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
    QVector<ArticleSection> sections;
    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source)
            continue;
        const auto hits = d.source->lookup(word, maxPerDict);
        if (hits.isEmpty())
            continue;

        QString html;
        for (const auto &hit : hits) {
            html += QStringLiteral(
                        "<div class=\"hw-row\"><span class=\"hw\" style=\"font-size:24px\">%1</span></div>")
                        .arg(hit.first.toHtmlEscaped());
            html += inlineArticleResources(hit.second, d.source.get());
            html += QStringLiteral("<hr style=\"border:0;border-top:1px solid var(--sep);margin:12px 0\">");
        }
        if (html.endsWith(QStringLiteral("<hr style=\"border:0;border-top:1px solid var(--sep);margin:12px 0\">")))
            html.chop(66);

        ArticleSection s;
        s.dictName = d.name;
        s.tag = QStringLiteral("%1 词").arg(d.source->wordCount());
        s.colorKey = d.colorKey;
        s.html = html;
        sections.append(s);
    }
    return sections;
}

QStringList DictLibrary::suggestions(const QString &prefix, int max) const
{
    QStringList out;
    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source)
            continue;
        for (const QString &w : d.source->suggestions(prefix, max)) {
            // Some engines return "nearest" entries rather than true prefixes;
            // only keep headwords that really start with what was typed.
            if (!w.startsWith(prefix, Qt::CaseInsensitive))
                continue;
            if (!out.contains(w, Qt::CaseInsensitive))
                out.append(w);
            if (out.size() >= max)
                return out;
        }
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

    QVector<std::shared_ptr<DictSource>> todo;
    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source || !d.source->supportsFullText())
            continue;
        if (d.source->hasFullTextIndex())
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
    QtConcurrent::run([this, todo, total] {
        for (int i = 0; i < total; ++i) {
            const auto &source = todo.at(i);
            const int row = indexOfSource(source);
            const QString name = (row >= 0) ? m_dicts.at(row).name : QString();
            QMetaObject::invokeMethod(
                this,
                [this, i, total, name] {
                    m_ftsProgressText =
                        QStringLiteral("建立全文索引 %1/%2：%3").arg(i + 1).arg(total).arg(name);
                    emit ftsStatusChanged();
                },
                Qt::QueuedConnection);

            QString error;
            source->buildFullTextIndex(&error);
            if (!error.isEmpty())
                qWarning("FTS indexing failed (%s): %s", qUtf8Printable(name),
                         qUtf8Printable(error));
        }
        QMetaObject::invokeMethod(
            this,
            [this] {
                m_ftsIndexing = false;
                m_ftsProgressText = QStringLiteral("全文索引完成");
                emit ftsStatusChanged();
            },
            Qt::QueuedConnection);
    });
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

QVariantList DictLibrary::fullTextSearch(const QString &query, int maxPerDict)
{
    QVariantList grouped;
    const QString q = query.trimmed();
    if (q.isEmpty())
        return grouped;
    for (const auto &d : m_dicts) {
        if (!d.enabled || !d.valid || !d.source || !d.source->hasFullTextIndex())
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