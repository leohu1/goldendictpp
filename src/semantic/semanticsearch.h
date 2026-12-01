#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class DictLibrary;

// SemanticSearch — optional "semantic search" package.
//
// Offline provider: a quantized multilingual MiniLM in ONNX (WordPiece tokenizer
// + ONNX Runtime, both loaded from the optional model directory at runtime, so
// the base application has no hard dependency on them).
// Online provider: any OpenAI-compatible /embeddings endpoint, prepared so other
// vector services can be plugged in through settings.
//
// The index is a small int8 vector table over selected dictionary headwords; it
// is built on demand and stored next to the settings file.
class SemanticSearch : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString provider READ provider WRITE setProvider NOTIFY configChanged)
    Q_PROPERTY(QString modelDir READ modelDir WRITE setModelDir NOTIFY configChanged)
    Q_PROPERTY(QString endpoint READ endpoint WRITE setEndpoint NOTIFY configChanged)
    Q_PROPERTY(QString apiKey READ apiKey WRITE setApiKey NOTIFY configChanged)
    Q_PROPERTY(QString remoteModel READ remoteModel WRITE setRemoteModel NOTIFY configChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(int wordCount READ wordCount NOTIFY statusChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY statusChanged)
    Q_PROPERTY(int progress READ progress NOTIFY statusChanged)
    Q_PROPERTY(bool testing READ testing NOTIFY statusChanged)
    // Last detailed status/error message (also used by 'test connection').
    Q_PROPERTY(QString message READ lastMessage NOTIFY statusChanged)
    Q_PROPERTY(QString indexInfo READ indexInfo NOTIFY statusChanged)

public:
    explicit SemanticSearch(DictLibrary *library, QObject *parent = nullptr);
    ~SemanticSearch() override;

    QString provider() const;
    void setProvider(const QString &provider);
    QString modelDir() const;
    void setModelDir(const QString &dir);
    QString endpoint() const;
    void setEndpoint(const QString &endpoint);
    QString apiKey() const;
    void setApiKey(const QString &key);
    QString remoteModel() const;
    void setRemoteModel(const QString &model);

    QString statusText() const;
    int wordCount() const;
    bool busy() const;
    bool ready() const;

    // Build the word/vector index in the background.
    Q_INVOKABLE void buildIndex();
    // Aborts an in-flight build (partial results are discarded).
    Q_INVOKABLE void cancel();
    // Runs a small embedding request against the configured provider and
    // reports the result through message/statusText.
    Q_INVOKABLE void testConnection();
    Q_INVOKABLE void clearIndex();
    QString indexInfo() const;
    bool testing() const;
    int progress() const;
    // Returns the closest words for a natural-language (or single word) query.
    Q_INVOKABLE QStringList search(const QString &text, int max = 30);
    // Last detailed status/error message (diagnostics).
    Q_INVOKABLE QString lastMessage() const;

    // Test hooks / diagnostics.
    void setVocabularyLimit(int limit) { m_vocabularyLimit = limit; }

signals:
    void configChanged();
    void statusChanged();

private:
    struct Impl;
    Impl *d = nullptr;
    DictLibrary *m_library = nullptr;
    int m_vocabularyLimit = 60000;

    void setStatus(const QString &text);
    void loadSettings();
    void saveSetting(const QString &key, const QString &value);
};
