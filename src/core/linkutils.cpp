#include "linkutils.h"

#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

namespace LinkUtils {
QVariantMap LinkUtils::resolve(const QString &url)
{
    QVariantMap result;
    result.insert(QStringLiteral("action"), QStringLiteral("ignore"));
    result.insert(QStringLiteral("url"), url);

    const QString raw = url.trimmed();
    if (raw.isEmpty())
        return result;

    // In-page anchor: let the WebEngine view scroll itself.
    if (raw.startsWith(QLatin1Char('#'))) {
        result.insert(QStringLiteral("action"), QStringLiteral("anchor"));
        result.insert(QStringLiteral("anchor"), raw.mid(1));
        return result;
    }

    // Decode the standard "scheme://authority/path?query" shape.
    const QUrl parsed(raw, QUrl::StrictMode);
    const QString scheme = parsed.scheme().toLower();
    const QString host = parsed.host().toLower();
    const QUrlQuery query(parsed);

    auto setWord = [&result](const QString &word) {
        QString trimmed = word.trimmed();
        // Registered schemes are normalized as entry://word/ (trailing slash).
        while (trimmed.endsWith(QLatin1Char('/')))
            trimmed.chop(1);
        result.insert(QStringLiteral("word"), trimmed);
        result.insert(QStringLiteral("action"),
                      trimmed.isEmpty() ? QStringLiteral("ignore") : QStringLiteral("word"));
    };

    if (scheme == QLatin1String("gdlookup")) {
        // gdlookup://localhost/<word>?gdanchor=<anchor>
        QString path = parsed.path(QUrl::FullyDecoded);
        while (path.startsWith(QLatin1Char('/')))
            path.remove(0, 1);
        if (host == QLatin1String("localhost") || host.isEmpty()) {
            // path already carries the word
        } else {
            path = host + QLatin1Char('/') + path;
        }
        const QString anchor = query.queryItemValue(QStringLiteral("gdanchor"), QUrl::FullyDecoded);
        if (!anchor.isEmpty())
            result.insert(QStringLiteral("anchor"), anchor);
        // goldendict-ng wraps MDict cross links: gdlookup://localhost/entry://Word
        static const QStringList nestedPrefixes = {QStringLiteral("entry://"),
                                                   QStringLiteral("bword://"),
                                                   QStringLiteral("mdict://"),
                                                   QStringLiteral("gdlookup://")};
        bool stripped = true;
        while (stripped) {
            stripped = false;
            for (const QString &prefix : nestedPrefixes) {
                if (path.startsWith(prefix, Qt::CaseInsensitive)) {
                    path = path.mid(prefix.size());
                    stripped = true;
                }
            }
        }
        path = QUrl::fromPercentEncoding(path.toUtf8());
        int hash = path.indexOf(QLatin1Char('#'));
        if (hash >= 0) {
            if (!anchor.isEmpty())
                result.insert(QStringLiteral("anchor"), path.mid(hash + 1));
            path = path.left(hash);
        }
        setWord(path);
        return result;
    }
    if (scheme == QLatin1String("entry") || scheme == QLatin1String("mdict")
        || scheme == QLatin1String("bword")) {
        // entry://word#anchor  /  entry://#anchor (same page)
        QString rest = raw.mid(raw.indexOf(QLatin1String("://")) + 3);
        QString anchor;
        const int hash = rest.indexOf(QLatin1Char('#'));
        if (hash >= 0) {
            anchor = rest.mid(hash + 1);
            rest = rest.left(hash);
        }
        if (!anchor.isEmpty())
            result.insert(QStringLiteral("anchor"), anchor);
        rest = QUrl::fromPercentEncoding(rest.toUtf8());
        if (rest.trimmed().isEmpty()) {
            result.insert(QStringLiteral("action"), QStringLiteral("anchor"));
            return result;
        }
        setWord(rest);
        return result;
    }
    if (scheme == QLatin1String("d") || scheme == QLatin1String("x")
        || scheme == QLatin1String("xi") || scheme == QLatin1String("v")) {
        // Oxford/LEAD-style internal link: <scheme>:<headword>
        QString word = raw.mid(raw.indexOf(QLatin1Char(':')) + 1);
        const int hash = word.indexOf(QLatin1Char('#'));
        if (hash >= 0) {
            result.insert(QStringLiteral("anchor"), word.mid(hash + 1));
            word = word.left(hash);
        }
        setWord(QUrl::fromPercentEncoding(word.toUtf8()));
        return result;
    }
    if (scheme == QLatin1String("help") || scheme == QLatin1String("helpg")
        || scheme == QLatin1String("helpp") || scheme == QLatin1String("addexample")
        || scheme == QLatin1String("addid")) {
        result.insert(QStringLiteral("action"), QStringLiteral("block"));
        return result;
    }
    if (scheme == QLatin1String("http") || scheme == QLatin1String("https")) {
        result.insert(QStringLiteral("action"), QStringLiteral("external"));
        return result;
    }
    if (scheme == QLatin1String("mailto") || scheme == QLatin1String("tel")
        || scheme == QLatin1String("javascript")) {
        result.insert(QStringLiteral("action"), QStringLiteral("block"));
        return result;
    }
    if (scheme == QLatin1String("sound") || scheme == QLatin1String("snd")
        || scheme == QLatin1String("gdau") || scheme == QLatin1String("audio")) {
        result.insert(QStringLiteral("action"), QStringLiteral("audio"));
        return result;
    }
    if (scheme == QLatin1String("bres") || scheme == QLatin1String("gico")
        || scheme == QLatin1String("gdvideo") || scheme == QLatin1String("qrcx")
        || scheme == QLatin1String("gdprg") || scheme == QLatin1String("gdtts")) {
        // Resources: already inlined while the page was built.
        result.insert(QStringLiteral("action"), QStringLiteral("block"));
        return result;
    }
    if (scheme == QLatin1String("file") || scheme == QLatin1String("about")
        || scheme == QLatin1String("data") || scheme == QLatin1String("blob")
        || scheme == QLatin1String("chrome-error") || scheme == QLatin1String("qrc")) {
        // The article document itself is loaded from file:///<empty>; never block it.
        return result;
    }
    if (!scheme.isEmpty()) {
        // Unknown custom scheme: never navigate to it.
        result.insert(QStringLiteral("action"), QStringLiteral("block"));
        return result;
    }

    // Relative links resolve against our file:/// base URL.
    QString target = parsed.path(QUrl::FullyDecoded);
    while (target.startsWith(QLatin1Char('/')))
        target.remove(0, 1);
    if (target.isEmpty())
        return result;
    static const QRegularExpression resourceRe(
        QStringLiteral("\\.(png|jpe?g|gif|webp|svg|bmp|ico|css|js|woff2?|ttf|mp3|wav|ogg|m4a)$"),
        QRegularExpression::CaseInsensitiveOption);
    if (resourceRe.match(target).hasMatch())
        return result;
    if (target.startsWith(QLatin1String("entry/")))
        target = target.mid(6);
    setWord(target);
    return result;
}
} // namespace LinkUtils
