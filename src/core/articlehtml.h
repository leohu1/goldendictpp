#pragma once

#include <QString>
#include <QVector>

// One dictionary's rendered contribution to an article page.
struct ArticleSection
{
    QString dictName;
    QString tag;
    QString colorKey; // accent / green / orange / purple / red
    QString html;     // entry body HTML
    // First pronunciation resource found in the entry (gdau:// or sound://…).
    // Rendered as a speaker button in the card header; empty means no audio.
    QString audioUrl;
};

namespace ArticleHtml {

// Build a self-contained article document (fragment styling inline) for the
// WebEngine article view. `dark` selects the palette; `topInset`/`bottomInset`
// reserve room for the glass chrome that floats above the page. When `sections`
// is empty a centred empty state is rendered instead (welcome / not found).
QString buildPage(const QString &word, const QVector<ArticleSection> &sections, bool dark,
                  const QString &emptyHint = QString(), int topInset = 110,
                  int bottomInset = 60);

} // namespace ArticleHtml
