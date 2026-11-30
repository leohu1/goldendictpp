#include "mdict.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QStringConverter>
#include <QtEndian>
#include <QtZlib/zlib.h>

#include <cstring>

// =====================================================================
// MDict helpers: adler32, RIPEMD-128, fast_decrypt
// =====================================================================

namespace {

quint32 mdxAdler32(const char *data, qsizetype size)
{
    quint32 a = 1, b = 0;
    for (qsizetype i = 0; i < size; ++i) {
        a = (a + quint8(data[i])) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

quint32 readBE32(const uchar *p)
{
    return (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | quint32(p[3]);
}

quint64 readBE64(const uchar *p)
{
    quint64 v = 0;
    for (int i = 0; i < 8; ++i)
        v = (v << 8) | quint64(p[i]);
    return v;
}

inline quint32 rol(quint32 x, int s)
{
    return (x << s) | (x >> (32 - s));
}

// RIPEMD-128 (used by MDict for key-info scrambling and block decryption).
QByteArray ripemd128(const QByteArray &input)
{
    static const quint8 r1[64] = {
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
        7, 4, 13, 1, 10, 6, 15, 3, 12, 0, 9, 5, 2, 14, 11, 8,
        3, 10, 14, 4, 9, 15, 8, 1, 2, 7, 0, 6, 13, 11, 5, 12,
        1, 9, 11, 10, 0, 8, 12, 4, 13, 3, 7, 15, 14, 5, 6, 2};
    static const quint8 r2[64] = {
        5, 14, 7, 0, 9, 2, 11, 4, 13, 6, 15, 8, 1, 10, 3, 12,
        6, 11, 3, 7, 0, 13, 5, 10, 14, 15, 8, 12, 4, 9, 1, 2,
        15, 5, 1, 3, 7, 14, 6, 9, 11, 8, 12, 2, 10, 0, 4, 13,
        8, 6, 4, 1, 3, 11, 15, 0, 5, 12, 2, 13, 9, 7, 10, 14};
    static const quint8 s1[64] = {
        11, 14, 15, 12, 5, 8, 7, 9, 11, 13, 14, 15, 6, 7, 9, 8,
        7, 6, 8, 13, 11, 9, 7, 15, 7, 12, 15, 9, 11, 7, 13, 12,
        11, 13, 6, 7, 14, 9, 13, 15, 14, 8, 13, 6, 5, 12, 7, 5,
        11, 12, 14, 15, 14, 15, 9, 8, 9, 14, 5, 6, 8, 6, 5, 12};
    static const quint8 s2[64] = {
        8, 9, 9, 11, 13, 15, 15, 5, 7, 7, 8, 11, 14, 14, 12, 6,
        9, 13, 15, 7, 12, 8, 9, 11, 7, 7, 12, 7, 6, 15, 13, 11,
        9, 7, 15, 11, 8, 6, 6, 14, 12, 13, 5, 14, 13, 13, 7, 5,
        15, 5, 8, 11, 14, 14, 6, 14, 6, 9, 12, 9, 12, 5, 15, 8};
    static const quint32 k1[4] = {0x00000000u, 0x5A827999u, 0x6ED9EBA1u, 0x8F1BBCDCu};
    static const quint32 k2[4] = {0x50A28BE6u, 0x5C4DD124u, 0x6D703EF3u, 0x00000000u};

    auto f = [](int j, quint32 x, quint32 y, quint32 z) -> quint32 {
        if (j < 16)
            return x ^ y ^ z;
        if (j < 32)
            return (x & y) | (~x & z);
        if (j < 48)
            return (x | ~y) ^ z;
        return (x & z) | (y & ~z);
    };

    QByteArray msg = input;
    const quint64 bitLen = quint64(input.size()) * 8;
    msg.append(char(0x80));
    while (msg.size() % 64 != 56)
        msg.append(char(0));
    for (int i = 0; i < 8; ++i)
        msg.append(char((bitLen >> (8 * i)) & 0xFF));

    quint32 h0 = 0x67452301u, h1 = 0xEFCDAB89u, h2 = 0x98BADCFEu, h3 = 0x10325476u;

    for (qsizetype off = 0; off < msg.size(); off += 64) {
        const uchar *p = reinterpret_cast<const uchar *>(msg.constData() + off);
        quint32 x[16];
        for (int i = 0; i < 16; ++i)
            x[i] = quint32(p[i * 4]) | (quint32(p[i * 4 + 1]) << 8)
                | (quint32(p[i * 4 + 2]) << 16) | (quint32(p[i * 4 + 3]) << 24);

        quint32 al = h0, bl = h1, cl = h2, dl = h3;
        quint32 ar = h0, br = h1, cr = h2, dr = h3;
        for (int j = 0; j < 64; ++j) {
            quint32 t = al + f(j, bl, cl, dl) + x[r1[j]] + k1[j / 16];
            t = rol(t, s1[j]);
            al = dl;
            dl = cl;
            cl = bl;
            bl = t;

            t = ar + f(63 - j, br, cr, dr) + x[r2[j]] + k2[j / 16];
            t = rol(t, s2[j]);
            ar = dr;
            dr = cr;
            cr = br;
            br = t;
        }
        const quint32 t = h1 + cl + dr;
        h1 = h2 + dl + ar;
        h2 = h3 + al + br;
        h3 = h0 + bl + cr;
        h0 = t;
    }

    QByteArray out;
    out.reserve(16);
    const quint32 h[4] = {h0, h1, h2, h3};
    for (int i = 0; i < 4; ++i) {
        for (int b = 0; b < 4; ++b)
            out.append(char((h[i] >> (8 * b)) & 0xFF));
    }
    return out;
}

QByteArray fastDecrypt(QByteArray data, const QByteArray &key)
{
    quint8 previous = 0x36;
    for (int i = 0; i < data.size(); ++i) {
        const quint8 b = quint8(data.at(i));
        quint8 t = quint8((b >> 4) | (b << 4));
        t = quint8(t ^ previous ^ quint8(i & 0xFF) ^ quint8(key.at(i % key.size())));
        previous = b;
        data[i] = char(t);
    }
    return data;
}

QByteArray mdxDecrypt(const QByteArray &blob)
{
    if (blob.size() < 8)
        return blob;
    QByteArray seed = blob.mid(4, 4);
    seed.append(char(0x95));
    seed.append(char(0x36));
    seed.append(char(0x00));
    seed.append(char(0x00));
    const QByteArray key = ripemd128(seed);
    return blob.left(8) + fastDecrypt(blob.mid(8), key);
}

} // namespace

// =====================================================================
// MdictDict
// =====================================================================

QString mdictRipemdSelfTest()
{
    const auto hex = [](const QByteArray &b) { return QString::fromLatin1(b.toHex()); };
    return QStringLiteral("rmd128(\"\")=%1 rmd128(\"a\")=%2 rmd128(\"abc\")=%3")
        .arg(hex(ripemd128(QByteArray())), hex(ripemd128("a")), hex(ripemd128("abc")));
}

QString MdictDict::foldWord(const QString &word) const
{
    QString w = word;
    w.replace(QLatin1Char(0x00DF), QStringLiteral("ss"));
    w.replace(QLatin1Char(0x00E6), QStringLiteral("ae"));
    w.replace(QLatin1Char(0x0153), QStringLiteral("oe"));
    const QString d = w.normalized(QString::NormalizationForm_KD);
    QString stripped;
    stripped.reserve(d.size());
    for (const QChar c : d) {
        if (c.category() != QChar::Mark_NonSpacing)
            stripped.append(c);
    }
    return stripped.toLower();
}

QString MdictDict::decodeText(const QByteArray &raw) const
{
    QString enc = m_encoding;
    if (enc.compare(QLatin1String("UTF-16"), Qt::CaseInsensitive) == 0)
        enc = QStringLiteral("UTF-16LE");
    else if (enc.compare(QLatin1String("GBK"), Qt::CaseInsensitive) == 0
             || enc.compare(QLatin1String("GB2312"), Qt::CaseInsensitive) == 0)
        enc = QStringLiteral("GB18030");
    else if (enc.isEmpty())
        enc = QStringLiteral("UTF-8");

    QByteArray trimmed = raw;
    while (!trimmed.isEmpty() && trimmed.endsWith('\0'))
        trimmed.chop(1);

    auto decoder = QStringDecoder(enc.toUtf8().constData(), QStringConverter::Flag::Stateless);
    if (!decoder.isValid()) {
        auto fallback = QStringDecoder(QStringConverter::Utf8);
        const QString decoded = fallback(trimmed); // EncodedData -> QString
        return decoded.trimmed();
    }
    const QString decoded = decoder(trimmed);
    return decoded.trimmed();
}

bool MdictDict::open(const QString &path, QString *error)
{
    m_path = path;
    m_valid = false;
    m_keys.clear();
    m_recordInfo.clear();
    m_cachedBlockIndex = -1;
    m_cachedBlock.clear();

    if (!readHeader(error))
        return false;
    if (!readKeys(error))
        return false;
    m_valid = true;
    return true;
}

bool MdictDict::readHeader(QString *error)
{
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法打开文件");
        return false;
    }

    quint32 headerSize = 0;
    if (f.read(reinterpret_cast<char *>(&headerSize), 4) != 4) {
        if (error)
            *error = QStringLiteral("头部截断");
        return false;
    }
    headerSize = qFromBigEndian(headerSize);
    if (headerSize == 0 || headerSize > 4 * 1024 * 1024) {
        if (error)
            *error = QStringLiteral("头部长度异常 (%1)").arg(headerSize);
        return false;
    }
    const QByteArray headerBytes = f.read(headerSize);
    char adlerBuf[4];
    if (f.read(adlerBuf, 4) != 4) {
        if (error)
            *error = QStringLiteral("头部校验缺失");
        return false;
    }
    const quint32 stored = quint32(uchar(adlerBuf[0])) | (quint32(uchar(adlerBuf[1])) << 8)
        | (quint32(uchar(adlerBuf[2])) << 16) | (quint32(uchar(adlerBuf[3])) << 24);
    if (mdxAdler32(headerBytes.constData(), headerBytes.size()) != stored) {
        if (error)
            *error = QStringLiteral("头部校验失败（不是 MDX 或已损坏）");
        return false;
    }
    m_keyBlockOffset = qint64(8 + headerSize);

    // header is UTF-16LE text, optionally terminated by "\0\0"
    QByteArray textBytes = headerBytes;
    if (textBytes.endsWith("\0\0"))
        textBytes.chop(2);
    const QString headerText =
        QStringDecoder(QStringConverter::Utf16LE)(textBytes);

    QHash<QString, QString> attrs;
    static const QRegularExpression attrRe(QStringLiteral("([A-Za-z_][\\w:]*)=\"([^\"]*)\""));
    auto it = attrRe.globalMatch(headerText);
    while (it.hasNext()) {
        const auto m = it.next();
        QString value = m.captured(2);
        value.replace(QLatin1String("&lt;"), QLatin1String("<"));
        value.replace(QLatin1String("&gt;"), QLatin1String(">"));
        value.replace(QLatin1String("&quot;"), QLatin1String("\""));
        value.replace(QLatin1String("&amp;"), QLatin1String("&"));
        attrs.insert(m.captured(1), value);
    }

    m_title = attrs.value(QStringLiteral("Title"));
    if (m_title.isEmpty())
        m_title = QFileInfo(m_path).completeBaseName();
    m_description = attrs.value(QStringLiteral("Description"));
    m_encoding = attrs.value(QStringLiteral("Encoding"), QStringLiteral("UTF-8"));
    m_version = attrs.value(QStringLiteral("GeneratedByEngineVersion"), QStringLiteral("2.0"))
                    .toDouble();

    const QString encrypted = attrs.value(QStringLiteral("Encrypted"), QStringLiteral("No"));
    if (encrypted == QLatin1String("No"))
        m_encrypt = 0;
    else if (encrypted == QLatin1String("Yes"))
        m_encrypt = 1;
    else
        m_encrypt = encrypted.toInt();

    if (m_version >= 3.0) {
        if (error)
            *error = QStringLiteral("暂不支持 MDX 3.0 格式（需 xxhash 密钥解析）");
        return false;
    }
    if (m_encrypt & 0x01) {
        if (error)
            *error = QStringLiteral("该词典使用注册码加密（Encrypted=1），需要作者密钥");
        return false;
    }
    return true;
}

bool MdictDict::readKeys(QString *error)
{
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法打开文件");
        return false;
    }
    if (!f.seek(m_keyBlockOffset)) {
        if (error)
            *error = QStringLiteral("定位 key 索引失败");
        return false;
    }

    const QByteArray numbers = f.read(8 * 5);
    if (numbers.size() != 40) {
        if (error)
            *error = QStringLiteral("key 索引头部截断");
        return false;
    }
    char adlerBuf[4];
    if (f.read(adlerBuf, 4) != 4) {
        if (error)
            *error = QStringLiteral("key 索引校验缺失");
        return false;
    }
    const quint32 stored = readBE32(reinterpret_cast<const uchar *>(adlerBuf));
    if (mdxAdler32(numbers.constData(), numbers.size()) != stored) {
        if (error)
            *error = QStringLiteral("key 索引校验失败（可能为注册码加密词典）");
        return false;
    }

    const uchar *n = reinterpret_cast<const uchar *>(numbers.constData());
    const qint64 numKeyBlocks = qint64(readBE64(n));
    const qint64 numEntries = qint64(readBE64(n + 8));
    const qint64 infoDecompSize = qint64(readBE64(n + 16));
    const qint64 infoSize = qint64(readBE64(n + 24));
    const qint64 keyBlockSize = qint64(readBE64(n + 32));

    if (infoSize <= 0 || infoSize > (256ll << 20) || keyBlockSize <= 0
        || keyBlockSize > (4ll << 30)) {
        if (error)
            *error = QStringLiteral("key 索引长度异常");
        return false;
    }

    QByteArray keyInfoBlob = f.read(infoSize);
    if (keyInfoBlob.size() != infoSize) {
        if (error)
            *error = QStringLiteral("key 索引数据截断");
        return false;
    }
    if (!keyInfoBlob.startsWith(QByteArray("\x02\x00\x00\x00", 4))) {
        if (error)
            *error = QStringLiteral("key 索引压缩方式未知（需 LZO 支持）");
        return false;
    }
    if (m_encrypt & 0x02)
        keyInfoBlob = mdxDecrypt(keyInfoBlob);

    // inflate the key-info payload (block layout: [info][adler][zlib data])
    QByteArray keyInfo;
    {
        const QByteArray payload = keyInfoBlob.mid(8);
        QByteArray out;
        out.resize(int(infoDecompSize));
        z_stream strm;
        memset(&strm, 0, sizeof(strm));
        strm.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(payload.constData()));
        strm.avail_in = uInt(payload.size());
        strm.next_out = reinterpret_cast<Bytef *>(out.data());
        strm.avail_out = uInt(out.size());
        if (z_inflateInit2_(&strm, 15, ZLIB_VERSION, int(sizeof(z_stream))) != Z_OK) {
            if (error)
                *error = QStringLiteral("zlib 初始化失败");
            return false;
        }
        const int rc = z_inflate(&strm, Z_FINISH);
        const qsizetype produced = out.size() - qsizetype(strm.avail_out);
        z_inflateEnd(&strm);
        if (rc != Z_STREAM_END || produced <= 0) {
            if (error)
                *error = QStringLiteral("key 索引解压失败");
            return false;
        }
        out.resize(int(produced));
        keyInfo = out;
    }

