#pragma once

#include <QString>

// Minimal helpers shared by the text based formats (DSL / XDXF / dictd):
// HTML escaping, a diacritic/case folding key, and binary search over a sorted
// headword vector.
namespace DictText {

QString fold(const QString &word);
QString escape(const QString &text);

// Returns the first index in `keys` whose folded form is >= folded(prefix).
int lowerBound(const QVector<QString> &keys, const QString &folded);

} // namespace DictText
