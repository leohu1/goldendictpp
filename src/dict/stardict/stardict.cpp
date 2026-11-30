#include "stardict.h"

#include <QDir>
#include <QRegularExpression>
#include <QtZlib/zlib.h>

#include <algorithm>
#include <cstring>

// =====================================================================
// small helpers
// =====================================================================

namespace {

quint32 readBE32(const uchar *p)
{
    return (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | quint32(p[3]);
}

quint16 readLE16(const uchar *p)
{
    return quint16(p[0]) | (quint16(p[1]) << 8);
}

QString foldWord(const QString &word)
{
    QString w = word;
    w.replace(QLatin1Char(0x00DF), QStringLiteral("ss")); // ß -> ss
    w.replace(QLatin1Char(0x00E6), QStringLiteral("ae")); // æ -> ae
    w.replace(QLatin1Char(0x0153), QStringLiteral("oe")); // œ -> oe
    const QString d = w.normalized(QString::NormalizationForm_KD);
    QString stripped;
    stripped.reserve(d.size());
    for (const QChar c : d) {
        if (c.category() != QChar::Mark_NonSpacing)
            stripped.append(c);
    }
    return stripped.toLower();
}

QString xdxfToHtml(const QString &xdxf)
{
    const auto sub = [](const QString &input, const QString &pattern, const QString &replacement) {
        QString out = input;
        out.replace(QRegularExpression(pattern, QRegularExpression::DotMatchesEverythingOption),
                    replacement);
        return out;
    };
    QString x = sub(xdxf, QStringLiteral("<k>(.*?)</k>"), QStringLiteral("<b>\\1</b>"));
    x = sub(x, QStringLiteral("<tr>(.*?)</tr>"), QStringLiteral("<i>\\1</i>"));
    x = sub(x, QStringLiteral("<ex>(.*?)</ex>"), QStringLiteral("<blockquote class=\"gd-ex\">\\1</blockquote>"));
    x = sub(x, QStringLiteral("<def[^>]*>(.*?)</def>"), QStringLiteral("<p>\\1</p>"));
    x.remove(QRegularExpression(QStringLiteral(
        "</?(?:ar|c|co|dtrn|gr|head|kref|abr|rref|sr|u|nu|mrtd|mrt|ede?s?)\\b[^>]*>")));
    return x;
}

} // namespace

// =====================================================================
// DictZipFile
// =====================================================================

bool DictZipFile::openDictzip(const QString &path, QString *error)
{
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("cannot open %1").arg(path);
        return false;
    }
    if (!parseHeader(error)) {
        m_file.close();
        return false;
    }
    m_raw = false;
    m_open = true;
    return true;
}

bool DictZipFile::openPlain(const QString &path, QString *error)
{
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("cannot open %1").arg(path);
        return false;
    }
    m_whole = m_file.readAll();
    m_size = m_whole.size();
    m_raw = true;
    m_open = true;
    return true;
}

bool DictZipFile::openWholeGzip(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("cannot open %1").arg(path);
        return false;
    }
    const QByteArray comp = f.readAll();
    QByteArray out;
    qsizetype in = 0;

    while (in + 18 <= comp.size() && uchar(comp[in]) == 0x1F && uchar(comp[in + 1]) == 0x8B) {
        z_stream strm;
        memset(&strm, 0, sizeof(strm));
        strm.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(comp.constData())) + in;
        strm.avail_in = uInt(comp.size() - in);

        QByteArray buf;
        buf.resize(qMax<qsizetype>(1 << 20, comp.size() * 4));
        strm.next_out = reinterpret_cast<Bytef *>(buf.data());
        strm.avail_out = uInt(buf.size());

        if (z_inflateInit2_(&strm, 47, ZLIB_VERSION, int(sizeof(z_stream))) != Z_OK) {
            if (error)
                *error = QStringLiteral("zlib init failed");
            return false;
        }
        int ret = Z_OK;
        bool grew = false;
        while (ret == Z_OK) {
            ret = z_inflate(&strm, Z_FINISH);
            if (ret == Z_OK && strm.avail_out == 0) {
                const qsizetype used = buf.size();
                buf.resize(used * 2);
                strm.next_out = reinterpret_cast<Bytef *>(buf.data()) + used;
                strm.avail_out = uInt(buf.size() - used);
                grew = true;
            }
        }
        const qsizetype produced = buf.size() - qsizetype(strm.avail_out);
        const qsizetype consumed = qsizetype(strm.total_in);
        z_inflateEnd(&strm);

        if (produced <= 0 || consumed <= 0)
            break;
        out.append(buf.constData(), int(produced));
        in += consumed;
        Q_UNUSED(grew);
        if (out.size() > (1 << 31))
            break; // 2 GiB guard
    }

    if (out.isEmpty()) {
        if (error)
            *error = QStringLiteral("gzip inflate failed for %1").arg(path);
        return false;
    }
    m_whole = out;
    m_size = out.size();
    m_raw = true;
    m_open = true;
    return true;
}

