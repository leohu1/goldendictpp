#pragma once

#include <QAbstractListModel>
#include <QAtomicInt>
#include <QDateTime>
#include <QObject>
#include <QSettings>
#include <QStringList>
#include "bridge/settingspath.h"
#include <QVariantList>
#include <QVector>

#include <QAudioOutput>
#include <QBuffer>
#include <QMediaPlayer>

#include "dict/dictsource.h"

struct ArticleSection;

// DictLibrary — scans folders for StarDict dictionaries, owns their parsers,
// answers lookups, and doubles as the QML model for the dictionary chip bar and
// the settings > dictionary manager.
class DictLibrary : public QAbstractListModel
{
    Q_OBJECT

    Q_PROPERTY(int totalCount READ totalCount NOTIFY countChanged)
    Q_PROPERTY(int enabledCount READ enabledCount NOTIFY countChanged)
    // Dictionaries that are enabled AND inside the active group.
    Q_PROPERTY(int visibleDictCount READ visibleDictCount NOTIFY countChanged)
    Q_PROPERTY(int totalWords READ totalWords NOTIFY countChanged)
    Q_PROPERTY(QStringList folders READ folders NOTIFY countChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY countChanged)
    Q_PROPERTY(QString lastScanText READ lastScanText NOTIFY countChanged)
    // Incremented on every model-visible change; lets QML rebuild derived lists.
    Q_PROPERTY(int revision READ revision NOTIFY countChanged)
    Q_PROPERTY(int ftsReadyCount READ ftsReadyCount NOTIFY ftsStatusChanged)
    Q_PROPERTY(int ftsTotalCount READ ftsTotalCount NOTIFY ftsStatusChanged)
    Q_PROPERTY(bool ftsIndexing READ ftsIndexing NOTIFY ftsStatusChanged)
    Q_PROPERTY(QString ftsProgressText READ ftsProgressText NOTIFY ftsStatusChanged)
    Q_PROPERTY(QStringList groupNames READ groupNames NOTIFY groupsChanged)
    Q_PROPERTY(QString activeGroup READ activeGroup WRITE setActiveGroup NOTIFY activeGroupChanged)
    // Background dictionary scan (add/remove folder no longer blocks the UI).
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(QString scanStatus READ scanStatus NOTIFY scanningChanged)
    // Regenerable caches (headword lists for regex/fuzzy/semantic + FTS index).
    Q_PROPERTY(QString headwordCacheText READ headwordCacheText NOTIFY countChanged)
    Q_PROPERTY(QString fullTextIndexText READ fullTextIndexText NOTIFY countChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        ColorKeyRole,
        EnabledRole,
        WordCountRole,
        PathRole,
        SizeRole,
        FolderRole,
        DescriptionRole,
    };

    explicit DictLibrary(QObject *parent = nullptr);

    // QAbstractListModel
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int totalCount() const;
    int enabledCount() const;
    int visibleDictCount() const;
    int totalWords() const;
    int revision() const { return m_revision; }
    QStringList folders() const { return m_folders; }
    QString lastError() const { return m_lastError; }
    QString lastScanText() const;

    Q_INVOKABLE void addFolder(const QString &path);
    Q_INVOKABLE void removeFolder(const QString &path);
    Q_INVOKABLE void removeFolderAt(int index);
    Q_INVOKABLE void rescan();
    // Starts the folder scan on a worker thread; progress via scanning/
    // scanStatus. A request during a running scan is coalesced.
    Q_INVOKABLE void rescanAsync();
    Q_INVOKABLE void cancelScan();
    Q_INVOKABLE void clearHeadwordCache();
    QString headwordCacheText() const;
    QString fullTextIndexText() const;
    bool scanning() const { return m_scanning; }
    QString scanStatus() const { return m_scanStatus; }
    Q_INVOKABLE void toggle(int row);
    Q_INVOKABLE void setEnabled(int row, bool enabled);
    Q_INVOKABLE void setAllEnabled(bool enabled);

    // Shell helpers for the manager UI.
    Q_INVOKABLE void openFolder(const QString &path);
    Q_INVOKABLE void openDictionaryFolder(int row);
    Q_INVOKABLE void reloadDictionary(int row);
    Q_INVOKABLE int dictionaryCountInFolder(const QString &folder) const;

