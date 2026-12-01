// xapian.h must come before any Qt header (it defines slots/signals keywords).
#include <xapian.h>

#include "gdcore_source.h"

#include "bridge/settingspath.h"

#include <QCoreApplication>
#include <QDir>
#include <QCryptographicHash>
#include <QProcess>
#include <QDateTime>
#include <QElapsedTimer>
#include <QThreadPool>
#include <QtConcurrent>
#include <QSemaphore>
#include <QEventLoop>
#include <QFileInfo>
#include <QSet>
#include <QHash>
#include <QStandardPaths>

#include <string>
#include <vector>

#include "common/globalbroadcaster.hh"
#include "config.hh"
#include "dict/dictionary.hh"
#include "dict/bgl.hh"
#include "btreeidx.hh"
#include "fulltextsearch.hh"
#include "ftshelpers.hh"
#include "folding.hh"
#include "metadata.hh"
#include "dict/dictdfiles.hh"
#include "dict/epwing.hh"

#ifdef Q_OS_WIN
#include <windows.h>
#endif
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


namespace {

// Sharded parallel full-text index build.
//
// Xapian allows only one writer per database, so upstream's makeFTSIndex is
// inherently single-threaded per dictionary (汉典: 463k articles ≈ 5.5 min, with
// ~60% spent in TermGenerator/folding and ~35% in article extraction). Splitting
// the article offsets into N ranges lets N threads build N independent Xapian
// databases, which are then merged with Xapian::Database::compact() into the
// single database path the rest of the engine expects.
bool buildShardedFtsIndex( BtreeIndexing::BtreeDictionary * dict,
                           int shards,
                           QAtomicInt * cancel,
                           QString * error )
{
  const QString finalPath = QString::fromStdString( dict->ftsIndexName() );
  const QString tempBase  = finalPath + QStringLiteral( "_temp" );

  QElapsedTimer phase;
  phase.start();
  QSet< uint32_t > offsets;
  offsets.reserve( int( dict->getArticleCount() ) );
  QAtomicInt dummyCancel;
  dict->findArticleLinks( nullptr, &offsets, nullptr, cancel ? cancel : &dummyCancel );

  fprintf( stderr, "[fts-shard] collected %lld offsets in %lld ms\n",
           (long long)offsets.size(), (long long)phase.elapsed() );
  phase.restart();
  if ( offsets.isEmpty() ) {
    if ( error )
      *error = QStringLiteral( "没有可索引的词条" );
    return false;
  }

  std::vector< uint32_t > sorted( offsets.begin(), offsets.end() );
  std::sort( sorted.begin(), sorted.end() );
  offsets.clear();

  // 8 shards is plenty: the serialised decompression inside getArticleText()
  // becomes the limit beyond that.
  const int actualShards = qBound( 2, shards, 16 );
  const qint64 total = qint64( sorted.size() );

  QVector< QString > shardPaths;
  shardPaths.reserve( actualShards );
  for ( int i = 0; i < actualShards; ++i )
    shardPaths.append( tempBase + QStringLiteral( "_shard%1" ).arg( i ) );

  // Clean leftovers from an interrupted or differently-sharded run.
  {
    const QFileInfo baseInfo( tempBase );
    const QDir parentDir = baseInfo.absoluteDir();
    const QString prefix = baseInfo.fileName() + QStringLiteral( "_shard" );
    for ( const QString & entry : parentDir.entryList( QDir::Dirs | QDir::Files,
                                                      QDir::Name ) ) {
      if ( !entry.startsWith( prefix ) )
        continue;
      const QString path = parentDir.filePath( entry );
      const QFileInfo info( path );
      if ( info.isDir() )
        QDir( path ).removeRecursively();
      else
        QFile::remove( path );
    }
  }

  // Skip fsync while writing the *temporary* shard databases: they are merged
  // into the final (normally synced) database and deleted afterwards, so a crash
  // only costs a rebuild. Measured on 汉典: 131.1 s -> 112.1 s. Set
  // AQUA_FTS_NOSYNC=0 to force synced writes.
  const QByteArray noSyncEnv = qgetenv( "AQUA_FTS_NOSYNC" );
  const bool noSync = noSyncEnv.isEmpty() || noSyncEnv != "0";

  QAtomicInt failed( 0 );
  QString firstError;
  QMutex errorMutex;

  QThreadPool pool;
  pool.setMaxThreadCount( actualShards );
  QVector< QFuture< void > > tasks;

  for ( int s = 0; s < actualShards; ++s ) {
    const qint64 begin = total * s / actualShards;
    const qint64 end   = total * ( s + 1 ) / actualShards;
    tasks.append( QtConcurrent::run( &pool, [ &, s, begin, end ]() {
      if ( failed.loadRelaxed() )
        return;
      try {
        // Use a private dictionary instance per shard: article extraction takes
        // the dictionary's idx mutex, so sharing one instance would serialise the
        // decompression and cap the speedup (measured: shared = 2.3x, private =
        // closer to Nx). duplicate() is cheap for MDX (index header only).
        sptr< Dictionary::Class > localDict = dict->duplicate();
        auto *localBtree = dynamic_cast< BtreeIndexing::BtreeDictionary * >( localDict.get() );
        BtreeIndexing::BtreeDictionary * reader = localBtree ? localBtree : dict;

        const QByteArray encoded =
          QFile::encodeName( shardPaths.at( s ) );
        Xapian::WritableDatabase db(
          encoded.toStdString(),
          Xapian::DB_CREATE_OR_OVERWRITE | ( noSync ? Xapian::DB_NO_SYNC : 0 ) );
        Xapian::TermGenerator indexer;
        indexer.set_flags( Xapian::TermGenerator::FLAG_CJK_NGRAM );

        qint64 n = 0;
        for ( qint64 i = begin; i < end; ++i ) {
          if ( cancel && cancel->loadRelaxed() )
            return;
          if ( ( ++n & 0x3ff ) == 0 && failed.loadRelaxed() )
            return;
          const uint32_t address = sorted[ size_t( i ) ];
          QString headword, articleStr;
          reader->getArticleText( address, headword, articleStr );

          Xapian::Document doc;
          indexer.set_document( doc );
          indexer.index_text( Folding::applyForIndex( articleStr ) );
          indexer.index_text( Folding::applyForIndex( headword ) );
          doc.set_data( std::to_string( address ) );
          db.add_document( doc );
        }
        db.commit();
      }
      catch ( const std::exception & e ) {
        QMutexLocker lock( &errorMutex );
        if ( firstError.isEmpty() )
          firstError = QString::fromUtf8( e.what() );
        failed.storeRelaxed( 1 );
      }
      catch ( ... ) {
        QMutexLocker lock( &errorMutex );
        if ( firstError.isEmpty() )
          firstError = QStringLiteral( "未知错误" );
        failed.storeRelaxed( 1 );
      }
    } ) );
  }

  for ( auto & task : tasks )
    task.waitForFinished();
  fprintf( stderr, "[fts-shard] %d shards built in %lld ms\n", actualShards,
           (long long)phase.elapsed() );
  phase.restart();

  if ( cancel && cancel->loadRelaxed() ) {
    for ( const QString & path : shardPaths )
      QDir( path ).removeRecursively();
    if ( error )
      *error = QStringLiteral( "已取消" );
    return false;
  }
  if ( failed.loadRelaxed() ) {
    for ( const QString & path : shardPaths )
      QDir( path ).removeRecursively();
    if ( error )
      *error = firstError.isEmpty() ? QStringLiteral( "分片索引失败" ) : firstError;
    return false;
  }

  // Merge the shards into the single database path the engine expects.
  try {
    Xapian::Database merged;
    for ( const QString & path : shardPaths )
      merged.add_database(
        Xapian::Database( QFile::encodeName( path ).toStdString() ) );
    const QByteArray finalEncoded = QFile::encodeName( finalPath );
    merged.compact( finalEncoded.toStdString() );
  }
  catch ( const std::exception & e ) {
    for ( const QString & path : shardPaths )
      QDir( path ).removeRecursively();
    if ( error )
      *error = QString::fromUtf8( e.what() );
    return false;
  }

  fprintf( stderr, "[fts-shard] merged in %lld ms\n", (long long)phase.elapsed() );
  phase.restart();
  for ( const QString & path : shardPaths )
    QDir( path ).removeRecursively();

  // ftsIndexIsOldOrBad() requires the last document to carry the finish mark.
  try {
    Xapian::WritableDatabase db(
      QFile::encodeName( finalPath ).toStdString(), Xapian::DB_OPEN );
    Xapian::Document doc;
    doc.set_data( std::string( "dehsinif" ) );
    db.add_document( doc );
    db.commit();
  }
  catch ( const std::exception & e ) {
    if ( error )
      *error = QString::fromUtf8( e.what() );
    return false;
  }

  return true;
}

} // namespace

