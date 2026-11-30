#include "lookupcontroller.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QUrl>

#include "aquatheme.h"
#include "core/articlehtml.h"
#include "core/dictlibrary.h"

LookupController::LookupController(DictLibrary *library, AquaTheme *theme, QObject *parent)
    : QObject(parent)
    , m_library(library)
    , m_theme(theme)
{
    if (m_theme) {
        connect(m_theme, &AquaTheme::darkChanged, this, [this] { rerender(); });
    }
    // Initial page is the welcome/empty state (no built-in demo content).
    buildPage();
}

void LookupController::setQuery(const QString &value)
{
    if (m_query == value)
        return;
    m_query = value;
    emit queryChanged();
    rebuildSuggestions();
}

void LookupController::setMode(int mode)
{
    if (m_mode == mode)
        return;
    m_mode = mode;
    emit modeChanged();
}

void LookupController::setTopInset(int value)
{
    value = qBound(0, value, 400);
    if (m_topInset == value)
        return;
    m_topInset = value;
    emit insetsChanged();
    if (!m_currentWord.isEmpty())
        buildPage();
}

void LookupController::setBottomInset(int value)
{
    value = qBound(0, value, 400);
    if (m_bottomInset == value)
        return;
    m_bottomInset = value;
    emit insetsChanged();
    if (!m_currentWord.isEmpty())
        buildPage();
}

void LookupController::submit(const QString &word)
{
    const QString trimmed = word.trimmed();
    if (trimmed.isEmpty())
        return;

    // User-driven navigation: remember where we came from.
    if (!m_currentWord.isEmpty() && m_currentWord != trimmed)
        m_backStack.append(m_currentWord);
    if (!m_currentWord.isEmpty() && m_currentWord != trimmed)
        m_forwardStack.clear();
    if (!m_backStack.isEmpty() || !m_forwardStack.isEmpty())
        emit navigationChanged();
    if (m_query != trimmed) {
        m_query = trimmed;
        emit queryChanged();
    }
    if (m_currentWord == trimmed) {
        // Re-run anyway: dictionaries may have been toggled.
        if (m_mode == 1)
            buildFullTextPage();
        else
            buildPage();
    } else {
        m_currentWord = trimmed;
        emit currentWordChanged();
        if (m_mode == 1)
            buildFullTextPage();
        else
            buildPage();
    }
    m_suggestions.clear();
    emit suggestionsChanged();
    emit searched(trimmed);
}

void LookupController::goBack()
{
    if (m_backStack.isEmpty())
        return;
    if (!m_currentWord.isEmpty())
        m_forwardStack.append(m_currentWord);
    const QString target = m_backStack.takeLast();
    emit navigationChanged();
    navigateTo(target);
}

void LookupController::goForward()
{
    if (m_forwardStack.isEmpty())
        return;
    if (!m_currentWord.isEmpty())
        m_backStack.append(m_currentWord);
    const QString target = m_forwardStack.takeLast();
    emit navigationChanged();
    navigateTo(target);
}

void LookupController::navigateTo(const QString &word)
{
    if (word.isEmpty())
        return;
    if (m_query != word) {
        m_query = word;
        emit queryChanged();
    }
    m_currentWord = word;
    emit currentWordChanged();
    buildPage();
    emit searched(word);
}

void LookupController::rerender()
{
    if (!m_currentWord.isEmpty())
        buildPage();
}

void LookupController::welcome()
{
    // Show the empty/welcome state (no word, no results).
    m_currentWord.clear();
    m_query.clear();
    m_suggestions.clear();
    emit currentWordChanged();
    emit queryChanged();
    emit suggestionsChanged();
    buildPage();
}