    // parse key block info entries (v2: Q/H numbers)
    QVector<QPair<qint64, qint64>> blockSizes; // compressed, decompressed
    {
        qsizetype i = 0;
        const uchar *p = reinterpret_cast<const uchar *>(keyInfo.constData());
        while (i + 8 + 2 + 2 + 8 + 8 <= keyInfo.size()) {
            i += 8; // number of entries
            const quint16 headSize = quint16((quint8(p[i]) << 8) | quint8(p[i + 1]));
            i += 2 + headSize + 1;
            if (i + 2 > keyInfo.size())
                break;
            const quint16 tailSize = quint16((quint8(p[i]) << 8) | quint8(p[i + 1]));
            i += 2 + tailSize + 1;
            if (i + 16 > keyInfo.size())
                break;
            const qint64 compSize = qint64(readBE64(p + i));
            const qint64 decompSize = qint64(readBE64(p + i + 8));
            i += 16;
            blockSizes.append({compSize, decompSize});
        }
    }
    if (blockSizes.isEmpty() || qint64(blockSizes.size()) != numKeyBlocks) {
        if (error)
            *error = QStringLiteral("key 块信息解析失败");
        return false;
    }

    QByteArray keyBlocks = f.read(keyBlockSize);
    if (keyBlocks.size() != keyBlockSize) {
        if (error)
            *error = QStringLiteral("key 块数据截断");
        return false;
    }

