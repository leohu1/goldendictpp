#include "gdcore_source.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QHash>
#include <QStandardPaths>

#include <string>
#include <vector>

#include "common/globalbroadcaster.hh"
#include "config.hh"
#include "dict/dictionary.hh"
#include "dict/bgl.hh"
#include "dict/dictdfiles.hh"
#include "dict/epwing.hh"
#include "dict/dsl.hh"
#include "dict/mdx.hh"
#include "dict/sdict.hh"
#include "dict/stardict.hh"
#include "dict/xdxf.hh"

namespace {

// dictId -> upstream dictionary object, used to serve bres:// resources later.
QHash<QString, sptr<Dictionary::Class>> &registry()
{
    static QHash<QString, sptr<Dictionary::Class>> map;
    return map;
}

QString mimeForName(const QString &name)
{
    static const QHash<QString, QString> mimeMap = {
        {QStringLiteral("png"), QStringLiteral("image/png")},
        {QStringLiteral("jpg"), QStringLiteral("image/jpeg")},
        {QStringLiteral("jpeg"), QStringLiteral("image/jpeg")},
        {QStringLiteral("gif"), QStringLiteral("image/gif")},
        {QStringLiteral("webp"), QStringLiteral("image/webp")},
        {QStringLiteral("bmp"), QStringLiteral("image/bmp")},
        {QStringLiteral("svg"), QStringLiteral("image/svg+xml")},
        {QStringLiteral("css"), QStringLiteral("text/css")},
        {QStringLiteral("js"), QStringLiteral("application/javascript")},
        {QStringLiteral("woff"), QStringLiteral("font/woff")},
        {QStringLiteral("woff2"), QStringLiteral("font/woff2")},
        {QStringLiteral("ttf"), QStringLiteral("font/ttf")},
        {QStringLiteral("mp3"), QStringLiteral("audio/mpeg")},
        {QStringLiteral("ogg"), QStringLiteral("audio/ogg")},
        {QStringLiteral("wav"), QStringLiteral("audio/wav")},
    };
    return mimeMap.value(QFileInfo(name).suffix().toLower(),
                         QStringLiteral("application/octet-stream"));
}

// Upstream keeps a process-wide singleton with config/preferences; the
// dictionary layer dereferences it (Folding/antialias -> ignorePunctuation), so
// it must exist before the first lookup.
void ensureGdGlobals()
{
    static Config::Class *config = nullptr;
    if (config)
        return;
    config = new Config::Class();
    try {
        // setConfig() also loads the host whitelist, which needs a data dir that
        // a headless host may lack. The pointer is assigned first, so a failure
        // here is not fatal for lookups.
        GlobalBroadcaster::instance()->setConfig(config);
    } catch (const std::exception &e) {
        fprintf(stderr, "[gdcore] config init warning: %s\n", e.what());
    }
}

void waitFor(Dictionary::Request *request)
{
    if (!request || request->isFinished())
        return;
    QElapsedTimer timer;
    timer.start();
    while (!request->isFinished() && timer.elapsed() < 15000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

class GdcoreSource : public DictSource
{
public:
    explicit GdcoreSource(sptr<Dictionary::Class> dict)
        : m_dict(std::move(dict))
    {
        if (m_dict) {
            const QString id = QString::fromStdString(m_dict->getId());
            if (!id.isEmpty())
                registry().insert(id, m_dict);
        }
    }

    QString key() const override
    {
        return m_dict ? QString::fromStdString(m_dict->getId()) : QString();
    }

    QString name() const override
    {
        return m_dict ? QString::fromStdString(m_dict->getName()) : QString();
    }

    QString description() const override
    {
        if (!m_dict)
            return QString();
        return QStringLiteral("goldendict-ng · %1").arg(m_dict->getDescription());
    }

    int wordCount() const override { return m_dict ? int(m_dict->getWordCount()) : 0; }

    QVector<QPair<QString, QString>> lookup(const QString &word, int maxHits) const override
    {
        QVector<QPair<QString, QString>> out;
        if (!m_dict)
            return out;
        auto req = m_dict->prefixMatch(word.toStdU32String(), unsigned(maxHits));
        if (!req)
            return out;
        waitFor(req.get());
        const auto &matches = req->getAllMatches();
        for (const auto &match : matches) {
            auto article = m_dict->getArticle(match.word, {});
            if (!article)
                continue;
            waitFor(article.get());
            const auto &raw = article->getFullData();
            if (raw.empty())
                continue;
            out.append({QString::fromStdU32String(match.word),
                        QString::fromUtf8(raw.data(), int(raw.size()))});
        }
        return out;
    }

    QStringList suggestions(const QString &prefix, int max) const override
    {
        QStringList out;
        if (!m_dict)
            return out;
        auto req = m_dict->prefixMatch(prefix.toStdU32String(), unsigned(max));
        if (!req)
            return out;
        waitFor(req.get());
        for (const auto &m : req->getAllMatches()) {
            out << QString::fromStdU32String(m.word);
            if (out.size() >= max)
                break;
        }
        return out;
    }

    QByteArray resource(const QString &name) const override
    {
        if (!m_dict)
            return {};
        auto req = m_dict->getResource(name.toStdString());
        if (!req)
            return {};
        waitFor(req.get());
        const auto &raw = req->getFullData();
        if (raw.empty())
            return {};
        return QByteArray(raw.data(), int(raw.size()));
    }

private:
    sptr<Dictionary::Class> m_dict;
};

} // namespace

std::vector<std::shared_ptr<DictSource>> makeGdcoreSources(const std::vector<std::string> &files,
                                                           const std::string &indicesDir)
{
    ensureGdGlobals();
    std::vector<std::shared_ptr<DictSource>> sources;

    struct InitStub : Dictionary::Initializing
    {
        void indexingDictionary(const std::string &) noexcept override {}
        void loadingDictionary(const std::string &) noexcept override {}
    } init;

    std::vector<std::string> mdx, bgl, epwing, xdxf, dictd, sdict;
    for (const auto &f : files) {
        const auto dot = f.find_last_of('.');
        const std::string ext = dot == std::string::npos ? std::string() : f.substr(dot + 1);
        if (ext == "mdx")
            mdx.push_back(f);
        else if (ext == "bgl")
            bgl.push_back(f);
        else if (ext == "ebz" || ext == "eb")
            epwing.push_back(f);
        else if (ext == "xdxf")
            xdxf.push_back(f);
        else if (ext == "index")
            dictd.push_back(f);
        else if (ext == "sdict")
            sdict.push_back(f);
    }

    auto collect = [&sources](auto dicts) {
        for (auto &d : dicts)
            sources.push_back(std::make_shared<GdcoreSource>(d));
    };

    if (!mdx.empty())
        collect(Mdx::makeDictionaries(mdx, indicesDir, init));
    if (!bgl.empty())
        collect(Bgl::makeDictionaries(bgl, indicesDir, init));
    if (!epwing.empty())
        collect(Epwing::makeDictionaries(epwing, indicesDir, init));
    if (!xdxf.empty())
        collect(Xdxf::makeDictionaries(xdxf, indicesDir, init));
    if (!dictd.empty())
        collect(DictdFiles::makeDictionaries(dictd, indicesDir, init));
    if (!sdict.empty())
        collect(Sdict::makeDictionaries(sdict, indicesDir, init));
    return sources;
}

std::shared_ptr<DictSource> openGdcore(const QString &path, QString *error)
{
    const QString indexDir =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
        + QStringLiteral("/gdcore-index");
    QDir().mkpath(indexDir);
    try {
        auto sources = makeGdcoreSources({path.toStdString()}, indexDir.toStdString());
        if (!sources.empty())
            return sources.front();
        if (error)
            *error = QStringLiteral("gdcore 未返回词典对象");
    } catch (const std::exception &e) {
        if (error)
            *error = QString::fromUtf8(e.what());
    }
    return nullptr;
}

QByteArray gdcoreResource(const QString &dictId, const QString &name, QString *mime)
{
    const auto it = registry().constFind(dictId);
    if (it == registry().constEnd())
        return {};
    auto req = it.value()->getResource(name.toStdString());
    if (!req)
        return {};
    const auto &raw = req->getFullData();
    if (raw.empty())
        return {};
    if (mime)
        *mime = mimeForName(name);
    return QByteArray(raw.data(), int(raw.size()));
}
