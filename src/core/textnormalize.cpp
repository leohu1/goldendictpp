#include "textnormalize.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>

#if __has_include(<opencc/opencc.h>)
#include <opencc/opencc.h>
#define AQUA_HAVE_OPENCC 1
#else
#define AQUA_HAVE_OPENCC 0
#endif

namespace {

#if AQUA_HAVE_OPENCC

// OpenCC converters are created once and reused; lookups happen on the UI thread.
struct Converters
{
    opencc_t simpToTrad = nullptr;
    opencc_t tradToSimp = nullptr;

    Converters()
    {
        const QString dir = QCoreApplication::applicationDirPath() + QStringLiteral("/opencc");
        const auto open = [](const QString &name) -> opencc_t {
            const QByteArray path =
                QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/opencc"))
                    .filePath(name)
                    .toUtf8();
            if (!QFileInfo::exists(QString::fromUtf8(path)))
                return nullptr;
            return opencc_open(path.constData());
        };
        Q_UNUSED(dir);
        simpToTrad = open(QStringLiteral("s2t.json"));
        tradToSimp = open(QStringLiteral("t2s.json"));
        if (!simpToTrad)
            fprintf(stderr, "[opencc] s2t.json not found next to the executable\n");
        if (!tradToSimp)
            fprintf(stderr, "[opencc] t2s.json not found next to the executable\n");
    }

    ~Converters()
    {
        if (simpToTrad)
            opencc_close(simpToTrad);
        if (tradToSimp)
            opencc_close(tradToSimp);
    }

    QString convert(opencc_t cc, const QString &text) const
    {
        if (!cc || text.isEmpty())
            return QString();
        const QByteArray in = text.toUtf8();
        char *out = opencc_convert_utf8(cc, in.constData(), size_t(-1));
        if (!out)
            return QString();
        const QString converted = QString::fromUtf8(out);
        opencc_convert_utf8_free(out);
        return converted;
    }
};

Converters &converters()
{
    static Converters instance;
    return instance;
}
#else
struct Converters
{
    QString convert(void *, const QString &) const { return QString(); }
};
Converters &converters()
{
    static Converters instance;
    return instance;
}
#endif

QStringList appendUnique(QStringList &out, const QString &value, int max)
{
    if (out.size() >= max)
        return out;
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty())
        return out;
    for (const QString &existing : out) {
        if (existing.compare(trimmed, Qt::CaseInsensitive) == 0)
            return out;
    }
    out.append(trimmed);
    return out;
}

// Compact irregular plurals/inflections worth hard-coding.
const QHash<QString, QString> &irregularLemmas()
{
    static const QHash<QString, QString> table = {
        {QStringLiteral("went"), QStringLiteral("go")},
        {QStringLiteral("gone"), QStringLiteral("go")},
        {QStringLiteral("children"), QStringLiteral("child")},
        {QStringLiteral("men"), QStringLiteral("man")},
        {QStringLiteral("women"), QStringLiteral("woman")},
        {QStringLiteral("mice"), QStringLiteral("mouse")},
        {QStringLiteral("geese"), QStringLiteral("goose")},
        {QStringLiteral("teeth"), QStringLiteral("tooth")},
        {QStringLiteral("feet"), QStringLiteral("foot")},
        {QStringLiteral("better"), QStringLiteral("good")},
        {QStringLiteral("best"), QStringLiteral("good")},
        {QStringLiteral("worse"), QStringLiteral("bad")},
        {QStringLiteral("worst"), QStringLiteral("bad")},
        {QStringLiteral("ran"), QStringLiteral("run")},
        {QStringLiteral("ate"), QStringLiteral("eat")},
        {QStringLiteral("written"), QStringLiteral("write")},
        {QStringLiteral("wrote"), QStringLiteral("write")},
        {QStringLiteral("began"), QStringLiteral("begin")},
        {QStringLiteral("begun"), QStringLiteral("begin")},
        {QStringLiteral("bought"), QStringLiteral("buy")},
        {QStringLiteral("brought"), QStringLiteral("bring")},
        {QStringLiteral("thought"), QStringLiteral("think")},
        {QStringLiteral("taught"), QStringLiteral("teach")},
        {QStringLiteral("caught"), QStringLiteral("catch")},
        {QStringLiteral("knew"), QStringLiteral("know")},
        {QStringLiteral("known"), QStringLiteral("know")},
        {QStringLiteral("saw"), QStringLiteral("see")},
        {QStringLiteral("seen"), QStringLiteral("see")},
        {QStringLiteral("took"), QStringLiteral("take")},
        {QStringLiteral("taken"), QStringLiteral("take")},
        {QStringLiteral("gave"), QStringLiteral("give")},
        {QStringLiteral("given"), QStringLiteral("give")},
        {QStringLiteral("found"), QStringLiteral("find")},
        {QStringLiteral("felt"), QStringLiteral("feel")},
        {QStringLiteral("kept"), QStringLiteral("keep")},
        {QStringLiteral("left"), QStringLiteral("leave")},
        {QStringLiteral("meant"), QStringLiteral("mean")},
        {QStringLiteral("met"), QStringLiteral("meet")},
        {QStringLiteral("paid"), QStringLiteral("pay")},
        {QStringLiteral("said"), QStringLiteral("say")},
        {QStringLiteral("sold"), QStringLiteral("sell")},
        {QStringLiteral("sent"), QStringLiteral("send")},
        {QStringLiteral("spent"), QStringLiteral("spend")},
        {QStringLiteral("stood"), QStringLiteral("stand")},
        {QStringLiteral("told"), QStringLiteral("tell")},
        {QStringLiteral("understood"), QStringLiteral("understand")},
        {QStringLiteral("won"), QStringLiteral("win")},
        {QStringLiteral("lives"), QStringLiteral("life")},
        {QStringLiteral("knives"), QStringLiteral("knife")},
        {QStringLiteral("wives"), QStringLiteral("wife")},
    };
    return table;
}

} // namespace

