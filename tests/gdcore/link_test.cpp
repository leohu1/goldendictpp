// gdcore 链接/初始化冒烟测试：用上游工厂加载 F:\DICT 的一本 MDX 并打印词条数
#include <QCoreApplication>
#include <QDebug>
#include <QString>
#include "dict/mdx.hh"
#include "dict/dictionary.hh"
#include "initializing_stub.hh"

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const std::string file = (argc > 1) ? argv[1]
        : "F:/DICT/CHN/事物异名录(厉荃).mdx";
    InitStub init;
    try {
        auto dicts = Mdx::makeDictionaries({file}, "E:/projects/goldendictpp/build-upstream/index", init);
        printf("dictionaries: %zu\n", dicts.size());
        for (auto &d : dicts)
            if (d) printf("  name=%s words=%d\n", d->getName().c_str(), d->getWordCount());
        return dicts.empty() ? 2 : 0;
    } catch (const std::exception &e) {
        printf("exception: %s\n", e.what());
        return 3;
    }
}
