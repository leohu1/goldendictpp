#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

// Debug helper: returns RIPEMD-128 test vectors ("", "a", "abc") as hex,
// used by AQUA_DIAG to validate the crypto implementation.
QString mdictRipemdSelfTest();

// MdictDict — MDict dictionary reader (.mdx, engine 2.0 format).
// Supports: zlib/plain record+key blocks, Encrypted=2 key-info scrambling
// (RIPEMD-128 + fast_decrypt, no registration key needed), UTF-8/UTF-16LE/GBK
// encodings. LZO-compressed files and .mdd resources are not supported yet.
class MdictDict
{
public:
    bool open(const QString &path, QString *error);

    bool isValid() const { return m_valid; }
    QString name() const { return m_title; }
    QString description() const { return m_description; }
    QString path() const { return m_path; }
    int wordCount() const { return m_keys.size(); }

    // Headword lookup with case folding. Returns (headword, html).
    QVector<QPair<QString, QString>> lookup(const QString &word, int maxHits = 8) const;
    QStringList suggestions(const QString &prefix, int max = 6) const;

private:
    struct KeyEntry
    {
        qint64 recordOffset = 0;
        QString text;
    };

    bool readHeader(QString *error);
    bool readKeys(QString *error);
    QByteArray decodeBlock(const char *data, qsizetype size, qint64 decompSize,
                           QString *error) const;
    QByteArray recordData(qint64 start, qint64 end) const;
    QString decodeText(const QByteArray &raw) const;
    int lowerBound(const QString &folded) const;
    QString foldWord(const QString &word) const;

    QString m_path;
    QString m_title;
    QString m_description;
    QString m_encoding = QStringLiteral("UTF-8");
    int m_encrypt = 0;
    double m_version = 2.0;
    bool m_valid = false;

    qint64 m_keyBlockOffset = 0;
    qint64 m_recordBlockOffset = 0;
    QVector<KeyEntry> m_keys;
    // record block info: (compressedSize, decompressedSize) in file order
    QVector<QPair<qint64, qint64>> m_recordInfo;
    QVector<qint64> m_recordBase; // cumulative decompressed offsets

    mutable qint64 m_cachedBlockIndex = -1;
    mutable QByteArray m_cachedBlock;
    mutable qint64 m_cachedBlockBase = 0;
};