    // Full-text search: build Xapian indexes in the background, then query them.
    int ftsReadyCount() const;
    int ftsTotalCount() const;
    bool ftsIndexing() const { return m_ftsIndexing; }
    QString ftsProgressText() const { return m_ftsProgressText; }
    Q_INVOKABLE void buildFullTextIndexes();
    // Aborts the running background build after the current dictionary.
    Q_INVOKABLE void cancelFullTextIndexing();
    // Returns [{ dict: QString, word: QString }] across all indexed dictionaries.
    Q_INVOKABLE QVariantList fullTextSearch(const QString &query, int maxPerDict = 100);
    // Headword queries: regex (`re:`/`regex:` prefix) and fuzzy (typo tolerant).
    // Both return [{ dict, colorKey, words: [...] }] like fullTextSearch().
    Q_INVOKABLE QVariantList regexSearch(const QString &pattern, int maxPerDict = 60);
    Q_INVOKABLE QVariantList fuzzySearch(const QString &word, int maxPerDict = 30);
    // Headword sample used to build the optional semantic vector index.
    Q_INVOKABLE QStringList semanticVocabulary(int maxTotal = 60000) const;
    // Headwords of one dictionary (used by the results page grouping).
    Q_INVOKABLE QStringList fullTextForDictionary(int row, const QString &query, int max = 100) const;

    // Diagnostics: how many resource references do the articles of `word` carry,
    // and how many of them resolve through MDD? Used by AQUA_MDD_PROBE.
    Q_INVOKABLE QVariantMap mddStats(const QString &word, int maxSamples = 12);

    // Diagnostics: classify every article hyperlink of `word` using the same
    // resolver the UI uses (AQUA_LINK_PROBE).
    Q_INVOKABLE QVariantMap linkStats(const QString &word, int maxSamples = 20);

    // ---- dictionary groups (persisted in settings.ini) ----
    QStringList groupNames() const;
    QString activeGroup() const { return m_activeGroup; }
    void setActiveGroup(const QString &name);
    Q_INVOKABLE int groupCount(const QString &name) const;
    Q_INVOKABLE void createGroup(const QString &name);
    Q_INVOKABLE void deleteGroup(const QString &name);
    Q_INVOKABLE QStringList groupMembers(const QString &name) const;
    Q_INVOKABLE void setGroupMember(const QString &name, const QString &path, bool member);
    Q_INVOKABLE QStringList dictionaryPaths() const;
    Q_INVOKABLE QString dictionaryPathAt(int row) const;
    // Chip drag reordering.
    Q_INVOKABLE void moveDictionary(int from, int to);

    // Plays an article sound link (sound://x.mp3, snd://, gdau://<id>/path).
    // Resolves the bytes from the owning dictionary's .mdd. Returns false when
    // nothing could be played.
    Q_INVOKABLE bool playArticleSound(const QString &url);
    // Find and play the pronunciation of `word` in the first dictionary that has
    // one (sound://, snd://, gdau:// or a bare MDD audio path).
    Q_INVOKABLE bool playWordSound(const QString &word);
    // Cached audio availability. Unknown URLs are hidden immediately and probed
    // on a worker thread; audioProbeFinished() asks the view to re-render.
    Q_INVOKABLE bool audioAvailable(const QString &url) const;
    Q_INVOKABLE bool audioAvailabilityKnown(const QString &url) const;
    // Last playback diagnostics ("status=… error=… pos=…") for debugging audio.
    Q_INVOKABLE QString audioDebugInfo() const;
    // [{ id, name, isDefault }] — audio output devices the user can pick from.
    Q_INVOKABLE QVariantList audioDevices() const;
    // Play a synthesized 440 Hz tone through the selected device and report the
    // sink state ("device=… state=… error=…"). Used by the settings test button
    // to prove that the audio endpoint really opens.
    Q_INVOKABLE QString playTestTone();
    // Windows endpoint state for the current device: "muted=0 volume=0.80".
    Q_INVOKABLE QString audioEndpointStatus() const;
    // Unmute + set 100% volume on the current endpoint (used by the test button).
    Q_INVOKABLE bool ensureEndpointAudible();
    Q_INVOKABLE void setAudioDevice(const QString &id);
    Q_INVOKABLE QString audioDevice() const;
    // [{ dict: QString, text: QString }] short plain-text glosses for a single
    // word, used by the translation view. `maxDicts` limits how many dictionaries
    // contribute.
    Q_INVOKABLE QVariantList glossesFor(const QString &word, int maxDicts = 2) const;
    // True when some enabled dictionary has exactly this headword (used by the
    // translation view's maximum-matching segmenter).
    Q_INVOKABLE bool containsWord(const QString &word) const;
    Q_INVOKABLE QString dictionaryPathInFolder(const QString &folder) const;
    Q_INVOKABLE QVariantList items(const QString &filter) const;
    Q_INVOKABLE QString defaultFolder() const;