    m_keys.reserve(int(numEntries));
    qsizetype pos = 0;
    for (const auto &sizes : blockSizes) {
        if (pos + sizes.first > keyBlocks.size()) {
            if (error)
                *error = QStringLiteral("key 块越界");
            return false;
        }
        QByteArray block;
        {
            const char *data = keyBlocks.constData() + pos;
            z_stream strm;
            memset(&strm, 0, sizeof(strm));
            const quint32 info = readBE32(reinterpret_cast<const uchar *>(data));
            const int compression = int(info & 0xF);
            const int encryption = int((info >> 4) & 0xF);
            QByteArray payload = QByteArray(data + 8, int(sizes.first) - 8);
            if (encryption == 1) {
                const quint32 adler = readBE32(reinterpret_cast<const uchar *>(data + 4));
                QByteArray seed(4, '\0');
                seed[0] = char((adler >> 24) & 0xFF);
                seed[1] = char((adler >> 16) & 0xFF);
                seed[2] = char((adler >> 8) & 0xFF);
                seed[3] = char(adler & 0xFF);
                seed.append(char(0x95));
                seed.append(char(0x36));
                seed.append(char(0x00));
                seed.append(char(0x00));
                const QByteArray key = ripemd128(seed);
                const int encSize = int((info >> 8) & 0xFF);
                payload = fastDecrypt(payload.left(encSize), key) + payload.mid(encSize);
            } else if (encryption != 0) {
                if (error)
                    *error = QStringLiteral("key 块使用不支持的加密方式");
                return false;
            }
            if (compression == 2) {
                block.resize(int(sizes.second));
                strm.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(payload.constData()));
                strm.avail_in = uInt(payload.size());
                strm.next_out = reinterpret_cast<Bytef *>(block.data());
                strm.avail_out = uInt(block.size());
                if (z_inflateInit2_(&strm, 15, ZLIB_VERSION, int(sizeof(z_stream))) != Z_OK) {
                    if (error)
                        *error = QStringLiteral("zlib 初始化失败");
                    return false;
                }
                const int rc = z_inflate(&strm, Z_FINISH);
                block.resize(int(block.size() - qsizetype(strm.avail_out)));
                z_inflateEnd(&strm);
                if (rc != Z_STREAM_END) {
                    if (error)
                        *error = QStringLiteral("key 块解压失败");
                    return false;
                }
            } else if (compression == 0) {
                block = payload;
            } else {
                if (error)
                    *error = QStringLiteral("key 块使用 LZO 压缩（暂不支持）");
                return false;
            }
        }
        pos += sizes.first;