bool DictZipFile::parseHeader(QString *error)
{
    const QByteArray head = m_file.peek(4096);
    if (head.size() < 12 || uchar(head[0]) != 0x1F || uchar(head[1]) != 0x8B) {
        if (error)
            *error = QStringLiteral("not a gzip file");
        return false;
    }

    const uchar flg = uchar(head[3]);
    qsizetype pos = 10;
    if (!(flg & 0x04)) {
        if (error)
            *error = QStringLiteral("no FEXTRA field (not dictzip)");
        return false;
    }
    const quint16 xlen = readLE16(reinterpret_cast<const uchar *>(head.constData()) + pos);
    const uchar *sub = reinterpret_cast<const uchar *>(head.constData()) + pos + 2;
    const uchar *subEnd = sub + xlen;
    bool found = false;
    while (sub + 4 <= subEnd) {
        const quint16 len = readLE16(sub + 2);
        if (sub[0] == 'R' && sub[1] == 'A') {
            if (sub + 8 <= subEnd) {
                m_chunkSize = readLE16(sub + 4);
                const quint16 count = readLE16(sub + 6);
                const uchar *sizes = sub + 8;
                if (count > 0 && sizes + qsizetype(count) * 4 <= subEnd) {
                    m_chunkComp.resize(count);
                    m_chunkStart.clear();
                    m_chunkStart.reserve(count);
                    quint32 acc = 0;
                    for (int i = 0; i < count; ++i) {
                        m_chunkStart.append(acc);
                        m_chunkComp[i] = readBE32(sizes + i * 4);
                        acc += m_chunkComp[i];
                    }
                    found = true;
                }
            }
            break;
        }
        sub += 4 + len;
    }
    if (!found) {
        if (error)
            *error = QStringLiteral("missing dictzip RA field");
        return false;
    }
    pos += 2 + xlen;

    if (flg & 0x08) {
        const int nul = head.indexOf('\0', pos);
        if (nul < 0) {
            if (error)
                *error = QStringLiteral("truncated gzip header");
            return false;
        }
        pos = nul + 1;
    }
    if (flg & 0x10) {
        const int nul = head.indexOf('\0', pos);
        if (nul < 0) {
            if (error)
                *error = QStringLiteral("truncated gzip header");
            return false;
        }
        pos = nul + 1;
    }
    m_dataStart = pos;

    if (!m_chunkComp.isEmpty()) {
        const int last = m_chunkComp.size() - 1;
        if (loadChunk(last))
            m_size = qint64(m_chunkSize) * last + m_cachedChunk.size();
    }
    return true;
}

bool DictZipFile::inflateRaw(const char *data, qsizetype size, QByteArray *out,
                             qsizetype maxSize) const
{
    if (maxSize <= 0 || size <= 0)
        return false;
    out->resize(int(maxSize));

    z_stream strm;
    memset(&strm, 0, sizeof(strm));
    strm.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data));
    strm.avail_in = uInt(size);
    strm.next_out = reinterpret_cast<Bytef *>(out->data());
    strm.avail_out = uInt(maxSize);

    if (z_inflateInit2_(&strm, -15, ZLIB_VERSION, int(sizeof(z_stream))) != Z_OK)
        return false;
    int ret = Z_OK;
    while (ret == Z_OK && strm.avail_out > 0)
        ret = z_inflate(&strm, Z_FINISH);
    out->resize(int(maxSize - strm.avail_out));
    z_inflateEnd(&strm);
    return ret == Z_STREAM_END || ret == Z_OK || ret == Z_BUF_ERROR;
}