class GdcoreSource : public DictSource
{
public:
    GdcoreSource(sptr<Dictionary::Class> dict, std::string indicesDir)
        : m_dict(std::move(dict))
        , m_indicesDir(std::move(indicesDir))
    {
        if (m_dict) {
            const QString id = QString::fromStdString(m_dict->getId());
            if (!id.isEmpty())
                registry().insert(id, m_dict);
            enableFtsAndRefreshFlag();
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

    bool regexHeadwords(const QRegularExpression &re, int max,
                        QStringList &out) const override
    {
        if (!m_dict)
            return false;
        // Enumerating every headword is expensive, so cache the list on disk
        // next to the engine index. The cache is invalidated when any dictionary
        // file is newer than it.
        const QString cacheDir =
            QFileInfo(aquaSettingsPath()).absolutePath() + QStringLiteral("/headwords");
        QDir().mkpath(cacheDir);
        const QString cachePath =
            cacheDir + QLatin1Char('/') + QString::fromStdString(m_dict->getId())
            + QStringLiteral(".txt");
        const QFileInfo cacheInfo(cachePath);
        bool rebuild = !cacheInfo.exists();
        if (!rebuild) {
            const QDateTime cacheTime = cacheInfo.lastModified();
            for (const auto &file : m_dict->getDictionaryFilenames()) {
                const QFileInfo dictInfo(QString::fromStdString(file));
                if (dictInfo.exists() && dictInfo.lastModified() > cacheTime) {
                    rebuild = true;
                    break;
                }
            }
        }
        if (rebuild) {
            QStringList heads;
            if (!m_dict->getHeadwords(heads) || heads.isEmpty())
                return false;
            QFile file(cachePath);
            if (file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
                QTextStream stream(&file);
                stream.setEncoding(QStringConverter::Utf8);
                for (const QString &head : heads)
                    stream << head << QLatin1Char('\n');
            }
        }
        QFile file(cachePath);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            return false;
        QTextStream stream(&file);
        stream.setEncoding(QStringConverter::Utf8);
        while (!stream.atEnd()) {
            const QString head = stream.readLine();
            if (re.match(head).hasMatch()) {
                out << head;
                if (out.size() >= max)
                    break;
            }
        }
        return true;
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

    // ---- full text search (Xapian index maintained by upstream) ----
    bool supportsFullText() const override
    {
        return dynamic_cast<BtreeIndexing::BtreeDictionary *>(m_dict.get()) != nullptr;
    }

    bool hasFullTextIndex() const override { return m_dict && m_dict->haveFTSIndex(); }

    bool fullTextIndexIsStale() const override
    {
        auto *bt = dynamic_cast<BtreeIndexing::BtreeDictionary *>(m_dict.get());
        if (!bt || !m_dict->haveFTSIndex())
            return false;
        const QString path = QString::fromStdString(bt->ftsIndexName());
        const QFileInfo indexInfo(path);
        if (!indexInfo.exists())
            return false;
        const QDateTime indexedAt = indexInfo.lastModified();
        for (const auto &file : m_dict->getDictionaryFilenames()) {
            const QFileInfo dictInfo(QString::fromStdString(file));
            if (dictInfo.exists() && dictInfo.lastModified() > indexedAt)
                return true;
        }
        return false;
    }

    bool buildFullTextIndex(QString *error, QAtomicInt *cancel) override
    {
        auto *bt = dynamic_cast<BtreeIndexing::BtreeDictionary *>(m_dict.get());
        if (!bt) {
            if (error)
                *error = QStringLiteral("该词典不支持全文检索");
            return false;
        }
        const bool complete = m_dict->haveFTSIndex() && !FtsHelpers::ftsIndexIsOldOrBad(bt);
        const bool stale = complete && fullTextIndexIsStale();
        if (complete && !stale)
            return true;
        if (cancel && cancel->loadRelaxed() != 0) {
            if (error)
                *error = QStringLiteral("已取消");
            return false;
        }
        try {
            // A stale (dictionary newer than index) or incomplete index must be
            // discarded first: makeFTSIndex() only rebuilds when it considers
            // the index missing.
            if (!complete || stale) {
                const QString oldPath = QString::fromStdString(bt->ftsIndexName());
                const QFileInfo oldInfo(oldPath);
                if (oldInfo.isDir())
                    QDir(oldPath).removeRecursively();
                else
                    QFile::remove(oldPath);
                QDir tempDir(oldPath + QStringLiteral("_temp"));
                if (tempDir.exists())
                    tempDir.removeRecursively();
            }
            // Persist the "full-index enabled" flag first: makeFTSIndex() bails
            // out with "User abort" when canFTS() is false.
            Metadata::saveFullIndex(bt->getContainingFolder().toStdString(),
                                    bt->getMetadataFileStem(), true);
            m_dict->setFtsEnabled(true);
            // Virtual call: the format implementation builds on a duplicate
            // instance and flips the "have FTS index" flag itself.
            QElapsedTimer timer;
            timer.start();
            QAtomicInt localCancel;
            QAtomicInt &cancelFlag = cancel ? *cancel : localCancel;

            // Large dictionaries: build N shards in parallel, then merge. The
            // engine's own path stays for small ones (merge overhead not worth it).
            int shards = 1;
            if ( qEnvironmentVariableIsSet( "AQUA_FTS_SHARDS" ) )
                shards = qEnvironmentVariableIntValue( "AQUA_FTS_SHARDS" );
            else {
                const qint64 articles = qint64( m_dict->getArticleCount() );
                if ( articles >= 60000 ) {
                    // Measured on 汉典 (463k articles): 4 shards = 2.3x faster than
                    // serial; 8 = 2.2x; 16 = 1.9x (shared dictionary index mutex +
                    // merge overhead dominate). Keep 4.
                    const int byArticles = int( articles / 100000 );
                    shards = qBound( 2, qMin( 4, qMax( 2, byArticles ) ), 4 );
                }
            }
            if ( shards > 1 && bt ) {
                QString shardError;
                if ( buildShardedFtsIndex( bt, shards, &cancelFlag, &shardError ) ) {
                    // Ref the engine's "index complete" flag; makeFTSIndex()
                    // returns immediately because the merged DB is valid.
                    m_dict->makeFTSIndex( cancelFlag );
                } else if ( shardError == QStringLiteral( "已取消" ) ) {
                    if ( error )
                        *error = shardError;
                    return false;
                } else {
                    fprintf( stderr, "[fts] sharded build failed (%s), falling back\n",
                             qUtf8Printable( shardError.isEmpty() ? QStringLiteral( "unknown" )
                                                                  : shardError ) );
                    m_dict->makeFTSIndex( cancelFlag );
                }
            } else {
                m_dict->makeFTSIndex( cancelFlag );
            }

            const qint64 elapsedMs = timer.elapsed();
            const size_t articles = m_dict->getArticleCount();
            const double rate = elapsedMs > 0 ? double(articles) * 1000.0 / double(elapsedMs) : 0;
            fprintf(stderr,
                    "[fts] built <%s>: %lld articles in %lld ms (%.0f articles/s)\n",
                    m_dict->getName().c_str(), (long long)articles, (long long)elapsedMs, rate);
            if (cancel && cancel->loadRelaxed() != 0) {
                if (error)
                    *error = QStringLiteral("已取消");
                return false;
            }
            return m_dict->haveFTSIndex();
        } catch (const std::exception &e) {
            if (error)
                *error = QString::fromUtf8(e.what());
            return false;
        }
    }

    QStringList fullText(const QString &query, int maxResults) const override
    {
        if (!m_dict || !m_dict->haveFTSIndex())
            return {};
        auto req = m_dict->getSearchResults(query, 0, false, false);
        if (!req)
            return {};
        waitFor(req.get());
        QStringList out;
        if (req->dataSize() < qint64(sizeof(QList<FTS::FtsHeadword> *)))
            return out;
        QList<FTS::FtsHeadword> *headwords = nullptr;
        try {
            req->getDataSlice(0, sizeof(headwords), &headwords);
            if (!headwords)
                return out;
            QList<FTS::FtsHeadword> copy;
            copy.swap(*headwords);
            delete headwords;
            for (const auto &h : copy) {
                out << h.headword;
                if (maxResults > 0 && out.size() >= maxResults)
                    break;
            }
        } catch (const std::exception &e) {
            fprintf(stderr, "[gdcore] fulltext error: %s\n", e.what());
        }
        return out;
    }

    QByteArray resource(const QString &name) const override
    {
        if (!m_dict)
            return {};
        try {
            auto req = m_dict->getResource(name.toStdString());
            if (!req)
                return {};
            waitFor(req.get());
            // getFullData() throws when the resource does not exist; probe the
            // size first and copy through getDataSlice instead.
            const qint64 size = req->dataSize();
            if (size <= 0)
                return {};
            QByteArray out(int(size), Qt::Uninitialized);
            req->getDataSlice(0, size_t(size), out.data());
            return out;
        } catch (const std::exception &) {
            return {};
        }
    }

private:
    sptr<Dictionary::Class> m_dict;
    std::string m_indicesDir;

    // can_FTS is only set from outside (upstream MainWindow does it); without it
    // makeFTSIndex() aborts with "User abort" and no dictionary ever reports an
    // index. Feed in permissive FTS parameters, then refresh the ready flag.
    void enableFtsAndRefreshFlag()
    {
        Config::FullTextSearch fts;
        fts.enabled = true;
        fts.maxDictionarySize = 0;
        fts.disabledTypes.clear();
        try {
            m_dict->setFTSParameters(fts);
        } catch (const std::exception &e) {
            fprintf(stderr, "[gdcore] setFTSParameters failed: %s\n", e.what());
        }
        refreshFtsFlag();
    }

    // Upstream only sets the "has full-text index" flag inside makeFTSIndex().
    // On a fresh process that flag starts false, so a dictionary whose index is
    // already on disk would look unindexed (and would be rebuilt on every
    // search). Re-run the cheap freshness check and let makeFTSIndex() ref() the
    // flag without doing any work.
    void refreshFtsFlag()
    {
        auto *bt = dynamic_cast<BtreeIndexing::BtreeDictionary *>(m_dict.get());
        if (!bt || m_dict->haveFTSIndex() || !m_dict->canFTS())
            return;
        const QString ftsPath = QString::fromStdString(bt->ftsIndexName());
        if (!QFileInfo(ftsPath).exists())
            return;
        try {
            if (Dictionary::needToRebuildIndex(m_dict->getDictionaryFilenames(), bt->ftsIndexName())
                || FtsHelpers::ftsIndexIsOldOrBad(bt))
                return; // stale: leave it to the explicit "build index" action
            QAtomicInt cancel;
            m_dict->makeFTSIndex(cancel);
        } catch (const std::exception &e) {
            fprintf(stderr, "[gdcore] fts flag refresh failed: %s\n", e.what());
        }
    }

    // Building the Xapian index does not flip the "have FTS index" flag; that is
    // only set when the dictionary is opened. Re-open after indexing.
    void reopen()
    {
        const auto files = m_dict->getDictionaryFilenames();
        if (files.empty())
            return;
        try {
            auto fresh = makeGdcoreSources({files.front()}, m_indicesDir);
            if (fresh.empty())
                return;
            auto *other = dynamic_cast<GdcoreSource *>(fresh.front().get());
            if (!other || !other->m_dict)
                return;
            m_dict = other->m_dict;
            const QString id = QString::fromStdString(m_dict->getId());
            if (!id.isEmpty())
                registry().insert(id, m_dict);
        } catch (const std::exception &e) {
            fprintf(stderr, "[gdcore] reopen failed: %s\n", e.what());
        }
    }
};

} // namespace

namespace {
bool pathIsAscii(const QString &path)
{
    for (const QChar c : path) {
        if (c.unicode() > 0x7f)
            return false;
    }
    return true;
}

// The EPWING EB library (eb_bind) only accepts native 8-bit paths and fails for
// CJK directory names. Create (once) an ASCII junction under the settings
// directory that points to the real book directory; junctions need no special
// privileges and work across volumes.
QString epwingAsciiBookDir(const QString &bookDir)
{
    if (pathIsAscii(bookDir))
        return bookDir;
#ifdef Q_OS_WIN
    const QString base = QFileInfo(aquaSettingsPath()).absolutePath()
        + QStringLiteral("/epwing-ascii");
    QDir().mkpath(base);
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(
        bookDir.toUtf8(), QCryptographicHash::Md5).toHex().left(16));
    const QString link = base + QStringLiteral("/book-") + hash;
    if (QFileInfo::exists(link + QStringLiteral("/CATALOGS")))
        return link;
    const QString nativeLink = QDir::toNativeSeparators(link);
    const QString nativeTarget = QDir::toNativeSeparators(bookDir);
    const int rc = QProcess::execute(QStringLiteral("cmd"),
                                     {QStringLiteral("/c"), QStringLiteral("mklink"),
                                      QStringLiteral("/J"), nativeLink, nativeTarget});
    if (rc == 0 && QFileInfo::exists(link + QStringLiteral("/CATALOGS")))
        return link;
#endif
    return QString();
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

    std::vector<std::string> mdx, bgl, epwing, xdxf, dictd, sdict;
    for (const auto &f : files) {
        const auto dot = f.find_last_of('.');
        const std::string ext = dot == std::string::npos ? std::string() : f.substr(dot + 1);
        const std::string base = QFileInfo(QString::fromStdString(f)).fileName().toLower().toStdString();
        if (base == "catalogs") {
            const QString bookDir = QFileInfo(QString::fromStdString(f)).absolutePath();
            const QString asciiDir = epwingAsciiBookDir(bookDir);
            const QString entry = (asciiDir.isEmpty() ? bookDir : asciiDir)
                + QStringLiteral("/CATALOGS");
            epwing.push_back(QDir::toNativeSeparators(entry).toStdString());
        }
        else if (ext == "mdx")
            mdx.push_back(f);
        else if (ext == "bgl")
            bgl.push_back(f);
        else if (ext == "ebz" || ext == "eb") {
            // EPWING is loaded per book directory via its "CATALOGS" file; find
            // it in the parent directories when a loose .ebz was passed.
            QFileInfo info(QString::fromStdString(f));
            QDir dir = info.dir();
            QString catalogs;
            for (int depth = 0; depth < 4 && !dir.isRoot(); ++depth) {
                const QString candidate = dir.filePath(QStringLiteral("CATALOGS"));
                if (QFileInfo::exists(candidate)) {
                    catalogs = candidate;
                    break;
                }
                dir = QDir(dir.filePath(QStringLiteral("..")));
            }
            if (!catalogs.isEmpty()) {
                const QString bookDir = QFileInfo(catalogs).absolutePath();
                const QString asciiDir = epwingAsciiBookDir(bookDir);
                if (!asciiDir.isEmpty()) {
                    const QString entry = asciiDir + QStringLiteral("/CATALOGS");
                    epwing.push_back(QDir::toNativeSeparators(entry).toStdString());
                } else {
                    epwing.push_back(f);
                }
            } else {
                epwing.push_back(f);
            }
        }
        else if (ext == "xdxf")
            xdxf.push_back(f);
        else if (ext == "index")
            dictd.push_back(f);
        else if (ext == "sdict")
            sdict.push_back(f);
    }

    auto collect = [&sources, &indicesDir](auto dicts) {
        for (auto &d : dicts)
            sources.push_back(std::make_shared<GdcoreSource>(d, indicesDir));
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
    // Keep the engine index next to the settings file so AQUA_SETTINGS can
    // isolate it (tests must not touch the real profile's index directory).
    const QString indexDir =
        QFileInfo(aquaSettingsPath()).absolutePath() + QStringLiteral("/gdcore-index");
    QDir().mkpath(indexDir);
    try {
        // The engine concatenates indicesDir + dictionaryId, so it must end with
        // a separator or the index DBs land next to (not inside) the directory.
        std::string indicesDir = (indexDir + QLatin1Char('/')).toStdString();
        auto sources = makeGdcoreSources({path.toStdString()}, indicesDir);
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
    try {
        auto req = it.value()->getResource(name.toStdString());
        if (!req)
            return {};
        waitFor(req.get());
        const qint64 size = req->dataSize();
        if (size <= 0)
            return {};
        QByteArray out(int(size), Qt::Uninitialized);
        req->getDataSlice(0, size_t(size), out.data());
        if (mime)
            *mime = mimeForName(name);
        return out;
    } catch (const std::exception &) {
        return {};
    }
}