        // split: Q offset + NUL-terminated key (UTF-16 keys use two NULs)
        const bool utf16 =
            m_encoding.compare(QLatin1String("UTF-16"), Qt::CaseInsensitive) == 0;
        qsizetype i = 0;
        while (i + 8 < block.size()) {
            const quint64 recordOffset = readBE64(reinterpret_cast<const uchar *>(block.constData()) + i);
            i += 8;
            qsizetype end = i;
            if (utf16) {
                while (end + 1 < block.size()
                       && !(block.at(end) == '\0' && block.at(end + 1) == '\0'))
                    end += 2;
            } else {
                while (end < block.size() && block.at(end) != '\0')
                    ++end;
            }
            if (end > block.size())
                break;
            const QByteArray rawKey = block.mid(i, end - i);
            const QString key = decodeText(rawKey);
            if (!key.isEmpty())
                m_keys.append({qint64(recordOffset), key});
            if (end >= block.size())
                break;
            i = end + (utf16 ? 2 : 1);
        }
    }

    if (m_keys.isEmpty()) {
        if (error)
            *error = QStringLiteral("没有解析到词条（可能加密或格式特殊）");
        return false;
    }

    // ---- record block table ----
    m_recordBlockOffset = f.pos();
    if (!f.seek(m_recordBlockOffset)) {
        if (error)
            *error = QStringLiteral("定位词条数据失败");
        return false;
    }
    const QByteArray recNumbers = f.read(8 * 4);
    if (recNumbers.size() != 32) {
        if (error)
            *error = QStringLiteral("词条块头部截断");
        return false;
    }
    const uchar *r = reinterpret_cast<const uchar *>(recNumbers.constData());
    const qint64 numRecordBlocks = qint64(readBE64(r));
    qint64 blockDataOffset = m_recordBlockOffset + 32 + numRecordBlocks * 16;
    {
        QByteArray table = f.read(numRecordBlocks * 16);
        if (table.size() != numRecordBlocks * 16) {
            if (error)
                *error = QStringLiteral("词条块信息截断");
            return false;
        }
        m_recordInfo.reserve(int(numRecordBlocks));
        for (qint64 i = 0; i < numRecordBlocks; ++i) {
            const uchar *p = reinterpret_cast<const uchar *>(table.constData()) + i * 16;
            m_recordInfo.append({qint64(readBE64(p)), qint64(readBE64(p + 8))});
        }
    }
    m_recordBlockOffset = blockDataOffset;
    m_recordBase.clear();
    m_recordBase.reserve(m_recordInfo.size() + 1);
    qint64 acc = 0;
    m_recordBase.append(0);
    for (const auto &info : m_recordInfo) {
        acc += info.second;
        m_recordBase.append(acc);
    }
    if (acc <= 0) {
        if (error)
            *error = QStringLiteral("词条数据长度异常");
        return false;
    }
    return true;
}