    // Engine surface
    QVector<ArticleSection> lookup(const QString &word, int maxPerDict = 4) const;
    // Exact-match lookup (one spelling), used by lookup() for each query variant.
    QVector<ArticleSection> lookupExact(const QString &word, int maxPerDict = 4) const;
    QStringList suggestions(const QString &prefix, int max = 6) const;

    // Whether at least one real dictionary is loaded.
    bool hasDicts() const { return !m_dicts.isEmpty(); }

signals:
    void ftsStatusChanged();
    void groupsChanged();
    void activeGroupChanged();
    void scanningChanged();
    void countChanged();
    // Emitted once when the endpoint volume is too low to hear 0.5 s audio.
    void audioVolumeWarning(const QString &message);
    void audioPlaybackFailed(const QString &message);
    void audioProbeFinished();
    void audioPlaybackStarted(const QString &message);

private:
    bool startPlayback(const QByteArray &data);
    // Decode the clip with QAudioDecoder and push PCM straight into a QAudioSink
    // (the same path that the "test sound" button proved audible). Falls back to
    // QMediaPlayer when decoding fails.
    bool playPcmViaSink(const QByteArray &data);
    void stopPcmPlayback();
    QString m_lastPlaybackReport;
public:
    Q_INVOKABLE QString lastPlaybackReport() const { return m_lastPlaybackReport; }
private:
    // Availability cache: url -> has bytes. Probes run off the UI thread.
    mutable QHash<QString, bool> m_audioCache;
    mutable QSet<QString> m_audioProbing;
    bool probeAudioData(const QString &url) const;
    QString m_audioError;
    int m_audioStatus = -1;
    QString m_audioDeviceId;
    std::unique_ptr<QMediaPlayer> m_player;
    std::unique_ptr<QAudioOutput> m_audioOutput;
    std::unique_ptr<QBuffer> m_audioBuffer;
    QHash<QString, QStringList> m_groups;
    QString m_activeGroup;
    bool m_ftsIndexing = false;
    QAtomicInt m_ftsCancel;
    QString m_ftsProgressText;
    struct DictHandle
    {
        QString ifoPath;
        QString name;
        QString colorKey;
        bool enabled = true;
        bool valid = false;
        qint64 fileSize = 0;
        QString formatId; // "stardict" / "mdict" / "dsl" / "xdxf" / "dictd"
        std::shared_ptr<DictSource> source;
    };

    bool loadHandle(DictHandle &handle, QStringList *errors);
    void commitScanResult(QVector<DictHandle> loaded, const QStringList &errors,
                          int generation);
    int indexOfSource(const std::shared_ptr<DictSource> &source) const;
    bool visibleInGroup(const DictHandle &handle) const;
    void applySavedOrder();
    void persist();
    void bumpRevision();

    QStringList m_folders;
    QVector<DictHandle> m_dicts;
    QString m_lastError;
    int m_revision = 0;
    QDateTime m_lastScan;
    QSettings m_settings{aquaSettingsPath(), QSettings::IniFormat};
    QAtomicInt m_scanCancel;
    QAtomicInt m_scanPending;
    bool m_scanning = false;
    QString m_scanStatus;
    int m_scanGeneration = 0;
};
