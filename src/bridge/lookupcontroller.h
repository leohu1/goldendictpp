#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantList>

#include "core/articlehtml.h"

class AquaTheme;
class DictLibrary;
class SemanticSearch;

// LookupController — turns a query into an article document for the WebEngine
// view, falling back to the built-in demo page when no dictionaries are loaded.
class LookupController : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QString currentWord READ currentWord NOTIFY currentWordChanged)
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(QStringList suggestions READ suggestions NOTIFY suggestionsChanged)
    Q_PROPERTY(QString pageHtml READ pageHtml NOTIFY pageHtmlChanged)
    Q_PROPERTY(QString translateText READ translateText WRITE setTranslateText
               NOTIFY translateTextChanged)
    Q_PROPERTY(QVariantList sectionNames READ sectionNames NOTIFY pageHtmlChanged)
    Q_PROPERTY(int sectionCount READ sectionCount NOTIFY pageHtmlChanged)
    Q_PROPERTY(int topInset READ topInset WRITE setTopInset NOTIFY insetsChanged)
    Q_PROPERTY(int bottomInset READ bottomInset WRITE setBottomInset NOTIFY insetsChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY navigationChanged)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY navigationChanged)

public:
    LookupController(DictLibrary *library, AquaTheme *theme, QObject *parent = nullptr);

    QString query() const { return m_query; }
    void setQuery(const QString &value);
    QString currentWord() const { return m_currentWord; }
    int mode() const { return m_mode; }
    void setMode(int mode);
    QStringList suggestions() const { return m_suggestions; }
    QString pageHtml() const { return m_html; }
    QString translateText() const { return m_translateText; }
    void setTranslateText(const QString &value);
    QVariantList sectionNames() const { return m_sectionNames; }
    int sectionCount() const { return m_sectionNames.size(); }
    int topInset() const { return m_topInset; }
    void setTopInset(int value);
    int bottomInset() const { return m_bottomInset; }
    void setBottomInset(int value);

    bool canGoBack() const { return !m_backStack.isEmpty(); }
    bool canGoForward() const { return !m_forwardStack.isEmpty(); }

    Q_INVOKABLE void submit(const QString &word);
    // Used by article/results links: always resolves in dictionary mode.
    Q_INVOKABLE void submitWord(const QString &word);
    // Translation view: per-token glosses from the loaded dictionaries.
    Q_INVOKABLE void submitTranslation(const QString &text);
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    Q_INVOKABLE void rerender();
    Q_INVOKABLE void welcome();
    // The current article HTML with a different .page top padding; used by
    // the scan popup (which has no floating chrome above the article).
    Q_INVOKABLE QString pageHtmlForInset(int topInset) const;
    void setSemanticSearch(SemanticSearch *semantic) { m_semantic = semantic; }

signals:
    void queryChanged();
    void currentWordChanged();
    void modeChanged();
    void translateTextChanged();
    void suggestionsChanged();
    void searched(const QString &word);
    void pageHtmlChanged();
    void insetsChanged();
    void navigationChanged();

private:
    void navigateTo(const QString &word);
    void buildFullTextPage();
    // Headword regex (`re:` / `regex:`) and fuzzy (`~` / `fuzzy:`)
    // queries; rendered as clickable word chips per dictionary.
    void buildHeadwordQueryPage();
    QVector<ArticleSection> chipsSections(const QVariantList &groups,
                                          const QString &scheme = QStringLiteral("entry")) const;
    void buildSemanticPage();
    // Full-text scan is blocking inside the engine; paint a placeholder
    // first and run it from a 0-delay timer so the window stays informed.
    void runFullTextSearch(const QString &word);
    void renderFullTextResults(const QString &word);
    void buildTranslationPage();
    void rebuildSuggestions();
    void buildPage();

    DictLibrary *m_library = nullptr;
    AquaTheme *m_theme = nullptr;
    QString m_query;
    QString m_currentWord;
    QString m_translateText;
    int m_mode = 0;
    QStringList m_suggestions;
    QStringList m_backStack;
    QStringList m_forwardStack;
    QString m_html;
    QVariantList m_sectionNames;
    int m_topInset = 110;
    int m_bottomInset = 60;
    QString m_ftsQuery;
    QVariantList m_ftsResults;
    // 0 = normal lookup, 1 = regex headwords, 2 = fuzzy headwords.
    int m_queryKind = 0;
    QString m_headwordQuery;
    QStringList m_highlightTerms;
    SemanticSearch *m_semantic = nullptr;
};