QByteArray MdictDict::decodeBlock(const char *data, qsizetype size, qint64 decompSize,
                                  QString *error) const
{
    if (size < 8) {
        if (error)
            *error = QStringLiteral("块数据截断");
        return {};
    }
    const quint32 info = readBE32(reinterpret_cast<const uchar *>(data));
    const int compression = int(info & 0xF);
    const int encryption = int((info >> 4) & 0xF);
    const int encSize = int((info >> 8) & 0xFF);
    QByteArray payload(data + 8, int(size - 8));

    if (encryption == 1) {
        QByteArray seed(data + 4, 4);
        seed.append(char(0x95));
        seed.append(char(0x36));
        seed.append(char(0x00));
        seed.append(char(0x00));
        const QByteArray key = ripemd128(seed);
        payload = fastDecrypt(payload.left(encSize), key) + payload.mid(encSize);
    } else if (encryption != 0) {
        if (error)
            *error = QStringLiteral("块使用不支持的加密方式");
        return {};
    }

    QByteArray out;
    if (compression == 0) {
        out = payload;
    } else if (compression == 2) {
        out.resize(int(decompSize));
        z_stream strm;
        memset(&strm, 0, sizeof(strm));
        strm.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(payload.constData()));
        strm.avail_in = uInt(payload.size());
        strm.next_out = reinterpret_cast<Bytef *>(out.data());
        strm.avail_out = uInt(out.size());
        if (z_inflateInit2_(&strm, 15, ZLIB_VERSION, int(sizeof(z_stream))) != Z_OK) {
            if (error)
                *error = QStringLiteral("zlib 初始化失败");
            return {};
        }
        const int rc = z_inflate(&strm, Z_FINISH);
        out.resize(int(out.size() - qsizetype(strm.avail_out)));
        z_inflateEnd(&strm);
        if (rc != Z_STREAM_END) {
            if (error)
                *error = QStringLiteral("块解压失败");
            return {};
        }
    } else {
        if (error)
            *error = QStringLiteral("块使用 LZO 压缩（暂不支持）");
        return {};
    }
    return out;
}

