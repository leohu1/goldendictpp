#include "textutil.h"

#include <QVector>

namespace DictText {

QString fold(const QString &word)
{
    QString w = word;
    w.replace(QLatin1Char(0x00DF), QStringLiteral("ss")); // ß
    w.replace(QLatin1Char(0x00E6), QStringLiteral("ae")); // æ
    w.replace(QLatin1Char(0x0153), QStringLiteral("oe")); // œ
    const QString d = w.normalized(QString::NormalizationForm_KD);
    QString stripped;
    stripped.reserve(d.size());
    for (const QChar c : d) {
        if (c.category() != QChar::Mark_NonSpacing)
            stripped.append(c);
    }
    return stripped.toLower();
}

QString escape(const QString &text)
{
    QString out = text;
    out.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    out.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    out.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    return out;
}

int lowerBound(const QVector<QString> &keys, const QString &folded)
{
    int lo = 0, hi = keys.size();
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        if (fold(keys.at(mid)) < folded)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

} // namespace DictText