namespace TextNormalize {

bool isAsciiWord(const QString &word)
{
    if (word.isEmpty())
        return false;
    for (const QChar c : word) {
        if (c.unicode() >= 0x2e80)
            return false;
    }
    return true;
}

QString foldForMatch(const QString &text)
{
    // NFKC folds full-width Latin/digits to ASCII and keeps CJK intact.
    return text.normalized(QString::NormalizationForm_KC).toLower();
}

QStringList chineseVariants(const QString &word)
{
    QStringList out;
    if (word.isEmpty())
        return out;
    const Converters &cc = converters();
#if AQUA_HAVE_OPENCC
    const QString trad = cc.convert(cc.simpToTrad, word);
    if (!trad.isEmpty() && trad != word)
        out << trad;
    const QString simp = cc.convert(cc.tradToSimp, word);
    if (!simp.isEmpty() && simp != word && !out.contains(simp))
        out << simp;
#else
    Q_UNUSED(cc);
#endif
    return out;
}

QStringList englishLemmas(const QString &word)
{
    QStringList out;
    if (!isAsciiWord(word) || word.isEmpty())
        return out;
    const QString lower = word.toLower();
    if (lower.contains(QLatin1Char(' ')) || lower.contains(QLatin1Char('-')))
        return out;

    const auto maybeAdd = [&out](const QString &candidate) {
        if (candidate.size() >= 2 && !out.contains(candidate))
            out << candidate;
    };

    const auto irregular = irregularLemmas().constFind(lower);
    if (irregular != irregularLemmas().constEnd())
        maybeAdd(irregular.value());

    if (lower.endsWith(QLatin1String("ies")) && lower.size() > 4)
        maybeAdd(lower.left(lower.size() - 3) + QStringLiteral("y"));
    if (lower.endsWith(QLatin1String("ves")) && lower.size() > 4)
        maybeAdd(lower.left(lower.size() - 3) + QStringLiteral("f"));
    if (lower.endsWith(QLatin1String("es")) && lower.size() > 3)
        maybeAdd(lower.left(lower.size() - 2));
    if (lower.endsWith(QLatin1String("s")) && !lower.endsWith(QLatin1String("ss"))
        && lower.size() > 2)
        maybeAdd(lower.left(lower.size() - 1));

    static const QStringList suffixes = {
        QStringLiteral("ing"), QStringLiteral("ed"), QStringLiteral("er"),
        QStringLiteral("est"), QStringLiteral("ly")};
    for (const QString &suffix : suffixes) {
        if (!lower.endsWith(suffix) || lower.size() <= suffix.size() + 1)
            continue;
        QString stem = lower.left(lower.size() - suffix.size());
        maybeAdd(stem);
        // running → run, stopped → stop (doubled final consonant)
        if (stem.size() >= 3 && stem.at(stem.size() - 1) == stem.at(stem.size() - 2))
            maybeAdd(stem.left(stem.size() - 1));
        // making → make, liked → like
        if (!stem.endsWith(QLatin1Char('e')))
            maybeAdd(stem + QStringLiteral("e"));
        break;
    }
    return out;
}

QStringList queryVariants(const QString &word)
{
    constexpr int kMax = 8;
    QStringList variants;
    const QString original = word.trimmed();
    if (original.isEmpty())
        return variants;
    appendUnique(variants, original, kMax);

    const QString folded = foldForMatch(original);
    appendUnique(variants, folded, kMax);
    if (folded != original.toLower())
        appendUnique(variants, original.toLower(), kMax);

    // Capitalized form helps dictionaries whose headwords are proper nouns.
    if (!folded.isEmpty()) {
        QString cap = folded;
        cap[0] = cap.at(0).toUpper();
        appendUnique(variants, cap, kMax);
    }

    for (const QString &variant : chineseVariants(original))
        appendUnique(variants, variant, kMax);
    for (const QString &lemma : englishLemmas(original))
        appendUnique(variants, lemma, kMax);
    for (const QString &lemma : englishLemmas(folded))
        appendUnique(variants, lemma, kMax);
    return variants;
}

} // namespace TextNormalize