void LookupController::buildPage()
{
    m_sectionNames.clear();
    QVector<ArticleSection> sections;
    if (!m_currentWord.isEmpty() && m_library)
        sections = m_library->lookup(m_currentWord);

    for (const auto &s : sections)
        m_sectionNames.append(s.dictName);

    const bool dark = m_theme ? m_theme->dark() : false;
    QString hint;
    if (m_currentWord.isEmpty()) {
        hint = m_library && m_library->hasDicts()
            ? QStringLiteral("在上方输入单词，按 Enter 查询；词典库在 设置 → 词典库 中管理。")
            : QStringLiteral("尚未添加词典。打开 设置 → 词典库 添加词典文件夹，或把词典文件放进"
                             "「文档\\AquaDicts」后点重新扫描。");
    } else if (m_library && !m_library->hasDicts()) {
        hint = QStringLiteral("尚未添加词典。打开 设置 → 词典库 添加词典文件夹，或把词典文件放进"
                             "「文档\\AquaDicts」后点重新扫描。");
    } else {
        hint = QStringLiteral("已启用的词典中没有命中该词条；试试其他拼写，或检查词典是否已启用。");
    }
    m_html = ArticleHtml::buildPage(m_currentWord, sections, dark, hint, m_topInset, m_bottomInset);
    emit pageHtmlChanged();
}

void LookupController::submitWord(const QString &word)
{
    const QString trimmed = word.trimmed();
    if (trimmed.isEmpty())
        return;
    if (m_mode != 0)
        setMode(0);
    submit(trimmed);
}

void LookupController::buildFullTextPage()
{
    m_sectionNames.clear();
    QVector<ArticleSection> sections;
    QVariantList groups;
    if (!m_currentWord.isEmpty() && m_library)
        groups = m_library->fullTextSearch(m_currentWord, 100);

    for (const QVariant &item : groups) {
        const QVariantMap group = item.toMap();
        const QStringList words = group.value(QStringLiteral("words")).toStringList();
        ArticleSection section;
        section.dictName = group.value(QStringLiteral("dict")).toString();
        section.colorKey = group.value(QStringLiteral("colorKey")).toString();
        section.tag = QStringLiteral("%1 条").arg(words.size());
        QString html = QStringLiteral("<div class=\"fts-list\">");
        for (const QString &word : words) {
            const QString href = QStringLiteral("entry://%1")
                                     .arg(QString::fromLatin1(QUrl::toPercentEncoding(word)));
            html += QStringLiteral("<a class=\"fts-word\" href=\"%1\">%2</a>")
                        .arg(href.toHtmlEscaped(), word.toHtmlEscaped());
        }
        html += QStringLiteral("</div>");
        section.html = html;
        sections.append(section);
        m_sectionNames.append(section.dictName);
    }

    const bool dark = m_theme ? m_theme->dark() : false;
    QString hint;
    if (m_currentWord.isEmpty()) {
        hint = QStringLiteral("输入要全文检索的词，按 Enter 搜索。");
    } else if (m_library && m_library->ftsReadyCount() == 0) {
        hint = QStringLiteral("尚未建立全文索引。打开 设置 → 词典库 → 全文索引，"
                              "点「建立全文索引」后即可跨词典全文检索。");
    } else {
        hint = QStringLiteral("已建立索引的词典中没有命中；试试其他关键词，"
                              "或为更多词典建立全文索引。");
    }
    m_html = ArticleHtml::buildPage(m_currentWord, sections, dark, hint, m_topInset, m_bottomInset);
    emit pageHtmlChanged();
}

void LookupController::rebuildSuggestions()
{
    QElapsedTimer timer;
    timer.start();
    QStringList result;
    const QString q = m_query.trimmed();
    if (!q.isEmpty()) {
        if (m_library && m_library->hasDicts())
            result = m_library->suggestions(q, 6);
    }
    qDebug("AQUA-SUGGEST %.1f ms -> %lld results", double(timer.nsecsElapsed()) / 1e6,
           (long long)result.size());
    if (result == m_suggestions)
        return;
    m_suggestions = result;
    emit suggestionsChanged();
}
