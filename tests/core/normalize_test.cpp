// Checks the query-normalization layer: full-width folding, English inflection
// stripping and (when OpenCC data is available) Simplified ↔ Traditional.
#include <QCoreApplication>
#include <QDebug>
#include <QStringList>

#include "core/textnormalize.h"

static int g_failures = 0;

static void expect(bool condition, const QString &what)
{
    if (condition) {
        fprintf(stdout, "ok   %s\n", qUtf8Printable(what));
    } else {
        fprintf(stdout, "FAIL %s\n", qUtf8Printable(what));
        ++g_failures;
    }
}

static bool contains(const QStringList &list, const QString &value)
{
    for (const QString &item : list) {
        if (item.compare(value, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    // NFKC folding (full-width Latin → ASCII, lower-case).
    expect(TextNormalize::foldForMatch(QStringLiteral("ＡＰＰＬＥ")) == QStringLiteral("apple"),
           QStringLiteral("foldForMatch(ＡＰＰＬＥ) == apple"));
    expect(contains(TextNormalize::queryVariants(QStringLiteral("ａｐｐｌｅ")),
                    QStringLiteral("apple")),
           QStringLiteral("queryVariants(ａｐｐｌｅ) contains apple"));

    // Case variants.
    expect(contains(TextNormalize::queryVariants(QStringLiteral("Apple")),
                    QStringLiteral("apple")),
           QStringLiteral("queryVariants(Apple) contains apple"));

    // English inflection stripping.
    expect(contains(TextNormalize::englishLemmas(QStringLiteral("apples")),
                    QStringLiteral("apple")),
           QStringLiteral("apples → apple"));
    expect(contains(TextNormalize::englishLemmas(QStringLiteral("running")),
                    QStringLiteral("run")),
           QStringLiteral("running → run"));
    expect(contains(TextNormalize::englishLemmas(QStringLiteral("stopped")),
                    QStringLiteral("stop")),
           QStringLiteral("stopped → stop"));
    expect(contains(TextNormalize::englishLemmas(QStringLiteral("lies")),
                    QStringLiteral("lie")),
           QStringLiteral("lies → lie (-es rule)"));
    expect(contains(TextNormalize::englishLemmas(QStringLiteral("went")),
                    QStringLiteral("go")),
           QStringLiteral("went → go (irregular)"));
    expect(contains(TextNormalize::englishLemmas(QStringLiteral("children")),
                    QStringLiteral("child")),
           QStringLiteral("children → child (irregular)"));
    expect(!TextNormalize::isAsciiWord(QStringLiteral("漢語")),
           QStringLiteral("isAsciiWord(漢語) == false"));

    // Simplified ↔ Traditional (requires the deployed OpenCC data).
    const QStringList chinese = TextNormalize::chineseVariants(QStringLiteral("汉语"));
    if (chinese.isEmpty()) {
        fprintf(stdout, "SKIP opencc data not available next to the test executable\n");
    } else {
        expect(contains(chinese, QStringLiteral("漢語")),
               QStringLiteral("汉语 → 漢語 (s2t)"));
        expect(contains(TextNormalize::chineseVariants(QStringLiteral("漢語")),
                        QStringLiteral("汉语")),
               QStringLiteral("漢語 → 汉语 (t2s)"));
    }

    fprintf(stdout, "\n%s (%d failure(s))\n", g_failures == 0 ? "PASSED" : "FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
