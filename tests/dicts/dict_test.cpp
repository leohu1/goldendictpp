// 词典层冒烟测试：直接调用 formatregistry 打开词典并查询，绕开 UI。
// 用法: aqua_dict_test <词典路径> <词条> [词条...]
#include <QCoreApplication>
#include <QString>
#include <cstdio>

#include "dict/dictsource.h"
#include "dict/formatregistry.h"

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 3) {
        fprintf(stderr, "usage: aqua_dict_test <dict path> <word> [word...]\n");
        return 2;
    }

    const QString path = QString::fromLocal8Bit(argv[1]);
    QString error;
    QString formatId;
    auto source = DictFormats::open(path, &error, &formatId);
    if (!source) {
        printf("open FAILED: %s\n", error.toUtf8().constData());
        return 1;
    }
    printf("format=%s name=%s words=%d\n", formatId.toUtf8().constData(),
           source->name().toUtf8().constData(), source->wordCount());

    for (int i = 2; i < argc; ++i) {
        const QString word = QString::fromLocal8Bit(argv[i]);
        const auto hits = source->lookup(word, 3);
        printf("  lookup(%s): %lld hits", word.toUtf8().constData(), (long long)hits.size());
        if (!hits.isEmpty())
            printf("  first=%s html=%lldB", hits.first().first.toUtf8().constData(),
                   (long long)hits.first().second.size());
        printf("\n");
        const auto sugg = source->suggestions(word, 5);
        printf("  suggestions(%s): %lld", word.toUtf8().constData(), (long long)sugg.size());
        for (const QString &s : sugg)
            printf(" [%s]", s.toUtf8().constData());
        printf("\n");
    }
    return 0;
}
