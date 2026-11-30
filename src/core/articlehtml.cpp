#include "articlehtml.h"

#include <QRegularExpression>
#include <QUrl>

#include <QStringList>

namespace {

QString palette(bool dark)
{
    if (dark) {
        return QStringLiteral(
            "--window:#1c1c1e;--surface:#2c2c2e;--surface2:#3a3a3c;--sep:rgba(255,255,255,.12);"
            "--label:#f5f5f7;--label2:rgba(235,235,245,.62);--label3:rgba(235,235,245,.36);"
            "--accent:#0a84ff;--accent-soft:rgba(10,132,255,.18);--fill:rgba(120,120,128,.20);"
            "--fill-strong:rgba(120,120,128,.38);--accent:#0a84ff;--green:#30d158;--orange:#ff9f0a;"
            "--purple:#bf5af2;--red:#ff453a;--mark:rgba(255,214,10,.24);"
            "--head-grad:linear-gradient(180deg,rgba(255,255,255,.03),rgba(255,255,255,0));");
    }
    return QStringLiteral(
        "--window:#ffffff;--surface:#ffffff;--surface2:#f4f4f6;--sep:rgba(60,60,67,.14);"
        "--label:#1d1d1f;--label2:rgba(60,60,67,.62);--label3:rgba(60,60,67,.38);"
        "--accent:#007aff;--accent-soft:rgba(0,122,255,.10);--fill:rgba(120,120,128,.09);"
        "--fill-strong:rgba(120,120,128,.22);--accent:#007aff;--green:#34c759;--orange:#ff9500;"
        "--purple:#af52de;--red:#ff3b30;--mark:rgba(255,214,10,.30);"
        "--head-grad:linear-gradient(180deg,rgba(255,255,255,.55),rgba(255,255,255,0));");
}

QString colorVar(const QString &key)
{
    static const QStringList known = {QStringLiteral("accent"), QStringLiteral("green"),
                                      QStringLiteral("orange"), QStringLiteral("purple"),
                                      QStringLiteral("red")};
    return known.contains(key) ? key : QStringLiteral("accent");
}

QString baseCss(int topInset, int bottomInset)
{
    QString css = QStringLiteral(R"CSS(
html,body{margin:0;padding:0;background:transparent;}
body{font-family:"Segoe UI","SF Pro Text","PingFang SC","Microsoft YaHei UI",sans-serif;
     color:var(--label);-webkit-font-smoothing:antialiased;}
.page{padding:@TOP@px 28px @BOTTOM@px 28px;max-width:820px;margin:0 auto;}
/* ---- lookup variant note ---- */
.lookup-note{font-size:12px;color:var(--label3);margin:2px 0 10px}
.lookup-note a{color:var(--accent);text-decoration:none}
/* ---- translation view ---- */
.xl-head{font-size:12px;color:var(--label3);margin:2px 0 10px}
.xl-table{border-collapse:collapse;width:100%}
.xl-table td{padding:7px 8px;border-bottom:1px solid var(--sep);vertical-align:top}
.xl-token{width:150px;font-weight:600;font-size:15px}
.xl-token a{text-decoration:none;color:inherit}
.xl-gloss{font-size:13px;color:var(--label);line-height:1.55}
.xl-dict{display:inline-block;font-size:10px;color:var(--label3);margin-right:6px}
.xl-miss{color:var(--label3);font-size:12px}
.fts-list{display:flex;flex-wrap:wrap;gap:6px;padding:2px 0 6px;}
.fts-word{display:inline-block;padding:3px 10px;border-radius:8px;background:var(--fill);
          color:var(--label);font-size:13px;line-height:1.5;text-decoration:none;}
.fts-word:hover{background:var(--fill-strong);color:var(--accent);}
.card{background:var(--surface);border:1px solid var(--sep);border-radius:12px;
      margin-bottom:16px;overflow:hidden;}
.head{display:flex;align-items:center;gap:9px;padding:9px 14px;border-bottom:1px solid var(--sep);
      background:var(--head-grad);}
.dot{width:8px;height:8px;border-radius:50%;flex:none;}
.name{font-size:12.5px;font-weight:600;}
.tag{font-size:10.5px;color:var(--label2);background:var(--fill);border-radius:5px;padding:2px 6px;}
.hit{font-size:10.5px;color:var(--label3);}
.body{padding:14px 18px 16px;font-size:15px;line-height:1.62;}
.hw{font-size:30px;font-weight:700;letter-spacing:-.02em;margin:0 0 2px 0;line-height:1.15;}
.hw-row{display:flex;align-items:baseline;gap:10px;flex-wrap:wrap;margin-bottom:6px;}
.ipa{font-family:Consolas,"SF Mono",monospace;font-size:13.5px;color:var(--label2);}
.pos{font-size:11px;font-weight:600;color:var(--accent);background:var(--accent-soft);
     border-radius:5px;padding:2px 7px;}
.sense{display:flex;gap:10px;margin-top:12px;}
.num{flex:none;width:19px;height:19px;border-radius:6px;background:var(--accent-soft);
     color:var(--accent);font-size:11px;font-weight:700;text-align:center;line-height:19px;margin-top:2px;}
.sense p{margin:0;font-size:15px;}
.sub{color:var(--label2);font-size:13.5px;margin:2px 0 0 0;}
.ex{margin:8px 0 0 28px;padding-left:11px;border-left:2px solid var(--fill-strong);
    font-size:13.5px;font-style:italic;color:var(--label2);}
.ex .cn{font-style:normal;display:block;}
.pill{display:inline-block;font-size:12px;padding:3px 9px;border-radius:999px;
      background:var(--fill);color:var(--label2);margin:2px 5px 2px 0;}
.note{margin-top:14px;padding:10px 12px;border-radius:9px;background:var(--surface2);
      font-size:12.5px;line-height:1.6;color:var(--label2);}
.note b{color:var(--label);}
.empty{padding:56px 24px;text-align:center;}
.empty-title{font-size:20px;font-weight:600;color:var(--label);}
.empty-hint{margin-top:10px;font-size:13px;color:var(--label2);line-height:1.65;}
mark{background:var(--mark);color:inherit;border-radius:3px;padding:0 2px;font-style:normal;}
a{color:var(--accent);text-decoration:none;}
img{max-width:100%;height:auto;}
blockquote.gd-ex{margin:8px 0 8px 0;padding-left:12px;border-left:2px solid var(--fill-strong);
                 color:var(--label2);}
.u{font-size:13px;}
::-webkit-scrollbar{width:11px;}
::-webkit-scrollbar-thumb{background:var(--fill-strong);border-radius:8px;
                          border:3px solid transparent;background-clip:content-box;}
::-webkit-scrollbar-track{background:transparent;}
)CSS");

    // Placeholders are textual on purpose: the CSS contains literal "%" signs
    // (e.g. max-width:100%), so QString::arg would be fragile here.
    css.replace(QStringLiteral("@TOP@"), QString::number(topInset));
    css.replace(QStringLiteral("@BOTTOM@"), QString::number(bottomInset));
    return css;
}

// Dictionary bodies are arbitrary vendor HTML: unclosed <div>/<span> let a
// card's border "leak" into the following cards, and some dictionaries append
// stray closing tags that would close our own wrappers. Normalise the balance.
QString balanceTags(const QString &html)
{
    static const QRegularExpression tokenRe(QStringLiteral("<\\s*/?\\s*(div|span)\\b[^>]*>"),
                                            QRegularExpression::CaseInsensitiveOption);
    int div = 0;
    int span = 0;
    QString out;
    out.reserve(html.size() + 64);

    qsizetype last = 0;
    auto it = tokenRe.globalMatch(html);
    while (it.hasNext()) {
        const auto m = it.next();
        out += html.mid(last, m.capturedStart() - last);
        last = m.capturedEnd();
        const QString tag = m.captured(1).toLower();
        const bool closing = m.captured(0).trimmed().startsWith(QLatin1String("</"));
        int &counter = (tag == QLatin1String("div")) ? div : span;
        if (closing) {
            if (counter == 0)
                continue; // would escape our wrapper: drop it
            --counter;
            out += m.captured(0);
        } else {
            ++counter;
            out += m.captured(0);
        }
    }
    out += html.mid(last);
    out += QStringLiteral("</span>").repeated(span);
    out += QStringLiteral("</div>").repeated(div);
    return out;
}

QString sectionHtml(const ArticleSection &section)
{
    QString head = QStringLiteral(
                       "<div class=\"head\"><span class=\"dot\" style=\"background:var(--%1)\"></span>"
                       "<span class=\"name\">%2</span>")
                       .arg(colorVar(section.colorKey), section.dictName.toHtmlEscaped());
    if (!section.tag.isEmpty())
        head += QStringLiteral("<span class=\"tag\">%1</span>").arg(section.tag.toHtmlEscaped());
    if (!section.audioUrl.isEmpty()) {
        // Real pill button: the bare emoji was too small a hit target and did not
        // look clickable at all.
        head += QStringLiteral(
                    "<a class=\"spk\" href=\"%1\" title=\"%2\" "
                    "style=\"margin-left:10px;padding:3px 10px;border-radius:11px;"
                    "border:1px solid var(--sep);text-decoration:none;font-size:12px;"
                    "display:inline-block;line-height:16px;color:var(--accent)\">"
                    "&#9654;&nbsp;%3</a>")
                    .arg(section.audioUrl.toHtmlEscaped(),
                         QStringLiteral("播放发音").toHtmlEscaped(),
                         QStringLiteral("发音").toHtmlEscaped());
    }
    head += QStringLiteral("</div>");
    return QStringLiteral("<section class=\"card\">%1<div class=\"body\">%2</div></section>")
        .arg(head, balanceTags(section.html));
}

} // namespace

