#pragma once

#include <QByteArray>
#include <QFile>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

// Random-access reader for StarDict data files.
// Supports the three layouts found in the wild:
//   *.dict.dz   dictzip (gzip container with the RA extra field, chunked deflate)
//   *.dict      uncompressed
//   *.dict.gz   whole-stream gzip
class DictZipFile
{
public:
    bool openDictzip(const QString &path, QString *error);
    bool openPlain(const QString &path, QString *error);
    bool openWholeGzip(const QString &path, QString *error);

    bool isOpen() const { return m_open; }
    qint64 size() const { return m_size; }

    // Read `len` bytes at `pos` of the uncompressed stream.
    QByteArray read(qint64 pos, qint64 len) const;

private:
    bool parseHeader(QString *error);
    bool loadChunk(int index) const;
    bool inflateRaw(const char *data, qsizetype size, QByteArray *out, qsizetype maxSize) const;

    mutable QFile m_file;
    bool m_open = false;
    bool m_raw = false;
    qint64 m_size = 0;
    qint64 m_dataStart = 0;
    int m_chunkSize = 58315;
    QVector<quint32> m_chunkStart;
    QVector<quint32> m_chunkComp;
    QByteArray m_whole; // for plain / whole-gzip modes

    mutable int m_cachedIndex = -1;
    mutable QByteArray m_cachedChunk;
};

// One StarDict dictionary (.ifo/.idx/.dict[.dz]).
class StardictDict
{
public:
    struct Entry
    {
        QString word;
        quint32 offset = 0;
        quint32 size = 0;
    };

    bool open(const QString &ifoPath, QString *error);

    bool isValid() const { return m_valid; }
    QString name() const { return m_bookName; }
    QString ifoPath() const { return m_ifoPath; }
    QString version() const { return m_version; }
    QString description() const { return m_description; }
    int wordCount() const { return m_index.size(); }

    // Headword lookup with case/diacritic folding. Returns (headword, html).
    QVector<QPair<QString, QString>> lookup(const QString &word, int maxHits = 8) const;
    QStringList suggestions(const QString &prefix, int max = 6) const;

private:
    QString renderEntry(const QByteArray &raw) const;
    QByteArray rawEntry(const Entry &entry) const;
    int lowerBound(const QString &folded) const;

    QString m_ifoPath;
    QString m_bookName;
    QString m_version;
    QString m_sametype;
    QString m_description;
    bool m_valid = false;

    QVector<Entry> m_index;
    QHash<QString, int> m_foldFirst; // folded headword -> first index
    DictZipFile m_data;
};
