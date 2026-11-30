// MDD 资源探测：统计文章里引用的资源形态与解析命中率。
// 用法: mdd_probe <词典目录|文件> [--verbose]
#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <cstdio>

#include "dict/dictsource.h"
#include "dict/gdcore/gdcore_source.h"

namespace {
struct Stats
{
    QHash<QString, int> byKind;      // bres / sound / http / mailto / entry / other / relative
    int relativeTotal = 0;
    int relativeResolved = 0;
    QSet<QString> unresolvedRelative;
    QSet<QString> unresolvedBres;
};
} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (argc < 2) {
        fprintf(stderr, "usage: mdd_probe <dict dir|file> [--verbose]\n");
        return 2;
    }
    const bool verbose = argc > 2 && QString::fromLocal8Bit(argv[2]) == QLatin1String("--verbose");

    QStringList files;
    const QFileInfo target(QString::fromLocal8Bit(argv[1]));
    if (target.isDir()) {
        QDirIterator it(target.absoluteFilePath(), {QStringLiteral("*.mdx")}, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext())
            files << it.next();
    } else {
        files << target.absoluteFilePath();
    }
    files.sort();

    const QStringList probes = {QStringLiteral("a"), QStringLiteral("e"), QStringLiteral("t"),
                                QStringLiteral("一"), QStringLiteral("天"), QStringLiteral("水"),
                                QStringLiteral("人"), QStringLiteral("山")};

    QTextStream out(stdout);
    for (const QString &file : files) {
        fprintf(stderr, "[probe] opening %s\n", qUtf8Printable(QFileInfo(file).fileName()));
        fflush(stderr);
        QString error;
        auto source = openGdcore(file, &error);
        if (!source) {
            fprintf(stderr, "[probe] open failed: %s\n", qUtf8Printable(error));
            continue;
        }
        fprintf(stderr, "[probe] opened, name=%s words=%d\n",
                qUtf8Printable(source->name()), source->wordCount());
        fflush(stderr);

        Stats stats;
        const QString dictName = source->name();
        for (const QString &probe : probes) {
            fprintf(stderr, "[probe]   probe %s\n", qUtf8Printable(probe));
            fflush(stderr);
            for (const auto &hit : source->lookup(probe, 5)) {
                static const QRegularExpression re(
                    QStringLiteral("(?:src|href)\\s*=\\s*[\"']([^\"']+)[\"']"));
                auto it = re.globalMatch(hit.second);
                while (it.hasNext()) {
                    const QString url = it.next().captured(1).trimmed();
                    if (url.isEmpty() || url.startsWith(QLatin1Char('#')))
                        continue;
                    const int sep = url.indexOf(QLatin1String("://"));
                    if (sep > 0) {
                        const QString scheme = url.left(sep).toLower();
                        stats.byKind[scheme] += 1;
                        if (scheme == QLatin1String("bres")) {
                            // bres://<dictId>/<path>
                            const QString rest = url.mid(sep + 3);
                            const int slash = rest.indexOf(QLatin1Char('/'));
                            const QString dictId = slash > 0 ? rest.left(slash) : rest;
                            const QString path = slash > 0 ? rest.mid(slash + 1) : QString();
                            QString mime;
                            if (gdcoreResource(dictId, path, &mime).isEmpty())
                                stats.unresolvedBres.insert(url);
                        } else if (scheme == QLatin1String("sound")
                                   || scheme == QLatin1String("entry")
                                   || scheme == QLatin1String("http")
                                   || scheme == QLatin1String("https")
                                   || scheme == QLatin1String("mailto")) {
                            // external / handled by the app
                        } else {
                            stats.byKind[QStringLiteral("other")] += 1;
                        }
                        continue;
                    }
                    if (url.contains(QLatin1Char(':'))) { // addexample:, tag.php?...
                        stats.byKind[QStringLiteral("other")] += 1;
                        continue;
                    }
                    stats.byKind[QStringLiteral("relative")] += 1;
                    ++stats.relativeTotal;
                    bool ok = !source->resource(url).isEmpty();
                    if (!ok && !url.startsWith(QLatin1Char('/')))
                        ok = !source->resource(QLatin1Char('/') + url).isEmpty();
                    if (ok)
                        ++stats.relativeResolved;
                    else
                        stats.unresolvedRelative.insert(url);
                }
            }
        }

        if (stats.relativeTotal == 0 && stats.byKind.isEmpty())
            continue;
        out << "== " << dictName << " (" << QFileInfo(file).fileName() << ")\n";
        out << "   kinds:";
        for (auto it = stats.byKind.cbegin(); it != stats.byKind.cend(); ++it)
            out << " " << it.key() << "=" << it.value();
        out << "\n   relative: " << stats.relativeResolved << "/" << stats.relativeTotal
            << " resolved; bres unresolved=" << stats.unresolvedBres.size() << "\n";
        if (verbose) {
            int n = 0;
            for (const QString &u : stats.unresolvedRelative) {
                out << "   rel-miss: " << u << "\n";
                if (++n >= 10)
                    break;
            }
            n = 0;
            for (const QString &u : stats.unresolvedBres) {
                out << "   bres-miss: " << u << "\n";
                if (++n >= 10)
                    break;
            }
        }
    }
    return 0;
}