QByteArray MdictDict::recordData(qint64 start, qint64 end) const
{
    QByteArray out;
    qint64 pos = start;
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly))
        return out;
    while (pos < end) {
        int block = 0;
        // find the block holding `pos`
        while (block + 1 < m_recordBase.size() && m_recordBase.at(block + 1) <= pos)
            ++block;
        if (block >= m_recordInfo.size())
            break;
        const qint64 base = m_recordBase.at(block);
        if (m_cachedBlockIndex != block) {
            qint64 fileOffset = m_recordBlockOffset;
            for (int i = 0; i < block; ++i)
                fileOffset += m_recordInfo.at(i).first;
            if (!f.seek(fileOffset))
                break;
            const QByteArray comp = f.read(m_recordInfo.at(block).first);
            m_cachedBlock = decodeBlock(comp.constData(), comp.size(),
                                        m_recordInfo.at(block).second, nullptr);
            m_cachedBlockBase = base;
            m_cachedBlockIndex = block;
        }
        if (m_cachedBlock.isEmpty())
            break;
        const qint64 blockEnd = m_cachedBlockBase + m_cachedBlock.size();
        const qint64 take = qMin(end, blockEnd) - pos;
        if (take <= 0)
            break;
        out.append(m_cachedBlock.mid(int(pos - m_cachedBlockBase), int(take)));
        pos += take;
    }
    return out;
}

