#pragma once

#include "dict/dictsource.h"

// ABBYY Lingvo DSL (.dsl): UTF-16LE / UTF-8 text, headword at column 0,
// body lines indented with a tab. Tags ([b] [i] [u] [c red] [trn] [[link]])
// are mapped to HTML.
class DslDict : public DictSource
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
