#include "gdcore_source.h"

#include <QEventLoop>
#include <string>
#include <vector>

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

    QString name() const override { return m_dict ? m_dict->getName() : QString(); }

    QString description() const override
    {
        return m_dict ? QStringLiteral("goldendict-ng · %1").arg(m_dict->getDescription())
                      : QString();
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
        QEventLoop loop;
        QObject::connect(request, &Dictionary::Request::finished, &loop, &QEventLoop::quit);
        if (!request->isFinished())
            loop.exec();
    }

    sptr<Dictionary::Class> m_dict;
};

} // namespace

std::vector<std::shared_ptr<DictSource>> makeGdcoreSources(const std::vector<std::string> &files,
                                                          const std::string &indicesDir)
{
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
