#pragma once

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

// DictSource — the single interface every dictionary format implements.
// The shell only talks to this interface, so adding a format never touches UI
// code. Mirrors goldendict-ng's "dictionary" abstraction where each format
// module (dictd, dsl, mdx, stardict …) exposes the same query surface.
class DictSource
{
public:
    virtual ~DictSource() = default;

    // Human readable name shown in the chip bar and dictionary manager.
    virtual QString name() const = 0;
    virtual QString description() const = 0;
    virtual int wordCount() const = 0;

    // All headword matches for `word`; each pair is (headword, html body).
    virtual QVector<QPair<QString, QString>> lookup(const QString &word, int maxHits) const = 0;

    // Headword prefix suggestions for the search field.
    virtual QStringList suggestions(const QString &prefix, int max) const = 0;
};
