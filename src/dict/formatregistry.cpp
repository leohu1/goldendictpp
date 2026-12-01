#include "formatregistry.h"

#ifdef GDPP_WITH_GDCCORE
#include "gdcore/gdcore_source.h"
#endif

#include <QFileInfo>

#include "dictd/dictd.h"
#include "dictsource.h"
#include "dsl/dsl.h"
#include "mdict/mdict.h"
#include "stardict/stardict.h"
#include "xdxf/xdxf.h"

namespace {

// ---- adapters: existing parsers expose their own API, wrap them ----

class StardictSource : public DictSource
{
public:
    bool open(const QString &path, QString *error) { return m_dict.open(path, error); }
    QString name() const override { return m_dict.name(); }
    QString description() const override { return m_dict.description(); }
    int wordCount() const override { return m_dict.wordCount(); }
    QVector<QPair<QString, QString>> lookup(const QString &word, int maxHits) const override
    {
        return m_dict.lookup(word, maxHits);
    }
    QStringList suggestions(const QString &prefix, int max) const override
    {
        return m_dict.suggestions(prefix, max);
    }

private:
    StardictDict m_dict;
};

class MdictSource : public DictSource
{
public:
    bool open(const QString &path, QString *error) { return m_dict.open(path, error); }
    QString name() const override { return m_dict.name(); }
    QString description() const override { return m_dict.description(); }
    int wordCount() const override { return m_dict.wordCount(); }
    QVector<QPair<QString, QString>> lookup(const QString &word, int maxHits) const override
    {
        return m_dict.lookup(word, maxHits);
    }
    QStringList suggestions(const QString &prefix, int max) const override
    {
        return m_dict.suggestions(prefix, max);
    }

private:
    MdictDict m_dict;
};

} // namespace

namespace DictFormats {

QVector<DictFormatInfo> all()
{
    return {
        {QStringLiteral("stardict"), QStringLiteral("StarDict"), {QStringLiteral("*.ifo")},
         QStringLiteral("*.ifo")},
        {QStringLiteral("mdict"), QStringLiteral("MDict (MDX 2.x)"), {QStringLiteral("*.mdx")},
         QStringLiteral("*.mdx")},
        {QStringLiteral("dsl"), QStringLiteral("ABBYY Lingvo DSL"), {QStringLiteral("*.dsl")},
         QStringLiteral("*.dsl")},
        {QStringLiteral("xdxf"), QStringLiteral("XDXF"), {QStringLiteral("*.xdxf")},
         QStringLiteral("*.xdxf")},
        {QStringLiteral("dictd"), QStringLiteral("dictd (.index/.dict)"),
         {QStringLiteral("*.index")}, QStringLiteral("*.index")},
#ifdef GDPP_WITH_GDCCORE
        // Formats served only by the upstream engine (no built-in parser).
        {QStringLiteral("babylon"), QStringLiteral("Babylon BGL"), {QStringLiteral("*.bgl")},
         QStringLiteral("*.bgl")},
        // EPWING: the scanner finds the .ebz files; the engine needs the book's
        // "CATALOGS" file, which gdcore_source locates by walking up parents.
        {QStringLiteral("epwing"), QStringLiteral("EPWING"),
         {QStringLiteral("*.ebz"), QStringLiteral("*.eb")},
         QStringLiteral("*.ebz")},
        {QStringLiteral("sdict"), QStringLiteral("SDict"), {QStringLiteral("*.sdict")},
         QStringLiteral("*.sdict")},
#endif
    };
}

QStringList fileGlobs()
{
    QStringList globs;
    for (const auto &info : all())
        globs << info.globs;
    return globs;
}

std::shared_ptr<DictSource> open(const QString &path, QString *error, QString *formatId)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (formatId)
        formatId->clear();

#ifdef GDPP_WITH_GDCCORE
    // Prefer the upstream (goldendict-ng) engine: it understands MDD resources,
    // LZO-compressed MDX, BGL, EPWING, ZIM … Fall back to the built-in parsers
    // below when it refuses a file.
    {
        QString gdError;
        if (auto gd = openGdcore(path, &gdError))
            return gd;
        if (error && gdError.isEmpty())
            *error = gdError;
    }
#endif

    if (suffix == QLatin1String("ifo")) {
        auto source = std::make_shared<StardictSource>();
        if (!source->open(path, error))
            return nullptr;
        if (formatId)
            *formatId = QStringLiteral("stardict");
        return source;
    }
    if (suffix == QLatin1String("mdx")) {
        auto source = std::make_shared<MdictSource>();
        if (!source->open(path, error))
            return nullptr;
        if (formatId)
            *formatId = QStringLiteral("mdict");
        return source;
    }
    if (suffix == QLatin1String("dsl")) {
        auto source = std::make_shared<DslDict>();
        if (!source->open(path, error))
            return nullptr;
        if (formatId)
            *formatId = QStringLiteral("dsl");
        return source;
    }
    if (suffix == QLatin1String("xdxf")) {
        auto source = std::make_shared<XdxfDict>();
        if (!source->open(path, error))
            return nullptr;
        if (formatId)
            *formatId = QStringLiteral("xdxf");
        return source;
    }
    if (suffix == QLatin1String("index")) {
        auto source = std::make_shared<DictdDict>();
        if (!source->open(path, error))
            return nullptr;
        if (formatId)
            *formatId = QStringLiteral("dictd");
        return source;
    }

    if (error)
        *error = QStringLiteral("不支持的词典格式：.%1").arg(suffix);
    return nullptr;
}

} // namespace DictFormats
