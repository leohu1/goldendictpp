#include "dsl.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringConverter>

#include <algorithm>

#include "dict/textutil.h"

namespace {

QString dslBodyToHtml(const QStringList &lines)
{
    QStringList out;
    for (const QString &rawLine : lines) {
        QString line = rawLine.trimmed();
        // [trn], [m1], [ex], [*] … are structural, drop the ones we cannot render.
        static const QRegularExpression tagRe(
            QStringLiteral("\\[(/?)(b|i|u|sub|sup|trn|ex|m\\d+|ref|url|s|p|com|!trs|!\\w*|c[^\\]]*)\\]"));
        line.replace(QRegularExpression(QStringLiteral("\\[b\\]")), QStringLiteral("<b>"));
        line.replace(QRegularExpression(QStringLiteral("\\[/b\\]")), QStringLiteral("</b>"));
        line.replace(QRegularExpression(QStringLiteral("\\[i\\]")), QStringLiteral("<i>"));
        line.replace(QRegularExpression(QStringLiteral("\\[/i\\]")), QStringLiteral("</i>"));
        line.replace(QRegularExpression(QStringLiteral("\\[u\\]")), QStringLiteral("<u>"));
        line.replace(QRegularExpression(QStringLiteral("\\[/u\\]")), QStringLiteral("</u>"));
        line.replace(QRegularExpression(QStringLiteral("\\[c\\s+([^\\]]+)\\]")),
                     QStringLiteral("<span style=\"color:\\1\">"));
        line.replace(QRegularExpression(QStringLiteral("\\[/c\\]")), QStringLiteral("</span>"));
        // remaining known/unknown tags: strip
        line.remove(tagRe);
        // [[double bracket]] links become bold text
        line.replace(QRegularExpression(QStringLiteral("\\[\\[([^\\]|]+)(?:\\|[^\\]]*)?\\]\\]")),
                     QStringLiteral("<b>\\1</b>"));
        // {inline comments} in headwords/bodies
        line.remove(QRegularExpression(QStringLiteral("\\{[^}]*\\}")));
        if (line.isEmpty()) {
            out << QStringLiteral("<br>");
            continue;
        }
        // escape what is not one of our tags: escape "<" that does not start a tag
        QString escaped;
        escaped.reserve(line.size());
        for (qsizetype i = 0; i < line.size(); ++i) {
            const QChar c = line.at(i);
            if (c == QLatin1Char('<')) {
                if (line.mid(i).startsWith(QLatin1String("<b>"))
                    || line.mid(i).startsWith(QLatin1String("<i>"))
                    || line.mid(i).startsWith(QLatin1String("<u>"))
                    || line.mid(i).startsWith(QLatin1String("</b>"))
                    || line.mid(i).startsWith(QLatin1String("</i>"))
                    || line.mid(i).startsWith(QLatin1String("</u>"))
                    || line.mid(i).startsWith(QLatin1String("<span "))
                    || line.mid(i).startsWith(QLatin1String("</span>"))
                    || line.mid(i).startsWith(QLatin1String("<br>"))) {
                    const qsizetype close = line.indexOf(QLatin1Char('>'), i);
                    escaped += line.mid(i, close - i + 1);
                    i = close;
                    continue;
                }
                escaped += QLatin1String("&lt;");
            } else if (c == QLatin1Char('&')) {
                escaped += QLatin1String("&amp;");
            } else {
                escaped += c;
            }
        }
        out << escaped;
    }
    QString html = out.join(QString());
    html.replace(QRegularExpression(QStringLiteral("(?:<br>)+")), QStringLiteral("<br>"));
    return QStringLiteral("<div class=\"gd-plain\">%1</div>")
        .arg(html.remove(QRegularExpression(QStringLiteral("^(?:<br>)+|(?:<br>)+$"))));
}

} // namespace

bool DslDict::open(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法打开 DSL 文件");
        return false;
    }
    const QByteArray raw = file.readAll();
    QString text;
    if (raw.size() > 1 && uchar(raw.at(0)) == 0xFF && uchar(raw.at(1)) == 0xFE) {
        const QString decoded = QStringDecoder(QStringConverter::Utf16LE)(raw.mid(2));
        text = decoded;
    } else {
        const QString decoded = QStringDecoder(QStringConverter::Utf8)(raw);
        text = decoded;
        if (text.startsWith(QChar(0xFEFF)))
            text.remove(0, 1);
    }
    if (text.isEmpty()) {
        if (error)
            *error = QStringLiteral("DSL 文件为空或编码无法识别");
        return false;
    }

    m_name = QFileInfo(path).completeBaseName();
    QStringList lines = text.split(QLatin1Char('\n'));
    for (QString &line : lines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
    }

    QString currentKey;
    QStringList currentBody;
    auto flush = [&] {
        if (currentKey.isEmpty())
            return;
        m_entries.append({currentKey, dslBodyToHtml(currentBody)});
        currentKey.clear();
        currentBody.clear();
    };

    for (const QString &line : lines) {
        if (line.startsWith(QLatin1String("#NAME"))) {
            m_name = line.mid(5).trimmed().remove(QLatin1Char('"'));
            continue;
        }
        if (line.startsWith(QLatin1String("#INFO")) || line.startsWith(QLatin1String("#DESCRIPTION"))) {
            const QString info = line.mid(line.indexOf(QLatin1Char('=')) + 1).trimmed();
            if (!info.isEmpty())
                m_description = info;
            continue;
        }
        if (line.startsWith(QLatin1Char('#')))
            continue;
        if (line.isEmpty()) {
            flush();
            continue;
        }
        if (line.startsWith(QLatin1Char('\t')) || line.startsWith(QLatin1Char(' '))) {
            if (!currentKey.isEmpty())
                currentBody << line;
            continue;
        }
        // a new headword line
        flush();
        currentKey = line.trimmed();
        currentKey.remove(QRegularExpression(QStringLiteral("\\{[^}]*\\}")));
    }
    flush();

    if (m_entries.isEmpty()) {
        if (error)
            *error = QStringLiteral("DSL 中未解析到词条");
        return false;
    }
    std::sort(m_entries.begin(), m_entries.end(), [](const Entry &a, const Entry &b) {
        return DictText::fold(a.key) < DictText::fold(b.key);
    });
    return true;
}

QVector<QPair<QString, QString>> DslDict::lookup(const QString &word, int maxHits) const
{
    QVector<QPair<QString, QString>> out;
    if (word.isEmpty() || m_entries.isEmpty())
        return out;
    QVector<QString> keys;
    keys.reserve(m_entries.size());
    for (const auto &e : m_entries)
        keys.append(e.key);
    const QString folded = DictText::fold(word);
    int i = DictText::lowerBound(keys, folded);
    for (; i < m_entries.size() && out.size() < maxHits; ++i) {
        if (DictText::fold(m_entries.at(i).key) != folded)
            break;
        out.append({m_entries.at(i).key, m_entries.at(i).html});
    }
    return out;
}

QStringList DslDict::suggestions(const QString &prefix, int max) const
{
    QStringList out;
    if (prefix.isEmpty())
        return out;
    QVector<QString> keys;
    for (const auto &e : m_entries)
        keys.append(e.key);
    const QString f = DictText::fold(prefix);
    for (int i = DictText::lowerBound(keys, f); i < m_entries.size() && out.size() < max; ++i) {
        if (!DictText::fold(m_entries.at(i).key).startsWith(f))
            break;
        if (!out.contains(m_entries.at(i).key))
            out.append(m_entries.at(i).key);
    }
    return out;
}
