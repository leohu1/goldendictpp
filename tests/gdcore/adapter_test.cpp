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
    }
    return sources.empty() ? 2 : 0;
}
