#include <QCoreApplication>
#include <cstdio>
#include <vector>
#include "dict/gdcore/gdcore_source.h"

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i) files.push_back(argv[i]);
    if (files.empty()) files.push_back("F:/DICT/CHN/事物异名录(厉荃).mdx");

    auto sources = makeGdcoreSources(files, "E:/projects/goldendictpp/build-upstream/index");
    printf("sources: %zu\n", sources.size());
    for (auto &s : sources) {
        printf("  %s | %d words\n", qPrintable(s->name()), s->wordCount());
        auto hits = s->lookup(QString::fromUtf8("苹果"), 2);
        printf("    lookup(苹果): %lld hits\n", (long long)hits.size());
        for (auto &h : hits) printf("      %s (%lld bytes html)\n", qPrintable(h.first), (long long)h.second.size());
    }
    return sources.empty() ? 2 : 0;
}