bool DictZipFile::loadChunk(int index) const
{
    if (index < 0 || index >= m_chunkStart.size())
        return false;
    if (index == m_cachedIndex)
        return true;

    const qint64 filePos = m_dataStart + m_chunkStart.at(index);
    const qint64 compSize = m_chunkComp.at(index);
    if (!m_file.seek(filePos))
        return false;
    const QByteArray comp = m_file.read(compSize);
    const qsizetype maxOut = m_chunkSize + 64;
    QByteArray out;
    if (!inflateRaw(comp.constData(), comp.size(), &out, maxOut))
        return false;

    m_cachedIndex = index;
    m_cachedChunk = out;
    return true;
}

QByteArray DictZipFile::read(qint64 pos, qint64 len) const
{
    if (!m_open || pos < 0 || len <= 0)
        return {};
    len = qMin(len, m_size - pos);
    if (len <= 0)
        return {};

    if (m_raw)
        return m_whole.mid(int(pos), int(len));

    const int firstChunk = int(pos / m_chunkSize);
    const int lastChunk = int((pos + len - 1) / m_chunkSize);
    QByteArray result;
    result.resize(int(len));
    qsizetype written = 0;
    for (int c = firstChunk; c <= lastChunk; ++c) {
        if (!loadChunk(c))
            break;
        const qsizetype chunkOff = qsizetype(c) * m_chunkSize;
        const qsizetype from = qMax(pos, chunkOff) - chunkOff;
        const qsizetype to = qMin(pos + len, chunkOff + m_cachedChunk.size()) - chunkOff;
        if (to <= from)
            continue;
        memcpy(result.data() + written, m_cachedChunk.constData() + from, size_t(to - from));
        written += to - from;
    }
    result.resize(int(written));
    return result;
}

// =====================================================================
// StardictDict
// =====================================================================

bool StardictDict::open(const QString &ifoPath, QString *error)
{
    m_valid = false;
    m_index.clear();
    m_foldFirst.clear();

    QFile ifo(ifoPath);
    if (!ifo.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error)
            *error = QStringLiteral("cannot open %1").arg(ifoPath);
        return false;
    }
    const QString magic = QString::fromUtf8(ifo.readLine()).trimmed();
    if (!magic.startsWith(QLatin1String("StarDict's dict ifo file"))) {
        if (error)
            *error = QStringLiteral("bad ifo magic: %1").arg(ifoPath);
        return false;
    }
    QHash<QString, QString> options;
    while (!ifo.atEnd()) {
        const QString line = QString::fromUtf8(ifo.readLine()).trimmed();
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq > 0)
            options.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    m_bookName = options.value(QStringLiteral("bookname"));
    if (m_bookName.isEmpty()) {
        if (error)
            *error = QStringLiteral("ifo lacks bookname");
        return false;
    }
    m_version = options.value(QStringLiteral("version"), QStringLiteral("2.4.2"));
    m_sametype = options.value(QStringLiteral("sametypesequence"));
    m_description = options.value(QStringLiteral("description"));

    const QFileInfo info(ifoPath);
    const QString base = info.absolutePath() + QLatin1Char('/') + info.completeBaseName();

    // ---- index ----
    QByteArray idxData;
    {
        const QString idxPath = base + QStringLiteral(".idx");
        const QString dzPath = base + QStringLiteral(".idx.dz");
        if (QFileInfo::exists(idxPath)) {
            QFile f(idxPath);
            if (f.open(QIODevice::ReadOnly))
                idxData = f.readAll();
        } else if (QFileInfo::exists(dzPath)) {
            DictZipFile dz;
            if (dz.openDictzip(dzPath, error))
                idxData = dz.read(0, dz.size());
        }
    }
    if (idxData.isEmpty()) {
        if (error)
            *error = QStringLiteral("no .idx/.idx.dz beside %1").arg(ifoPath);
        return false;
    }

    // ---- data file ----
    bool opened = false;
    QString dzError;
    const QStringList candidates = {
        base + QStringLiteral(".dict.dz"), base + QStringLiteral(".dict"),
        base + QStringLiteral(".dict.gz"),
    };
    for (const QString &c : candidates) {
        if (!QFileInfo::exists(c))
            continue;
        if (c.endsWith(QLatin1String(".dz")))
            opened = m_data.openDictzip(c, &dzError);
        else if (c.endsWith(QLatin1String(".gz")))
            opened = m_data.openWholeGzip(c, &dzError);
        else
            opened = m_data.openPlain(c, &dzError);
        if (opened)
            break;
    }
    if (!opened) {
        if (error)
            *error = dzError.isEmpty() ? QStringLiteral("no usable .dict file") : dzError;
        return false;
    }

    // ---- index parse ----
    bool parseOk = true;
    qsizetype pos = 0;
    const uchar *p = reinterpret_cast<const uchar *>(idxData.constData());
    while (pos + 9 <= idxData.size()) {
        const int nul = int(idxData.indexOf('\0', pos));
        if (nul < 0 || nul - pos > 512) {
            parseOk = false;
            break;
        }
        Entry e;
        e.word = QString::fromUtf8(idxData.constData() + pos, nul - pos);
        e.offset = readBE32(p + nul + 1);
        e.size = readBE32(p + nul + 5);
        pos = nul + 9;
        if (!e.word.isEmpty())
            m_index.append(e);
    }
    if (m_index.isEmpty()) {
        if (error)
            *error = QStringLiteral("idx parse failed (no entries)");
        return false;
    }
    Q_UNUSED(parseOk);

    for (int i = 0; i < m_index.size(); ++i) {
        m_foldFirst.insert(foldWord(m_index.at(i).word), i); // QHash keeps first insert
    }

    m_ifoPath = ifoPath;
    m_valid = true;
    return true;
}

