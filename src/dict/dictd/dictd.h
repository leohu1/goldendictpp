#pragma once

#include "dict/dictsource.h"

// dictd (.index + .dict): tab separated "headword\toffset\tlength" index plus a
// data file, optionally gzip compressed.
class DictdDict : public DictSource
{
public:
    bool open(const QString &indexPath, QString *error);

    QString name() const override { return m_name; }
    QString description() const override { return m_description; }
    int wordCount() const override { return m_keys.size(); }
    QVector<QPair<QString, QString>> lookup(const QString &word, int maxHits) const override;
    QStringList suggestions(const QString &prefix, int max) const override;

private:
    struct Entry
    {
        QString key;
        qint64 offset = 0;
        qint64 size = 0;
    };

    QByteArray readData(qint64 offset, qint64 size) const;

    QString m_name;
    QString m_description;
    QString m_dataPath;
    QByteArray m_dict;
    QVector<Entry> m_entries; // sorted by folded key
    QVector<QString> m_keys;
};
