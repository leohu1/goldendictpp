#include <QApplication>
#include <cstdio>
#include <vector>

#include "dict/gdcore/gdcore_source.h"

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    QApplication app(argc, argv);
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i)
        files.push_back(argv[i]);
    if (files.empty())
        files.push_back("F:/DICT/CHN/事物异名录(厉荃).mdx");

    auto sources = makeGdcoreSources(files, "E:/projects/goldendictpp/build-upstream/index");
    printf("sources: %zu\n", sources.size());
    const char *words[] = {"苹果", "天", "花", "果"};
    for (auto &s : sources) {
        printf("  %s | %d words\n", s->name().toUtf8().constData(), s->wordCount());
        for (const char *w : words) {
            const QString query = QString::fromUtf8(w);
                        const auto hits = s->lookup(query, 3);
            printf("    lookup(%s): %lld hits", w, (long long)hits.size());
            if (!hits.isEmpty())
                printf("  first=%s html=%lldB", hits.first().first.toUtf8().constData(),
                       (long long)hits.first().second.size());
            printf("\n");
        }
        const auto sugg = s->suggestions(QString::fromUtf8("天"), 3);
        printf("    suggestions(天): %lld\n", (long long)sugg.size());

        // 全文检索（需要 .fts 索引；首次会现场建立）
        if (s->supportsFullText()) {
            printf("    fts: hasIndex=%d\n", int(s->hasFullTextIndex()));
            if (qEnvironmentVariableIsSet("AQUA_FTS")) {
                QElapsedTimer t;
                t.start();
                QString err;
                const bool ok = s->buildFullTextIndex(&err);
                printf("    fts build: ok=%d in %.1f s%s%s\n", int(ok),
                       double(t.nsecsElapsed()) / 1e9, err.isEmpty() ? "" : " err=",
                       err.toUtf8().constData());
            }
            if (s->hasFullTextIndex()) {
                for (const char *q : {"天", "苹果"}) {
                    QElapsedTimer t;
                    t.start();
                    const QStringList hits = s->fullText(QString::fromUtf8(q), 10);
                    printf("    fts(%s): %lld hits in %.0f ms", q, (long long)hits.size(),
                           double(t.nsecsElapsed()) / 1e6);
                    if (!hits.isEmpty())
                        printf("  first=%s", hits.first().toUtf8().constData());
                    printf("\n");
                }
            }
        } else {
            printf("    fts: unsupported\n");
        }
    }
    return sources.empty() ? 2 : 0;
}