int StardictDict::lowerBound(const QString &folded) const
{
    int lo = 0, hi = m_index.size();
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        if (foldWord(m_index.at(mid).word) < folded)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

QByteArray StardictDict::rawEntry(const Entry &entry) const
{
    if (entry.size == 0 || entry.size > (64u << 20))
        return {};
    return m_data.read(entry.offset, entry.size);
}

QString StardictDict::renderEntry(const QByteArray &raw) const
{
    if (raw.isEmpty())
        return {};
    QByteArray data = raw;
    uchar type;
    if (m_sametype.isEmpty()) {
        type = uchar(data[0]);
        data.remove(0, 1);
    } else {
        type = uchar(m_sametype[0].toLatin1());
    }
    while (data.endsWith(char(0)))
        data.chop(1);

    switch (type) {
    case 'h': // HTML
        return QString::fromUtf8(data);
    case 'm':
    case 'l': {
        QString text = QString::fromUtf8(data).toHtmlEscaped();
        text.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
        return QStringLiteral("<div class=\"gd-plain\">%1</div>").arg(text);
    }
    case 'x':
        return xdxfToHtml(QString::fromUtf8(data));
    case 'r':
        return QStringLiteral("<div class=\"gd-plain\">[resource]</div>");
    case 'w':
        return QStringLiteral("<div class=\"gd-plain\">[audio]</div>");
    default: {
        QString text = QString::fromUtf8(data).toHtmlEscaped();
        text.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
        return QStringLiteral("<div class=\"gd-plain\">%1</div>").arg(text);
    }
    }
}

QVector<QPair<QString, QString>> StardictDict::lookup(const QString &word, int maxHits) const
{
    QVector<QPair<QString, QString>> result;
    if (!m_valid || word.isEmpty())
        return result;

    const QString folded = foldWord(word);
    int i = lowerBound(folded);
    int hits = 0;
    for (; i < m_index.size() && hits < maxHits; ++i) {
        const Entry &e = m_index.at(i);
        if (foldWord(e.word) != folded)
            break;
        const QString html = renderEntry(rawEntry(e));
        if (!html.isEmpty()) {
            result.append({e.word, html});
            ++hits;
        }
    }
    return result;
}

QStringList StardictDict::suggestions(const QString &prefix, int max) const
{
    QStringList result;
    if (!m_valid || prefix.isEmpty())
        return result;
    const QString f = foldWord(prefix);
    for (int i = lowerBound(f); i < m_index.size() && result.size() < max; ++i) {
        const QString fw = foldWord(m_index.at(i).word);
        if (!fw.startsWith(f))
            break;
        if (!result.contains(m_index.at(i).word))
            result.append(m_index.at(i).word);
    }
    return result;
}
