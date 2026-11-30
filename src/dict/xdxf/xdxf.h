#pragma once

#include "dict/dictsource.h"

// XDXF (.xdxf): XML dictionary, one <ar> per article with <k> key and <def> body.
class XdxfDict : public DictSource
{
public:
    bool open(const QString &path, QString *error);

    QString name() const override { return m_name; }
    QString description() const override { return m_description; }
    int wordCount() const override { return m_entries.size(); }
    QVector<QPair<QString, QString>> lookup(const QString &word, int maxHits) const override;
    QStringList suggestions(const QString &prefix, int max) const override;

private:
    struct Entry
    {
        QString key;
        QString html;
    };

    QString m_name;
    QString m_description;
    QVector<Entry> m_entries; // sorted by folded key
};
