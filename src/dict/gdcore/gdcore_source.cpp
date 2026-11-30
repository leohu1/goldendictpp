#include "gdcore_source.h"

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QElapsedTimer>
#include <QEventLoop>
#include <string>
#include <vector>

#include "config.hh"
#include "common/globalbroadcaster.hh"
#include "dict/dictionary.hh"
#include "dict/dictdfiles.hh"
#include "dict/dsl.hh"
#include "dict/mdx.hh"
#include "dict/stardict.hh"
#include "dict/xdxf.hh"

namespace {

class GdcoreSource : public DictSource
{
public:
    explicit GdcoreSource(sptr<Dictionary::Class> dict)
        : m_dict(std::move(dict))
    {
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
        for (const auto &match : req->getAllMatches()) {
            auto article = m_dict->getArticle(match.word, {});
            if (!article)
                continue;
            waitFor(article.get());
            const auto &raw = article->getFullData();
            const QString html = QString::fromUtf8(raw.data(), int(raw.size()));
            out.append({QString::fromStdU32String(match.word), html});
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

private:
    static void waitFor(Dictionary::Request *request)
    {
        if (!request || request->isFinished())
            return;
        // Spin with processEvents: a nested QEventLoop here re-enters Qt from a
        // thread that upstream expects to own the request, which crashed MDX.
        QElapsedTimer timer;
        timer.start();
        while (!request->isFinished() && timer.elapsed() < 15000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }

    sptr<Dictionary::Class> m_dict;
};

} // namespace

namespace {

// Upstream keeps a process-wide singleton with the config/preferences; the
// dictionary layer dereferences it (e.g. Folding/antialias -> ignorePunctuation),
// so it must exist before any lookup.
void ensureGdGlobals()
{
    static Config::Class *config = nullptr;
    if (config)
        return;
    config = new Config::Class();
    try {
        // setConfig() also loads the host whitelist, which needs a data dir that
        // a headless host may not have; the config pointer is assigned first, so
        // a failure here is non-fatal for lookups.
        GlobalBroadcaster::instance()->setConfig(config);
    } catch (const std::exception &e) {
        fprintf(stderr, "[gdcore] config init warning: %s\n", e.what());
    }
}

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

    std::vector<std::string> mdx, ifo, dsl, xdxf, dictd;
    for (const auto &f : files) {
        const auto dot = f.find_last_of('.');
        const std::string ext = dot == std::string::npos ? std::string() : f.substr(dot + 1);
        if (ext == "mdx")
            mdx.push_back(f);
        else if (ext == "ifo")
            ifo.push_back(f);
        else if (ext == "dsl")
            dsl.push_back(f);
        else if (ext == "xdxf")
            xdxf.push_back(f);
        else if (ext == "index")
            dictd.push_back(f);
    }

    auto collect = [&](auto dicts) {
        for (auto &d : dicts)
            sources.push_back(std::make_shared<GdcoreSource>(d));
    };
    // 目前只接 MDX（P1 目标）；stardict/dsl/xdxf/dictd 的工厂签名待逐个对齐
    if (!mdx.empty())
        collect(Mdx::makeDictionaries(mdx, indicesDir, init));
    return sources;
}

std::shared_ptr<DictSource> openGdcore(const QString &path, QString *error)
{
    QString indexDir =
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