namespace ArticleHtml {

QString rewriteCustomLinks(const QString &html)
{
    static const QRegularExpression re(
        QStringLiteral("href\\s*=\\s*([\"'])([a-zA-Z][a-zA-Z0-9+.\\-]*:[^\"']*)\\1"),
        QRegularExpression::CaseInsensitiveOption);
    static const QStringList keep = {
        QStringLiteral("http"), QStringLiteral("https"), QStringLiteral("mailto"),
        QStringLiteral("tel"), QStringLiteral("javascript"), QStringLiteral("file"),
        QStringLiteral("data"), QStringLiteral("about"), QStringLiteral("blob")};
    QString out;
    out.reserve(html.size() + 128);
    int last = 0;
    auto it = re.globalMatch(html);
    while (it.hasNext()) {
        const auto match = it.next();
        const QString url = match.captured(2);
        const QString scheme = url.left(url.indexOf(QLatin1Char(':'))).toLower();
        if (keep.contains(scheme))
            continue;
        const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(url));
        out += html.mid(last, match.capturedStart() - last);
        out += QStringLiteral("href=\"https://aqua.invalid/link?u=%1\"").arg(encoded);
        last = match.capturedEnd();
    }
    if (last == 0)
        return html;
    out += html.mid(last);
    return out;
}

QString buildPage(const QString &word, const QVector<ArticleSection> &sections, bool dark,
                  const QString &emptyHint, int topInset, int bottomInset)
{
    QString body;
    if (sections.isEmpty()) {
        const QString title = word.isEmpty()
            ? QStringLiteral("输入单词开始查询")
            : QStringLiteral("未找到「%1」").arg(word.toHtmlEscaped());
        body = QStringLiteral(
                   "<section class=\"card\"><div class=\"empty\">"
                   "<div class=\"empty-title\">%1</div>"
                   "<div class=\"empty-hint\">%2</div>"
                   "</div></section>")
                   .arg(title, emptyHint.toHtmlEscaped());
    } else {
        for (const auto &s : sections)
            body += sectionHtml(s);
    }

    return QStringLiteral("<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
                          "<style>:root{%1}%2</style></head><body>"
                          "<div class=\"page\">%3</div></body></html>")
        .arg(palette(dark), baseCss(topInset, bottomInset), body);
}

} // namespace ArticleHtml