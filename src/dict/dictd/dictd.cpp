#include "dictd.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringConverter>
#include <QtZlib/zlib.h>

#include <algorithm>
#include <cstring>

#include "dict/textutil.h"

namespace {

QByteArray inflateWholeGzip(const QByteArray &comp)
{
    QByteArray out;
    z_stream strm;
    memset(&strm, 0, sizeof(strm));
    strm.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(comp.constData()));
    strm.avail_in = uInt(comp.size());
    QByteArray buf;
    buf.resize(qMax<qsizetype>(1 << 20, comp.size() * 4));
    strm.next_out = reinterpret_cast<Bytef *>(buf.data());
    strm.avail_out = uInt(buf.size());
    if (z_inflateInit2_(&strm, 47, ZLIB_VERSION, int(sizeof(z_stream))) != Z_OK)
        return {};
    int rc = Z_OK;
    while (rc == Z_OK) {
        rc = z_inflate(&strm, Z_FINISH);
        if (rc == Z_OK && strm.avail_out == 0) {
            const qsizetype used = buf.size();
            buf.resize(used * 2);
            strm.next_out = reinterpret_cast<Bytef *>(buf.data()) + used;
            strm.avail_out = uInt(buf.size() - used);
        }
    }
    out = buf.left(int(buf.size() - qsizetype(strm.avail_out)));
    z_inflateEnd(&strm);
    return out;
}

QString dictdBodyToHtml(const QString &text)
{
    QStringList out;
    for (const QString &rawLine : text.split(QLatin1Char('\n'))) {
        QString line = rawLine;
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty()) {
            out << QStringLiteral("<br>");
            continue;
        }
        if (trimmed.startsWith(QLatin1String("===")) || trimmed.startsWith(QLatin1String("---"))) {
            out << QStringLiteral("<div class=\"gd-plain\" style=\"opacity:.7\">%1</div>")
                       .arg(DictText::escape(trimmed));
            continue;
        }
        if (line.startsWith(QLatin1Char(' ')) || line.startsWith(QLatin1Char('\t')))
            out << DictText::escape(line.trimmed()) + QStringLiteral("<br>");
        else
            out << QStringLiteral("<b>%1</b><br>").arg(DictText::escape(line));
    }
    QString html = out.join(QString());
    html.remove(QRegularExpression(QStringLiteral("(?:<br>)+$")));
    return QStringLiteral("<div class=\"gd-plain\">%1</div>").arg(html);
}

} // namespace

bool DictdDict::open(const QString &indexPath, QString *error)
{
    QFile indexFile(indexPath);
    if (!indexFile.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法打开 dictd 索引");
        return false;
    }
    const QString base = QFileInfo(indexPath).absolutePath() + QLatin1Char('/')
        + QFileInfo(indexPath).completeBaseName();

    // data file: .dict / .dict.gz / .dict.dz
    QByteArray data;
    for (const QString &candidate : {base + QStringLiteral(".dict"),
                                     base + QStringLiteral(".dict.gz"),
                                     base + QStringLiteral(".dict.dz")}) {
        QFile f(candidate);
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QByteArray raw = f.readAll();
        if (raw.size() > 2 && uchar(raw.at(0)) == 0x1F && uchar(raw.at(1)) == 0x8B)
            data = inflateWholeGzip(raw);
        else
            data = raw;
        if (!data.isEmpty()) {
            m_dataPath = candidate;
            break;
        }
    }
    if (data.isEmpty()) {
        if (error)
            *error = QStringLiteral("找不到配套的 .dict 数据文件");
        return false;
    }
    m_dict = data;

    const QByteArray indexBytes = indexFile.readAll();
    const QString indexText = QStringDecoder(QStringConverter::Utf8)(indexBytes);
    const QStringList lines = indexText.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (line.trimmed().isEmpty())
            continue;
        const QStringList cols = line.split(QLatin1Char('\t'));
        if (cols.size() < 3)
            continue;
        bool okOffset = false, okSize = false;
        const qint64 offset = cols.at(1).trimmed().toLongLong(&okOffset);
        const qint64 size = cols.at(2).trimmed().toLongLong(&okSize);
        if (!okOffset || !okSize || size <= 0)
            continue;
        Entry e;
        e.key = cols.first().trimmed();
        e.offset = offset;
        e.size = size;
        if (!e.key.isEmpty())
            m_entries.append(e);
    }

    if (m_entries.isEmpty()) {
        if (error)
            *error = QStringLiteral("dictd 索引为空或格式不符");
        return false;
    }

    std::sort(m_entries.begin(), m_entries.end(), [](const Entry &a, const Entry &b) {
        return DictText::fold(a.key) < DictText::fold(b.key);
    });
    m_keys.reserve(m_entries.size());
    for (const auto &e : m_entries)
        m_keys.append(e.key);

    m_name = QFileInfo(indexPath).completeBaseName();
    m_description = QStringLiteral("dictd · %1").arg(QFileInfo(m_dataPath).fileName());
    return true;
}

QByteArray DictdDict::readData(qint64 offset, qint64 size) const
{
    if (offset < 0 || size <= 0 || offset + size > m_dict.size())
        return {};
    return m_dict.mid(int(offset), int(size));
}

QVector<QPair<QString, QString>> DictdDict::lookup(const QString &word, int maxHits) const
{
    QVector<QPair<QString, QString>> out;
    if (word.isEmpty() || m_entries.isEmpty())
        return out;
    const QString folded = DictText::fold(word);
    int i = DictText::lowerBound(m_keys, folded);
    for (; i < m_entries.size() && out.size() < maxHits; ++i) {
        const Entry &e = m_entries.at(i);
        if (DictText::fold(e.key) != folded)
            break;
        const QByteArray raw = readData(e.offset, e.size);
        if (raw.isEmpty())
            continue;
        const QString text = QStringDecoder(QStringConverter::Utf8)(raw);
        out.append({e.key, dictdBodyToHtml(text)});
    }
    return out;
}

QStringList DictdDict::suggestions(const QString &prefix, int max) const
{
    QStringList out;
    if (prefix.isEmpty())
        return out;
    const QString f = DictText::fold(prefix);
    for (int i = DictText::lowerBound(m_keys, f); i < m_entries.size() && out.size() < max; ++i) {
        if (!DictText::fold(m_entries.at(i).key).startsWith(f))
            break;
        if (!out.contains(m_entries.at(i).key))
            out.append(m_entries.at(i).key);
    }
    return out;
}
