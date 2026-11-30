#pragma once

#include <QString>
#include <QStringList>

// TextNormalize — query-time normalization used to make lookups more forgiving.
//
// The dictionaries themselves are exact-match, so a small set of candidates is
// generated here and tried in order: full-width → half-width (NFKC), case
// variants, Simplified ↔ Traditional (OpenCC) and English inflection stripping
// with a compact irregular table.
namespace TextNormalize {

// All candidates for `word`, best first and without duplicates. The original
// spelling is always the first element.
QStringList queryVariants(const QString &word);

// English lemma candidates ("apples" → "apple", "running" → "run", …).
QStringList englishLemmas(const QString &word);

// Simplified ↔ Traditional variants (empty when the conversion is unavailable
// or produces the same text).
QStringList chineseVariants(const QString &word);

// Folded form used for ranking/prefix comparison: NFKC + lower-case.
QString foldForMatch(const QString &text);

bool isAsciiWord(const QString &word);

} // namespace TextNormalize
