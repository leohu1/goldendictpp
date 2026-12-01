#pragma once

#include <QAtomicInt>
#include <QRegularExpression>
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

    // Regular-expression match over the dictionary's headwords. Returns false
    // when the format cannot enumerate headwords. `out` receives up to `max`
    // matches (the engine enumerates lazily and stops at `max` when possible).
    virtual bool regexHeadwords(const QRegularExpression &re, int max, QStringList &out) const
    {
        Q_UNUSED(re);
        Q_UNUSED(max);
        Q_UNUSED(out);
        return false;
    }

    // Full-text search support (Xapian index inside the dictionary engine).
    virtual bool supportsFullText() const { return false; }
    virtual bool hasFullTextIndex() const { return false; }
    // True when the on-disk index predates the dictionary files (dictionary was
    // updated/regenerated), so the index must be rebuilt before it can be trusted.
    virtual bool fullTextIndexIsStale() const { return false; }
    // Blocking; long for big dictionaries. Returns false and fills `error` on
    // failure. `cancel` (optional) aborts the build when set to non-zero.
    virtual bool buildFullTextIndex(QString *error, QAtomicInt *cancel = nullptr)
    {
        Q_UNUSED(error);
        Q_UNUSED(cancel);
        return false;
    }
    // Returns matching headwords (empty when no index / no matches).
    virtual QStringList fullText(const QString &query, int maxResults) const
    {
        Q_UNUSED(query);
        Q_UNUSED(maxResults);
        return {};
    }

    // Optional: stable per-dictionary id used by custom URL schemes
    // (e.g. bres://<id>/style.css). Empty when not applicable.
    virtual QString key() const { return {}; }

    // Optional: embedded resource (picture/audio/css) referenced by an article,
    // e.g. "pic/apple.png". Empty means "not available".
    virtual QByteArray resource(const QString &name) const
    {
        Q_UNUSED(name);
        return {};
    }
};
