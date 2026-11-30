#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>

class DictSource;

// One supported dictionary format.
struct DictFormatInfo
{
    QString id;          // stable id, e.g. "stardict"
    QString displayName; // shown in the dictionary manager
    QStringList globs;   // file patterns the library scanner looks for
    QString suffixHint;  // primary suffix, used for the file dialog filter
};

namespace DictFormats {

// Formats compiled into this build (see src/dict/<id>/).
QVector<DictFormatInfo> all();

// Scanner file patterns, e.g. {"*.ifo", "*.mdx", "*.dsl", "*.xdxf", "*.index"}.
QStringList fileGlobs();

// Opens `path` with the matching format. Returns nullptr on failure and fills
// `error` (Chinese, user-facing) plus `formatId` when the format was identified.
std::shared_ptr<DictSource> open(const QString &path, QString *error, QString *formatId);

} // namespace DictFormats