int MdictDict::lowerBound(const QString &folded) const
{
    int lo = 0, hi = m_keys.size();
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        if (foldWord(m_keys.at(mid).text) < folded)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

QVector<QPair<QString, QString>> MdictDict::lookup(const QString &word, int maxHits) const
{
    QVector<QPair<QString, QString>> result;
    if (!m_valid || word.isEmpty() || m_keys.isEmpty())
        return result;

    const QString folded = foldWord(word);
    int i = lowerBound(folded);
    int hits = 0;
    for (; i < m_keys.size() && hits < maxHits; ++i) {
        const KeyEntry &entry = m_keys.at(i);
        if (foldWord(entry.text) != folded)
            break;
        const qint64 start = entry.recordOffset;
        const qint64 end = (i + 1 < m_keys.size()) ? m_keys.at(i + 1).recordOffset
                                                   : m_recordBase.last();
        if (end <= start)
            continue;
        const QString html = decodeText(recordData(start, end));
        if (!html.isEmpty()) {
            result.append({entry.text, html});
            ++hits;
        }
    }
    return result;
}

QStringList MdictDict::suggestions(const QString &prefix, int max) const
{
    QStringList out;
    if (!m_valid || prefix.isEmpty())
        return out;
    const QString f = foldWord(prefix);
    for (int i = lowerBound(f); i < m_keys.size() && out.size() < max; ++i) {
        const QString fw = foldWord(m_keys.at(i).text);
        if (!fw.startsWith(f))
            break;
        if (!out.contains(m_keys.at(i).text))
            out.append(m_keys.at(i).text);
    }
    return out;
}
