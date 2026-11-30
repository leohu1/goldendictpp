#include "xdxf.h"

#include <QFile>
#include <QFileInfo>
#include <QXmlStreamReader>

#include <algorithm>

#include "dict/textutil.h"

bool XdxfDict::open(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法打开 XDXF 文件");
        return false;
    }

    QXmlStreamReader xml(&file);
    QString key;
    QString body;
    int defDepth = 0;
    QStringList tagStack;

    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.hasError())
            break;
        switch (xml.tokenType()) {
        case QXmlStreamReader::StartElement: {
            const QString name = xml.name().toString();
            if (name == QLatin1String("k") && body.isEmpty()) {
                key = xml.readElementText();
            } else if (name == QLatin1String("def")) {
                defDepth = 1;
            } else if (name == QLatin1String("xdxf") || name == QLatin1String("ar")) {
                if (name == QLatin1String("ar")) {
                    key.clear();
                    body.clear();
                }
            } else if (defDepth > 0) {
                ++defDepth;
                if (name == QLatin1String("b") || name == QLatin1String("i")
                    || name == QLatin1String("u") || name == QLatin1String("sub")
                    || name == QLatin1String("sup")) {
                    tagStack << name;
                    body += QLatin1Char('<') + name + QLatin1Char('>');
                } else if (name == QLatin1String("tr") || name == QLatin1String("kref")) {
                    tagStack << QStringLiteral("i");
                    body += QStringLiteral("<i>");
                } else if (name == QLatin1String("ex")) {
                    tagStack << QStringLiteral("div");
                    body += QStringLiteral("<div class=\"gd-ex\">");
                } else if (name == QLatin1String("p")) {
                    tagStack << QStringLiteral("p");
                    body += QStringLiteral("<p>");
                } else if (name == QLatin1String("c")) {
                    const QString color = xml.attributes().value(QLatin1String("c")).toString();
                    tagStack << QStringLiteral("span");
                    body += QStringLiteral("<span style=\"color:%1\">")
                                .arg(color.isEmpty() ? QStringLiteral("inherit") : color);
                } else if (name == QLatin1String("br")) {
                    body += QStringLiteral("<br>");
                }
            }
            break;
        }
        case QXmlStreamReader::EndElement: {
            const QString name = xml.name().toString();
            if (name == QLatin1String("def")) {
                defDepth = 0;
            } else if (defDepth > 0) {
                --defDepth;
                if (!tagStack.isEmpty()) {
                    const QString tag = tagStack.takeLast();
                    body += QStringLiteral("</%1>").arg(tag);
                }
            } else if (name == QLatin1String("ar")) {
                if (!key.trimmed().isEmpty()) {
                    m_entries.append({key.trimmed(),
                                      QStringLiteral("<div class=\"gd-plain\">%1</div>")
                                          .arg(body)});
                }
                key.clear();
                body.clear();
                tagStack.clear();
            }
            break;
        }
        case QXmlStreamReader::Characters:
            if (defDepth > 0)
                body += DictText::escape(xml.text().toString());
            break;
        default:
            break;
        }
    }

    if (m_entries.isEmpty()) {
        if (error)
            *error = xml.hasError()
                ? QStringLiteral("XDXF 解析错误：%1").arg(xml.errorString())
                : QStringLiteral("XDXF 中未解析到词条");
        return false;
    }

    m_name = QFileInfo(path).completeBaseName();
    std::sort(m_entries.begin(), m_entries.end(), [](const Entry &a, const Entry &b) {
        return DictText::fold(a.key) < DictText::fold(b.key);
    });
    return true;
}

QVector<QPair<QString, QString>> XdxfDict::lookup(const QString &word, int maxHits) const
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

QStringList XdxfDict::suggestions(const QString &prefix, int max) const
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
