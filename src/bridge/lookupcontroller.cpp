#include "lookupcontroller.h"

#include <QDebug>
#include <QTimer>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QRegularExpressionMatchIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUrl>
#include <QVariantMap>

#include "aquatheme.h"
#include "core/articlehtml.h"
#include "core/dictlibrary.h"
#include "semantic/semanticsearch.h"

LookupController::LookupController(DictLibrary *library, AquaTheme *theme, QObject *parent)
    : QObject(parent)
    , m_library(library)
    , m_theme(theme)
{
    if (m_theme) {
        connect(m_theme, &AquaTheme::darkChanged, this, [this] { rerender(); });
    }
    if (m_library) {
        // Pronunciation availability is probed in the background; rebuild the page
        // once the answer is cached so the speaker button can appear.
        connect(m_library, &DictLibrary::audioProbeFinished, this, [this] {
            QTimer::singleShot(120, this, [this] {
                if (m_mode == 0 && !m_currentWord.isEmpty())
                    buildPage();
            });
        });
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
    if (m_mode == 1)
        buildFullTextPage();
    else if (m_mode == 2)
        buildTranslationPage();
    else
        buildPage();
}

void LookupController::setTranslateText(const QString &value)
{
    if (m_translateText == value)
        return;
    m_translateText = value;
    emit translateTextChanged();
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
    if (m_mode == 2) {
        submitTranslation(trimmed);
        return;
    }

    // Headword query syntax: "re:<pattern>" / "regex:<pattern>" for regular
    // expressions, "~<word>" / "fuzzy:<word>" for typo-tolerant matching.
    int queryKind = 0;
    QString headwordQuery = trimmed;
    if (trimmed.startsWith(QLatin1String("regex:"), Qt::CaseInsensitive)) {
        queryKind = 1;
        headwordQuery = trimmed.mid(6).trimmed();
    } else if (trimmed.startsWith(QLatin1String("re:"), Qt::CaseInsensitive)) {
        queryKind = 1;
        headwordQuery = trimmed.mid(3).trimmed();
    } else if (trimmed.startsWith(QLatin1String("fuzzy:"), Qt::CaseInsensitive)) {
        queryKind = 2;
        headwordQuery = trimmed.mid(6).trimmed();
    } else if (trimmed.startsWith(QLatin1Char('~'))) {
        queryKind = 2;
        headwordQuery = trimmed.mid(1).trimmed();
    } else if (trimmed.startsWith(QLatin1String("sem:"), Qt::CaseInsensitive)) {
        queryKind = 3;
        headwordQuery = trimmed.mid(4).trimmed();
    }
    m_queryKind = queryKind;
    m_headwordQuery = headwordQuery;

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

QString LookupController::pageHtmlForInset(int topInset) const
{
    if (topInset < 0)
        return m_html;
    // The page template uses ".page{padding:<top>px 28px <bottom>px 28px;}".
    // Rewrite the top value so the scan popup does not need a JS race-prone
    // padding override after load.
    static const QRegularExpression re(
        QStringLiteral("padding:(\\d+)px 28px (\\d+)px 28px"));
    QString html = m_html;
    html.replace(re, QStringLiteral("padding:%1px 28px %2px 28px")
                        .arg(topInset)
                        .arg(QStringLiteral("\2")));
    return html;
}

void LookupController::buildPage()
{
    if (m_mode == 2) {
        buildTranslationPage();
        return;
    }
    if (m_queryKind == 3) {
        buildSemanticPage();
        return;
    }
    if (m_queryKind != 0) {
        buildHeadwordQueryPage();
        return;
    }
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
    m_html = ArticleHtml::buildPage(m_currentWord, sections, dark, hint, m_topInset,
                                    m_bottomInset);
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
    if (m_currentWord.isEmpty() || !m_library) {
        m_ftsQuery.clear();
        m_ftsResults.clear();
        renderFullTextResults(QString());
        return;
    }
    if (m_ftsQuery != m_currentWord) {
        // New query: show the placeholder synchronously, then scan.
        m_ftsQuery = m_currentWord;
        m_ftsResults.clear();
        m_sectionNames.clear();
        const bool dark = m_theme ? m_theme->dark() : false;
        const QString hint = m_library->ftsReadyCount() == 0
            ? QStringLiteral("尚未建立全文索引。打开 设置 → 词典库 → 全文索引，"
                             "点「建立全文索引」后即可跨词典全文检索。")
            : QStringLiteral("正在检索已建立索引的词典…");
        m_html = ArticleHtml::buildPage(m_currentWord, {}, dark, hint, m_topInset,
                                        m_bottomInset);
        emit pageHtmlChanged();
        const QString word = m_currentWord;
        QTimer::singleShot(20, this, [this, word] {
            if (word == m_currentWord)
                runFullTextSearch(word);
        });
        return;
    }
    renderFullTextResults(m_currentWord);
}

void LookupController::runFullTextSearch(const QString &word)
{
    if (!m_library) {
        m_ftsResults.clear();
        renderFullTextResults(word);
        return;
    }
    m_ftsResults = m_library->fullTextSearch(word, 100);
    if (word == m_currentWord)
        renderFullTextResults(word);
}

void LookupController::renderFullTextResults(const QString &word)
{
    m_sectionNames.clear();
    QVector<ArticleSection> sections;
    const QVariantList &groups = m_ftsResults;

    // Interleave the per-dictionary (already Xapian-ranked) lists so the top
    // cross-dictionary matches come first.
    QStringList ranked;
    int maxLen = 0;
    for (const QVariant &item : groups) {
        const QStringList words = item.toMap().value(QStringLiteral("words")).toStringList();
        maxLen = qMax(maxLen, words.size());
    }
    QSet<QString> seen;
    for (int i = 0; i < maxLen; ++i) {
        for (const QVariant &item : groups) {
            const QStringList words =
                item.toMap().value(QStringLiteral("words")).toStringList();
            if (i >= words.size())
                continue;
            const QString word = words.at(i);
            if (seen.contains(word))
                continue;
            seen.insert(word);
            ranked.append(word);
            if (ranked.size() >= 12)
                break;
        }
        if (ranked.size() >= 12)
            break;
    }
    if (!ranked.isEmpty()) {
        QVariantMap best;
        best.insert(QStringLiteral("dict"), QStringLiteral("最佳匹配（跨词典）"));
        best.insert(QStringLiteral("colorKey"), QStringLiteral("accent"));
        best.insert(QStringLiteral("words"), ranked);
        QVariantList bestGroups;
        bestGroups.append(best);
        sections = chipsSections(bestGroups);
    }
    const QVector<ArticleSection> perDict = chipsSections(groups);
    sections += perDict;
    for (const auto &section : sections)
        m_sectionNames.append(section.dictName);

    const bool dark = m_theme ? m_theme->dark() : false;
    QString hint;
    if (word.isEmpty()) {
        hint = QStringLiteral("输入要全文检索的词，按 Enter 搜索。");
    } else if (m_library && m_library->ftsReadyCount() == 0) {
        hint = QStringLiteral("尚未建立全文索引。打开 设置 → 词典库 → 全文索引，"
                              "点「建立全文索引」后即可跨词典全文检索。");
    } else if (sections.isEmpty()) {
        hint = QStringLiteral("已建立索引的词典中没有命中；试试其他关键词，"
                              "或为更多词典建立全文索引。");
    }
    m_html = ArticleHtml::buildPage(word, sections, dark, hint, m_topInset, m_bottomInset);
    emit pageHtmlChanged();
}

void LookupController::buildSemanticPage()
{
    m_sectionNames.clear();
    const bool dark = m_theme ? m_theme->dark() : false;
    const QString query = m_headwordQuery.trimmed();
    QVector<ArticleSection> sections;
    QString hint;
    if (query.isEmpty()) {
        hint = QStringLiteral("语义搜索：输入 sem:<一句话或一个词>，例如 sem:心情很好、sem:walk slowly。"
                              "需先在 设置 → 语义 中安装/配置模型并建立索引。");
    } else if (!m_semantic) {
        hint = QStringLiteral("语义搜索模块未初始化。");
    } else {
        const QStringList words = m_semantic->search(query, 30);
        if (words.isEmpty()) {
            hint = QStringLiteral("语义搜索无结果或不可用：%1").arg(m_semantic->statusText());
        } else {
            QVariantMap group;
            group.insert(QStringLiteral("dict"), QStringLiteral("语义相关词"));
            group.insert(QStringLiteral("colorKey"), QStringLiteral("accent"));
            group.insert(QStringLiteral("words"), words);
            QVariantList groups;
            groups.append(group);
            sections = chipsSections(groups);
        }
    }
    for (const auto &section : sections)
        m_sectionNames.append(section.dictName);
    m_html = ArticleHtml::buildPage(m_currentWord, sections, dark, hint, m_topInset,
                                    m_bottomInset);
    emit pageHtmlChanged();
}

QVector<ArticleSection> LookupController::chipsSections(const QVariantList &groups,
                                                        const QString &scheme) const
{
    QVector<ArticleSection> sections;
    for (const QVariant &item : groups) {
        const QVariantMap group = item.toMap();
        const QStringList words = group.value(QStringLiteral("words")).toStringList();
        ArticleSection section;
        section.dictName = group.value(QStringLiteral("dict")).toString();
        section.colorKey = group.value(QStringLiteral("colorKey")).toString();
        section.tag = QStringLiteral("%1 条").arg(words.size());
        QString html = QStringLiteral("<div class=\"fts-list\">");
        for (const QString &word : words) {
            const QString href = scheme + QStringLiteral("://%1")
                                     .arg(QString::fromLatin1(QUrl::toPercentEncoding(word)));
            html += QStringLiteral("<a class=\"fts-word\" href=\"%1\">%2</a>")
                        .arg(href.toHtmlEscaped(), word.toHtmlEscaped());
        }
        html += QStringLiteral("</div>");
        section.html = ArticleHtml::rewriteCustomLinks(html);
        sections.append(section);
    }
    return sections;
}

void LookupController::buildHeadwordQueryPage()
{
    m_sectionNames.clear();
    const bool dark = m_theme ? m_theme->dark() : false;
    const QString query = m_headwordQuery.trimmed();
    QVector<ArticleSection> sections;
    QString hint;

    const bool regexMode = (m_queryKind == 1);
    if (query.isEmpty()) {
        hint = regexMode
            ? QStringLiteral("正则查词：在搜索框输入 re:<表达式>，例如 re:^ab.* 或 re:.*ing$。")
            : QStringLiteral("模糊查词：在搜索框输入 ~<单词>，例如 ~aple（可纠正拼写错误）。");
    } else if (!m_library || !m_library->hasDicts()) {
        hint = QStringLiteral("尚未添加词典，无法查词。");
    } else if (regexMode) {
        const QRegularExpression re(query, QRegularExpression::CaseInsensitiveOption);
        if (!re.isValid()) {
            hint = QStringLiteral("正则表达式无效：%1").arg(re.errorString());
        } else {
            const QVariantList groups = m_library->regexSearch(query, 40);
            sections = chipsSections(groups);
            if (sections.isEmpty())
                hint = QStringLiteral("没有词条匹配该正则。示例：re:^ab.*、re:.*tion$、re:^[a-c].*");
        }
    } else {
        const QVariantList groups = m_library->fuzzySearch(query, 20);
        sections = chipsSections(groups);
        if (sections.isEmpty())
            hint = QStringLiteral("没有找到相近的词条；试试更短的词，或检查拼写。");
    }

    for (const auto &section : sections)
        m_sectionNames.append(section.dictName);
    m_html = ArticleHtml::buildPage(m_currentWord, sections, dark, hint, m_topInset,
                                    m_bottomInset);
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

// =====================================================================
// Translation view: per-token glosses assembled from the loaded
// dictionaries. This is an offline "逐词释义" (no machine translation):
// each token is looked up and the first dictionary hit is shown.
// =====================================================================

namespace {

// English tokens are taken verbatim; CJK runs are cut with forward maximum
// matching against the dictionaries (longest headword that actually exists),
// which is far better than slicing every two characters.
QStringList translationTokens(const QString &text, const DictLibrary *library)
{
    QStringList out;
    static const QRegularExpression re(
        QStringLiteral("[A-Za-z][A-Za-z'\\x{2019}\\-]*|[\\x{4e00}-\\x{9fff}]+"));
    auto it = re.globalMatch(text);
    while (it.hasNext() && out.size() < 40) {
        const QString run = it.next().captured(0);
        if (run.isEmpty())
            continue;
        const bool han = run.at(0).unicode() >= 0x4e00;
        if (!han) {
            if (!out.contains(run, Qt::CaseInsensitive))
                out.append(run);
            continue;
        }
        int i = 0;
        while (i < run.size() && out.size() < 40) {
            bool matched = false;
            const int maxLen = qMin(8, run.size() - i);
            for (int len = maxLen; len >= 1; --len) {
                const QString candidate = run.mid(i, len);
                if (library && library->containsWord(candidate)) {
                    if (!out.contains(candidate))
                        out.append(candidate);
                    i += len;
                    matched = true;
                    break;
                }
            }
            if (!matched) {
                const QString single = run.mid(i, 1);
                if (!out.contains(single))
                    out.append(single);
                ++i;
            }
        }
    }
    return out;
}

} // namespace

void LookupController::submitTranslation(const QString &text)
{
    const QString trimmed = text.trimmed();
    setTranslateText(trimmed);
    if (m_currentWord != trimmed) {
        m_currentWord = trimmed;
        emit currentWordChanged();
    }
    m_suggestions.clear();
    emit suggestionsChanged();
    buildTranslationPage();
    m_backStack.clear();
    m_forwardStack.clear();
    emit navigationChanged();
}

void LookupController::buildTranslationPage()
{
    m_sectionNames.clear();
    const bool dark = m_theme ? m_theme->dark() : false;

    if (m_translateText.trimmed().isEmpty()) {
        m_html = ArticleHtml::buildPage(QString(), {}, dark,
                                        QStringLiteral("在下方输入框粘贴单词或句子，点「翻译」查看逐词释义。"),
                                        m_topInset, m_bottomInset);
        emit pageHtmlChanged();
        return;
    }

    const QStringList tokens = translationTokens(m_translateText, m_library);
    QString table = QStringLiteral(
                        "<div class=\"xl\"><div class=\"xl-head\">原文 · %1 个词条</div>"
                        "<table class=\"xl-table\">")
                        .arg(tokens.size());
    int hits = 0;
    for (const QString &token : tokens) {
        const QVariantList glosses =
            m_library ? m_library->glossesFor(token, 1) : QVariantList();
        QString cell;
        if (glosses.isEmpty()) {
            cell = QStringLiteral("<span class=\"xl-miss\">未收录</span>");
        } else {
            const QVariantMap g = glosses.first().toMap();
            const QString dict = g.value(QStringLiteral("dict")).toString();
            const QString gloss = g.value(QStringLiteral("text")).toString();
            cell = QStringLiteral("<span class=\"xl-dict\">%1</span> %2")
                       .arg(dict.toHtmlEscaped(), gloss.toHtmlEscaped());
            ++hits;
        }
        table += QStringLiteral(
                     "<tr><td class=\"xl-token\"><a href=\"entry://%1\">%2</a></td>"
                     "<td class=\"xl-gloss\">%3</td></tr>")
                     .arg(QString::fromUtf8(QUrl::toPercentEncoding(token)),
                          token.toHtmlEscaped(), cell);
    }
    table += QStringLiteral("</table></div>");

    ArticleSection section;
    section.dictName = QStringLiteral("逐词释义");
    section.tag = QStringLiteral("%1 / %2 命中").arg(hits).arg(tokens.size());
    section.colorKey = QStringLiteral("accent");
    section.html = table;
    m_sectionNames.append(section.dictName);

    m_html = ArticleHtml::buildPage(m_translateText.simplified(), {section}, dark,
                                    QString(), m_topInset, m_bottomInset);
    emit pageHtmlChanged();
}