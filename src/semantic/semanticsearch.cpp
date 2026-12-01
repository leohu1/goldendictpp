#include "semanticsearch.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibrary>
#include <QMutex>
#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QTimer>
#include <QThread>
#include <QtConcurrent>

#include <cmath>
#include <cstdio>

#include "bridge/settingspath.h"
#include "core/dictlibrary.h"
#include "onnxruntime_c_api.h"

namespace {

QString semanticDataDir()
{
    const QString dir =
        QFileInfo(aquaSettingsPath()).absolutePath() + QStringLiteral("/semantic");
    QDir().mkpath(dir);
    return dir;
}

QString settingValue(const QString &key, const QString &def = QString())
{
    QSettings settings(aquaSettingsPath(), QSettings::IniFormat);
    return settings.value(key, def).toString();
}

void storeSetting(const QString &key, const QString &value)
{
    QSettings settings(aquaSettingsPath(), QSettings::IniFormat);
    settings.setValue(key, value);
    settings.sync();
}

bool isCjk(QChar c)
{
    const ushort u = c.unicode();
    return (u >= 0x3400 && u <= 0x4DBF) || (u >= 0x4E00 && u <= 0x9FFF)
        || (u >= 0xF900 && u <= 0xFAFF) || (u >= 0x3040 && u <= 0x30FF);
}

// ---------------------------------------------------------------- tokenizer
// Supports both tokenizer.json variants used by sentence-transformers exports:
//  - WordPiece (BERT-style, vocab object, ## continuations)
//  - Unigram (XLM-R/SentencePiece, vocab array, Viterbi segmentation, ▁ marker)
class TextTokenizer
{
public:
    bool load(const QString &tokenizerPath, QString *error)
    {
        QFile file(tokenizerPath);
        if (!file.open(QIODevice::ReadOnly)) {
            if (error)
                *error = QStringLiteral("无法读取 tokenizer.json");
            return false;
        }
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
        if (!doc.isObject()) {
            if (error)
                *error = QStringLiteral("tokenizer.json 格式错误：%1").arg(parseError.errorString());
            return false;
        }
        m_root = doc.object();
        const QJsonObject model = m_root.value(QStringLiteral("model")).toObject();
        const QString type = model.value(QStringLiteral("type")).toString();
        if (type == QLatin1String("WordPiece")) {
            m_mode = Mode::WordPiece;
            const QJsonObject vocab = model.value(QStringLiteral("vocab")).toObject();
            for (auto it = vocab.begin(); it != vocab.end(); ++it)
                m_vocab.insert(it.key(), it.value().toInt());
        } else if (type == QLatin1String("Unigram")) {
            m_mode = Mode::Unigram;
            const QJsonArray vocab = model.value(QStringLiteral("vocab")).toArray();
            for (int i = 0; i < vocab.size(); ++i) {
                const QJsonArray item = vocab.at(i).toArray();
                if (item.size() < 2)
                    continue;
                const QString piece = item.at(0).toString();
                m_vocab.insert(piece, i);
                m_scores.insert(piece, float(item.at(1).toDouble()));
                m_maxPieceLen = qMax(m_maxPieceLen, piece.size());
            }
            m_maxPieceLen = qMin(m_maxPieceLen, 16);
        } else {
            if (error)
                *error = QStringLiteral("不支持的 tokenizer 类型：%1").arg(type);
            return false;
        }
        if (m_vocab.isEmpty()) {
            if (error)
                *error = QStringLiteral("tokenizer.json 词表为空");
            return false;
        }
        const QJsonArray added = m_root.value(QStringLiteral("added_tokens")).toArray();
        for (const QJsonValue &value : added) {
            const QJsonObject token = value.toObject();
            const QString content = token.value(QStringLiteral("content")).toString();
            const int id = token.value(QStringLiteral("id")).toInt(-1);
            if (id < 0)
                continue;
            if (content == QLatin1String("<s>"))
                m_cls = id;
            else if (content == QLatin1String("</s>"))
                m_sep = id;
            else if (content == QLatin1String("<pad>"))
                m_pad = id;
            else if (content == QLatin1String("<unk>"))
                m_unk = id;
        }
        return true;
    }

    void encode(const QString &text, QVector<qint64> &ids, QVector<qint64> &mask,
                int maxLen = 128) const
    {
        QVector<qint64> pieces;
        pieces.append(m_cls);
        const QString normalized = normalize(text);
        if (m_mode == Mode::Unigram) {
            for (int id : unigram(normalized))
                pieces.append(id);
        } else {
            for (const QString &chunk : normalized.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
                for (int id : wordPiece(chunk))
                    pieces.append(id);
            }
        }
        pieces.append(m_sep);
        ids = QVector<qint64>(maxLen, m_pad);
        mask = QVector<qint64>(maxLen, 0);
        const int n = qMin(maxLen, pieces.size());
        for (int i = 0; i < n; ++i) {
            ids[i] = pieces.at(i);
            mask[i] = 1;
        }
    }

private:
    enum class Mode { WordPiece, Unigram };

    QString normalize(const QString &text) const
    {
        QString out = text.normalized(QString::NormalizationForm_KC);
        if (m_mode == Mode::WordPiece) {
            // strip combining marks for accent-insensitive matching
            out = out.normalized(QString::NormalizationForm_KD);
            QString stripped;
            stripped.reserve(out.size());
            for (const QChar c : out) {
                if (c.category() == QChar::Mark_NonSpacing
                    || c.category() == QChar::Mark_SpacingCombining
                    || c.category() == QChar::Mark_Enclosing)
                    continue;
                stripped.append(c);
            }
            out = stripped.normalized(QString::NormalizationForm_KC).toLower();
            QString spaced;
            spaced.reserve(out.size() + 16);
            for (const QChar c : out) {
                if (c.isSpace()) {
                    spaced.append(QLatin1Char(' '));
                } else if (isCjk(c) || c.category() == QChar::Punctuation_Other
                           || c.category() == QChar::Symbol_Currency) {
                    spaced.append(QLatin1Char(' '));
                    spaced.append(c);
                    spaced.append(QLatin1Char(' '));
                } else {
                    spaced.append(c);
                }
            }
            return spaced;
        }
        // Unigram (SentencePiece Metaspace): spaces become ▁, prepend one.
        out.replace(QLatin1Char(' '), QChar(0x2581));
        return QString(QChar(0x2581)) + out;
    }

    QVector<int> charIds(const QString &text) const
    {
        QVector<int> ids;
        ids.reserve(text.size());
        for (const QChar c : text) {
            const auto it = m_vocab.constFind(QString(c));
            ids.append(it == m_vocab.constEnd() ? m_unk : it.value());
        }
        return ids;
    }

    QVector<int> unigram(const QString &text) const
    {
        const int n = text.size();
        const float negInf = -1e9f;
        QVector<float> best(n + 1, negInf);
        QVector<int> from(n + 1, -1);
        QVector<int> pieceEnd(n + 1, -1);
        best[0] = 0.0f;
        for (int i = 0; i < n; ++i) {
            if (best[i] <= negInf / 2)
                continue;
            const int maxLen = qMin(m_maxPieceLen, n - i);
            for (int len = 1; len <= maxLen; ++len) {
                const QString piece = text.mid(i, len);
                const auto it = m_scores.constFind(piece);
                if (it == m_scores.constEnd())
                    continue;
                const float score = best[i] + it.value();
                if (score > best[i + len]) {
                    best[i + len] = score;
                    from[i + len] = i;
                    pieceEnd[i + len] = len;
                }
            }
        }
        QVector<int> ids;
        if (from[n] < 0)
            return charIds(text);
        int pos = n;
        while (pos > 0) {
            const int start = from[pos];
            if (start < 0) {
                ids.prepend(m_unk);
                pos -= 1;
                continue;
            }
            const QString piece = text.mid(start, pieceEnd[pos]);
            const auto it = m_vocab.constFind(piece);
            ids.prepend(it == m_vocab.constEnd() ? m_unk : it.value());
            pos = start;
        }
        return ids;
    }

    QVector<int> wordPiece(const QString &chunk) const
    {
        QVector<int> ids;
        const int maxChars = 32;
        int start = 0;
        while (start < chunk.size()) {
            int end = qMin(chunk.size(), start + maxChars);
            bool matched = false;
            while (end > start) {
                QString piece = chunk.mid(start, end - start);
                if (start > 0)
                    piece.prepend(QStringLiteral("##"));
                const auto it = m_vocab.constFind(piece);
                if (it != m_vocab.constEnd()) {
                    ids.append(it.value());
                    start = end;
                    matched = true;
                    break;
                }
                --end;
            }
            if (!matched) {
                ids.append(m_unk);
                ++start;
            }
        }
        return ids;
    }

    QJsonObject m_root;
    Mode m_mode = Mode::WordPiece;
    QHash<QString, int> m_vocab;
    QHash<QString, float> m_scores;
    int m_maxPieceLen = 1;
    int m_cls = 0;
    int m_sep = 2;
    int m_pad = 1;
    int m_unk = 3;
};

// ---------------------------------------------------------------- providers
class EmbeddingProvider
{
public:
    virtual ~EmbeddingProvider() = default;
    virtual bool isAvailable() const = 0;
    virtual QString description() const = 0;
    virtual bool embed(const QStringList &texts, QVector<QVector<float>> &out,
                       QString *error) = 0;
};

class LocalOnnxProvider : public EmbeddingProvider
{
public:
    explicit LocalOnnxProvider(const QString &modelDir)
        : m_dir(modelDir)
    {
        QString error;
        m_available = init(&error);
        if (!m_available)
            m_error = error;
    }

    ~LocalOnnxProvider() override
    {
        if (m_api) {
            if (m_session)
                m_api->ReleaseSession(m_session);
            if (m_options)
                m_api->ReleaseSessionOptions(m_options);
            if (m_env)
                m_api->ReleaseEnv(m_env);
        }
        if (m_lib)
            m_lib->unload();
    }

    bool isAvailable() const override { return m_available; }
    QString description() const override
    {
        return m_available ? QStringLiteral("离线 ONNX 模型") : m_error;
    }

    bool embed(const QStringList &texts, QVector<QVector<float>> &out,
               QString *error) override
    {
        if (!m_available) {
            if (error)
                *error = m_error;
            return false;
        }
        if (texts.isEmpty())
            return true;
        // Batch all texts in one ONNX run: padding to the longest sequence and
        // pooling per item is ~10-20x faster than one run per word.
        const int count = texts.size();
        QVector<QVector<qint64>> allIds;
        QVector<QVector<qint64>> allMasks;
        int maxLen = 8;
        for (const QString &text : texts) {
            QVector<qint64> ids, mask;
            m_tokenizer.encode(text, ids, mask, 128);
            maxLen = qMax(maxLen, ids.size());
            allIds.append(ids);
            allMasks.append(mask);
        }
        QVector<qint64> idsBatch(count * maxLen, 0);
        QVector<qint64> maskBatch(count * maxLen, 0);
        for (int i = 0; i < count; ++i) {
            for (int j = 0; j < maxLen; ++j) {
                idsBatch[i * maxLen + j] = allIds.at(i).value(j, 0);
                maskBatch[i * maxLen + j] = allMasks.at(i).value(j, 0);
            }
        }
        const qint64 shape[2] = {count, maxLen};
        OrtMemoryInfo *memInfo = nullptr;
        if (m_api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &memInfo) != nullptr) {
            if (error)
                *error = QStringLiteral("创建内存信息失败");
            return false;
        }
        OrtValue *inputIds = nullptr;
        OrtValue *attention = nullptr;
        const size_t bytes = size_t(idsBatch.size()) * sizeof(qint64);
        m_api->CreateTensorWithDataAsOrtValue(memInfo, idsBatch.data(), bytes, shape, 2,
                                              ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, &inputIds);
        m_api->CreateTensorWithDataAsOrtValue(memInfo, maskBatch.data(), bytes, shape, 2,
                                              ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, &attention);
        QVector<qint64> tokenTypes(maskBatch.size(), 0);
        OrtValue *tokenTypeValue = nullptr;
        if (m_tokenTypeIndex >= 0)
            m_api->CreateTensorWithDataAsOrtValue(memInfo, tokenTypes.data(), bytes, shape, 2,
                                                  ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64,
                                                  &tokenTypeValue);
        QVector<const char *> inputNames;
        QVector<const OrtValue *> inputValues;
        inputNames.append(m_inputIdsName.constData());
        inputValues.append(inputIds);
        inputNames.append(m_attentionName.constData());
        inputValues.append(attention);
        if (tokenTypeValue) {
            inputNames.append(m_tokenTypeName.constData());
            inputValues.append(tokenTypeValue);
        }
        const char *outputName = m_outputName.constData();
        OrtValue *output = nullptr;
        const OrtStatus *status =
            m_api->Run(m_session, nullptr, inputNames.constData(), inputValues.constData(),
                       size_t(inputNames.size()), &outputName, 1, &output);
        if (status) {
            if (error)
                *error = QString::fromUtf8(m_api->GetErrorMessage(status));
            m_api->ReleaseStatus(const_cast<OrtStatus *>(status));
            m_api->ReleaseMemoryInfo(memInfo);
            if (inputIds)
                m_api->ReleaseValue(inputIds);
            if (attention)
                m_api->ReleaseValue(attention);
            if (tokenTypeValue)
                m_api->ReleaseValue(tokenTypeValue);
            return false;
        }
        float *data = nullptr;
        m_api->GetTensorMutableData(output, reinterpret_cast<void **>(&data));
        OrtTensorTypeAndShapeInfo *info = nullptr;
        m_api->GetTensorTypeAndShape(output, &info);
        size_t dimCount = 0;
        m_api->GetDimensionsCount(info, &dimCount);
        QVector<qint64> dims(dimCount);
        m_api->GetDimensions(info, dims.data(), dimCount);
        m_api->ReleaseTensorTypeAndShapeInfo(info);
        const int hidden = int(dims.value(2, 384));
        out.clear();
        out.reserve(count);
        for (int i = 0; i < count; ++i) {
            QVector<float> vec(hidden, 0.0f);
            float maskSum = 0.0f;
            for (int t = 0; t < maxLen; ++t) {
                const float m = float(maskBatch[i * maxLen + t]);
                if (m <= 0.0f)
                    continue;
                maskSum += m;
                const float *row = data + (size_t(i) * maxLen + t) * hidden;
                for (int h = 0; h < hidden; ++h)
                    vec[h] += row[h] * m;
            }
            if (maskSum > 0.0f) {
                float norm = 0.0f;
                for (int h = 0; h < hidden; ++h) {
                    vec[h] /= maskSum;
                    norm += vec[h] * vec[h];
                }
                norm = std::sqrt(norm);
                if (norm > 0.0f) {
                    for (int h = 0; h < hidden; ++h)
                        vec[h] /= norm;
                }
            }
            out.append(vec);
        }
        m_api->ReleaseValue(output);
        m_api->ReleaseMemoryInfo(memInfo);
        if (inputIds)
            m_api->ReleaseValue(inputIds);
        if (attention)
            m_api->ReleaseValue(attention);
        if (tokenTypeValue)
            m_api->ReleaseValue(tokenTypeValue);
        return true;
    }

    bool init(QString *error)
    {
        const QDir dir(m_dir);
        QString modelPath = dir.filePath(QStringLiteral("model_quantized.onnx"));
        if (!QFileInfo::exists(modelPath))
            modelPath = dir.filePath(QStringLiteral("model.onnx"));
        const QString tokenizerPath = dir.filePath(QStringLiteral("tokenizer.json"));
        if (!QFileInfo::exists(modelPath) || !QFileInfo::exists(tokenizerPath)) {
            if (error)
                *error = QStringLiteral("模型目录缺少 model_quantized.onnx / tokenizer.json");
            return false;
        }
        QString loadError;
        if (!m_tokenizer.load(tokenizerPath, &loadError)) {
            if (error)
                *error = loadError;
            return false;
        }
        QStringList candidates = {dir.filePath(QStringLiteral("onnxruntime.dll"))};
        candidates << QCoreApplication::applicationDirPath() + QStringLiteral("/onnxruntime.dll");
        for (const QString &candidate : candidates) {
            if (!QFileInfo::exists(candidate))
                continue;
            m_lib = new QLibrary(candidate);
            if (m_lib->load())
                break;
            delete m_lib;
            m_lib = nullptr;
        }
        if (!m_lib) {
            if (error)
                *error = QStringLiteral("未找到 onnxruntime.dll（放在模型目录或程序目录）");
            return false;
        }
        auto getApiBase = reinterpret_cast<const OrtApiBase *(*)()>(
            m_lib->resolve("OrtGetApiBase"));
        if (!getApiBase) {
            if (error)
                *error = QStringLiteral("onnxruntime.dll 缺少 OrtGetApiBase");
            return false;
        }
        m_api = getApiBase()->GetApi(ORT_API_VERSION);
        if (!m_api) {
            if (error)
                *error = QStringLiteral("ONNX Runtime API 版本不匹配");
            return false;
        }
        const std::wstring modelPathW = modelPath.toStdWString();
        if (m_api->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "aqua-semantic", &m_env) != nullptr) {
            if (error)
                *error = QStringLiteral("创建 ONNX 环境失败");
            return false;
        }
        if (m_api->CreateSessionOptions(&m_options) != nullptr) {
            if (error)
                *error = QStringLiteral("创建 ONNX 会话选项失败");
            return false;
        }
        m_api->SetIntraOpNumThreads(m_options, 2);
        m_api->SetSessionGraphOptimizationLevel(m_options, ORT_ENABLE_ALL);
        if (m_api->CreateSession(m_env, modelPathW.c_str(), m_options, &m_session) != nullptr) {
            if (error)
                *error = QStringLiteral("加载 ONNX 模型失败");
            return false;
        }
        OrtAllocator *allocator = nullptr;
        m_api->GetAllocatorWithDefaultOptions(&allocator);
        size_t inputCount = 0;
        m_api->SessionGetInputCount(m_session, &inputCount);
        for (size_t i = 0; i < inputCount; ++i) {
            char *name = nullptr;
            m_api->SessionGetInputName(m_session, i, allocator, &name);
            const QString inputName = QString::fromUtf8(name);
            m_api->AllocatorFree(allocator, name);
            if (inputName == QLatin1String("input_ids"))
                m_inputIdsIndex = int(i);
            else if (inputName == QLatin1String("attention_mask"))
                m_attentionIndex = int(i);
            else if (inputName == QLatin1String("token_type_ids"))
                m_tokenTypeIndex = int(i);
        }
        size_t outputCount = 0;
        m_api->SessionGetOutputCount(m_session, &outputCount);
        if (outputCount < 1) {
            if (error)
                *error = QStringLiteral("模型没有输出");
            return false;
        }
        char *outName = nullptr;
        m_api->SessionGetOutputName(m_session, 0, allocator, &outName);
        m_outputName = QByteArray(outName);
        m_api->AllocatorFree(allocator, outName);
        m_available = true;
        return true;
    }

    bool embedOne(const QString &text, QVector<float> &result, QString *error)
    {
        QVector<qint64> ids;
        QVector<qint64> mask;
        m_tokenizer.encode(text, ids, mask, 128);
        const qint64 seq = ids.size();
        const qint64 shape[2] = {1, seq};

        OrtMemoryInfo *memInfo = nullptr;
        if (m_api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &memInfo) != nullptr) {
            if (error)
                *error = QStringLiteral("创建内存信息失败");
            return false;
        }
        OrtValue *inputIds = nullptr;
        OrtValue *attention = nullptr;
        const size_t bytes = size_t(ids.size()) * sizeof(qint64);
        m_api->CreateTensorWithDataAsOrtValue(memInfo, ids.data(), bytes, shape, 2,
                                              ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, &inputIds);
        m_api->CreateTensorWithDataAsOrtValue(memInfo, mask.data(), bytes, shape, 2,
                                              ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, &attention);
        QVector<qint64> tokenTypes(mask.size(), 0);
        OrtValue *tokenTypeValue = nullptr;
        if (m_tokenTypeIndex >= 0)
            m_api->CreateTensorWithDataAsOrtValue(memInfo, tokenTypes.data(), bytes, shape, 2,
                                                  ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64,
                                                  &tokenTypeValue);

        QVector<const char *> inputNames;
        QVector<const OrtValue *> inputValues;
        inputNames.append(m_inputIdsName.constData());
        inputValues.append(inputIds);
        inputNames.append(m_attentionName.constData());
        inputValues.append(attention);
        if (tokenTypeValue) {
            inputNames.append(m_tokenTypeName.constData());
            inputValues.append(tokenTypeValue);
        }
        const char *outputName = m_outputName.constData();
        OrtValue *output = nullptr;
        const OrtStatus *status =
            m_api->Run(m_session, nullptr, inputNames.constData(), inputValues.constData(),
                       size_t(inputNames.size()), &outputName, 1, &output);
        if (status) {
            if (error)
                *error = QString::fromUtf8(m_api->GetErrorMessage(status));
            m_api->ReleaseStatus(const_cast<OrtStatus *>(status));
            m_api->ReleaseMemoryInfo(memInfo);
            if (inputIds)
                m_api->ReleaseValue(inputIds);
            if (attention)
                m_api->ReleaseValue(attention);
            if (tokenTypeValue)
                m_api->ReleaseValue(tokenTypeValue);
            return false;
        }
        float *data = nullptr;
        m_api->GetTensorMutableData(output, reinterpret_cast<void **>(&data));
        OrtTensorTypeAndShapeInfo *info = nullptr;
        m_api->GetTensorTypeAndShape(output, &info);
        size_t dimCount = 0;
        m_api->GetDimensionsCount(info, &dimCount);
        QVector<qint64> dims(dimCount);
        m_api->GetDimensions(info, dims.data(), dimCount);
        m_api->ReleaseTensorTypeAndShapeInfo(info);
        const int hidden = int(dims.value(2, 384));
        result = QVector<float>(hidden, 0.0f);
        float maskSum = 0.0f;
        for (int t = 0; t < int(seq); ++t) {
            const float m = float(mask.at(t));
            if (m <= 0.0f)
                continue;
            maskSum += m;
            for (int h = 0; h < hidden; ++h)
                result[h] += data[size_t(t) * hidden + h] * m;
        }
        if (maskSum > 0.0f) {
            float norm = 0.0f;
            for (int h = 0; h < hidden; ++h) {
                result[h] /= maskSum;
                norm += result[h] * result[h];
            }
            norm = std::sqrt(norm);
            if (norm > 0.0f) {
                for (int h = 0; h < hidden; ++h)
                    result[h] /= norm;
            }
        }
        m_api->ReleaseValue(output);
        m_api->ReleaseMemoryInfo(memInfo);
        if (inputIds)
            m_api->ReleaseValue(inputIds);
        if (attention)
            m_api->ReleaseValue(attention);
        if (tokenTypeValue)
            m_api->ReleaseValue(tokenTypeValue);
        return true;
    }

    QString m_dir;
    QString m_error;
    bool m_available = false;
    QLibrary *m_lib = nullptr;
    const OrtApi *m_api = nullptr;
    OrtEnv *m_env = nullptr;
    OrtSessionOptions *m_options = nullptr;
    OrtSession *m_session = nullptr;
    TextTokenizer m_tokenizer;
    int m_inputIdsIndex = 0;
    int m_attentionIndex = 1;
    int m_tokenTypeIndex = -1;
    QByteArray m_inputIdsName{"input_ids"};
    QByteArray m_attentionName{"attention_mask"};
    QByteArray m_tokenTypeName{"token_type_ids"};
    QByteArray m_outputName;
};

// Online provider for OpenAI-compatible /embeddings services. Other vector
// services can be added by translating their response in embed().
class RemoteEmbeddingProvider : public EmbeddingProvider
{
public:
    RemoteEmbeddingProvider(QString endpoint, QString apiKey, QString model)
        : m_endpoint(std::move(endpoint))
        , m_apiKey(std::move(apiKey))
        , m_model(std::move(model))
    {
    }

    bool isAvailable() const override { return !m_endpoint.isEmpty(); }
    QString description() const override { return QStringLiteral("在线向量接口"); }

    bool embed(const QStringList &texts, QVector<QVector<float>> &out,
               QString *error) override
    {
        if (!m_endpoint.startsWith(QLatin1String("http://"))
            && !m_endpoint.startsWith(QLatin1String("https://"))) {
            if (error)
                *error = QStringLiteral("接口地址无效（需 http:// 或 https:// 开头）");
            return false;
        }
        QString lastError;
        for (int attempt = 1; attempt <= 3; ++attempt) {
            QString attemptError;
            bool retryable = false;
            if (embedOnce(texts, out, &attemptError, &retryable))
                return true;
            lastError = attemptError;
            if (!retryable || attempt == 3)
                break;
            // Small exponential back-off for transient failures (429/5xx/network).
            QThread::msleep(300 * attempt);
        }
        if (error)
            *error = lastError;
        return false;
    }

private:
    bool embedOnce(const QStringList &texts, QVector<QVector<float>> &out,
                   QString *error, bool *retryable)
    {
        *retryable = false;
        QJsonObject body;
        body.insert(QStringLiteral("model"), m_model);
        QJsonArray input;
        for (const QString &text : texts)
            input.append(text);
        body.insert(QStringLiteral("input"), input);
        const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
        QNetworkRequest request{ QUrl(m_endpoint) };
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        if (!m_apiKey.isEmpty())
            request.setRawHeader("Authorization", QByteArray("Bearer ") + m_apiKey.toUtf8());
        QNetworkAccessManager manager;
        QNetworkReply *reply = manager.post(request, payload);
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        timer.start(20000);
        loop.exec();
        const bool timedOut = !reply->isFinished();
        if (timedOut) {
            reply->abort();
            reply->deleteLater();
            *retryable = true;
            if (error)
                *error = QStringLiteral("在线向量接口超时（20s）");
            return false;
        }
        const QByteArray response = reply->readAll();
        const QNetworkReply::NetworkError netError = reply->error();
        const int httpStatus =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        // HTTP status first: 4xx (except 429) must not be retried; Qt may report
        // them as a network error ("Host requires authentication" for 401).
        if (httpStatus >= 400) {
            *retryable = httpStatus == 429 || httpStatus >= 500;
            QString reason;
            switch (httpStatus) {
            case 401:
                reason = QStringLiteral("鉴权失败（Key 无效或权限不足）");
                break;
            case 403:
                reason = QStringLiteral("无权限访问该接口/模型");
                break;
            case 404:
                reason = QStringLiteral("接口地址或模型名不存在");
                break;
            case 429:
                reason = QStringLiteral("触发限流，可稍后重试");
                break;
            default:
                reason = *retryable ? QStringLiteral("服务端错误，可重试")
                                    : QStringLiteral("请求被拒绝");
                break;
            }
            const QString snippet = QString::fromUtf8(response).simplified().left(160);
            if (error)
                *error = QStringLiteral("在线向量接口 HTTP %1：%2%3")
                             .arg(httpStatus)
                             .arg(reason)
                             .arg(snippet.isEmpty() ? QString()
                                                    : QStringLiteral("（%1）").arg(snippet));
            return false;
        }
        if (netError != QNetworkReply::NoError) {
            // Transport failures (timeout/connection reset) are worth retrying.
            *retryable = true;
            if (error)
                *error = QStringLiteral("在线向量接口网络错误：%1")
                             .arg(QString::fromLatin1(reply->errorString().toUtf8()));
            return false;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(response);
        const QJsonArray data = doc.object().value(QStringLiteral("data")).toArray();
        if (data.size() != texts.size()) {
            if (error)
                *error = QStringLiteral("在线向量返回数量不匹配（期望 %1，实际 %2）")
                             .arg(texts.size())
                             .arg(data.size());
            return false;
        }
        out.clear();
        for (const QJsonValue &entry : data) {
            const QJsonArray embedding =
                entry.toObject().value(QStringLiteral("embedding")).toArray();
            if (embedding.isEmpty()) {
                if (error)
                    *error = QStringLiteral("在线向量返回为空");
                return false;
            }
            QVector<float> vec;
            vec.reserve(embedding.size());
            float norm = 0.0f;
            for (const QJsonValue &value : embedding) {
                const float f = float(value.toDouble());
                vec.append(f);
                norm += f * f;
            }
            norm = std::sqrt(norm);
            if (norm > 0.0f) {
                for (float &f : vec)
                    f /= norm;
            }
            out.append(vec);
        }
        return true;
    }

private:
    QString m_endpoint;
    QString m_apiKey;
    QString m_model;
};

struct VectorIndex
{
    QString model;
    int dim = 0;
    QStringList words;
    QVector<qint8> vectors;
};

} // namespace

// ===================================================================== Impl
struct SemanticSearch::Impl
{
    QString provider = QStringLiteral("local");
    QString modelDir;
    QString endpoint;
    QString apiKey;
    QString remoteModel = QStringLiteral("text-embedding-3-small");
    QString status;
    int wordCount = 0;
    bool busy = false;
    bool testing = false;
    bool indexLoaded = false;
    bool providerAttempted = false;
    QString providerError;
    std::unique_ptr<EmbeddingProvider> embeddings;
    VectorIndex index;
    mutable QMutex mutex;
    int generation = 0;
    int progress = 0;
    QAtomicInt cancelFlag{0};
};

SemanticSearch::SemanticSearch(DictLibrary *library, QObject *parent)
    : QObject(parent)
    , d(new Impl)
    , m_library(library)
{
    loadSettings();
    // Detect an existing index on startup so the settings page shows its size
    // before the first query.
    {
        QFile metaFile(semanticDataDir() + QStringLiteral("/meta.json"));
        if (metaFile.open(QIODevice::ReadOnly)) {
            const QJsonObject meta = QJsonDocument::fromJson(metaFile.readAll()).object();
            d->wordCount = meta.value(QStringLiteral("count")).toInt();
        }
    }
    d->status = statusText();
}

SemanticSearch::~SemanticSearch() = default;

QString SemanticSearch::provider() const { return d->provider; }

void SemanticSearch::setProvider(const QString &provider)
{
    if (d->provider == provider)
        return;
    d->provider = provider;
    saveSetting(QStringLiteral("semantic/provider"), provider);
    d->embeddings.reset();
    d->providerAttempted = false;
    setStatus(statusText());
    emit configChanged();
}

QString SemanticSearch::modelDir() const { return d->modelDir; }

void SemanticSearch::setModelDir(const QString &dir)
{
    if (d->modelDir == dir)
        return;
    d->modelDir = dir;
    saveSetting(QStringLiteral("semantic/modelDir"), dir);
    d->embeddings.reset();
    d->providerAttempted = false;
    setStatus(statusText());
    emit configChanged();
}

QString SemanticSearch::endpoint() const { return d->endpoint; }

void SemanticSearch::setEndpoint(const QString &endpoint)
{
    if (d->endpoint == endpoint)
        return;
    d->endpoint = endpoint;
    saveSetting(QStringLiteral("semantic/endpoint"), endpoint);
    d->embeddings.reset();
    d->providerAttempted = false;
    setStatus(statusText());
    emit configChanged();
}

QString SemanticSearch::apiKey() const { return d->apiKey; }

void SemanticSearch::setApiKey(const QString &key)
{
    if (d->apiKey == key)
        return;
    d->apiKey = key;
    saveSetting(QStringLiteral("semantic/apiKey"), key);
}

QString SemanticSearch::remoteModel() const { return d->remoteModel; }

void SemanticSearch::setRemoteModel(const QString &model)
{
    if (d->remoteModel == model)
        return;
    d->remoteModel = model;
    saveSetting(QStringLiteral("semantic/remoteModel"), model);
    d->embeddings.reset();
    d->providerAttempted = false;
    emit configChanged();
}

QString SemanticSearch::lastMessage() const { return d->status; }

QString SemanticSearch::statusText() const
{
    if (d->busy)
        return d->status;
    if (d->wordCount > 0)
        return QStringLiteral("语义索引就绪：%1 个词（%2）")
            .arg(d->wordCount)
            .arg(d->provider == QLatin1String("local") ? QStringLiteral("离线模型")
                                                        : QStringLiteral("在线接口"));
    if (d->provider == QLatin1String("local")) {
        if (d->modelDir.isEmpty())
            return QStringLiteral("未配置离线模型目录（可选包，见 docs/semantic-search.md）");
        return QStringLiteral("未建立语义索引：模型目录 %1").arg(d->modelDir);
    }
    return d->endpoint.isEmpty() ? QStringLiteral("未配置在线向量接口地址")
                                 : QStringLiteral("未建立语义索引：在线接口已配置");
}

int SemanticSearch::wordCount() const { return d->wordCount; }
int SemanticSearch::progress() const { return d->progress; }
bool SemanticSearch::busy() const { return d->busy; }
bool SemanticSearch::ready() const { return d->wordCount > 0; }

void SemanticSearch::setStatus(const QString &text)
{
    d->status = text;
    emit statusChanged();
}

void SemanticSearch::loadSettings()
{
    d->provider = settingValue(QStringLiteral("semantic/provider"), QStringLiteral("local"));
    d->modelDir = settingValue(QStringLiteral("semantic/modelDir"));
    if (d->modelDir.isEmpty()) {
        const QString bundled =
            QCoreApplication::applicationDirPath() + QStringLiteral("/semantic");
        if (QFileInfo::exists(bundled + QStringLiteral("/tokenizer.json")))
            d->modelDir = bundled;
    }
    d->endpoint = settingValue(QStringLiteral("semantic/endpoint"));
    d->apiKey = settingValue(QStringLiteral("semantic/apiKey"));
    d->remoteModel = settingValue(QStringLiteral("semantic/remoteModel"),
                                  QStringLiteral("text-embedding-3-small"));
}

void SemanticSearch::saveSetting(const QString &key, const QString &value)
{
    storeSetting(key, value);
}

void SemanticSearch::cancel()
{
    if (!d->busy)
        return;
    d->cancelFlag.storeRelease(1);
    setStatus(QStringLiteral("正在取消语义索引…"));
}

bool SemanticSearch::testing() const { return d->testing; }

void SemanticSearch::testConnection()
{
    if (d->testing)
        return;
    d->testing = true;
    setStatus(QStringLiteral("正在测试语义接口连接…"));
    const QString providerName = d->provider;
    const QString modelDir = d->modelDir;
    const QString endpoint = d->endpoint;
    const QString apiKey = d->apiKey;
    const QString remoteModel = d->remoteModel;
    QtConcurrent::run([this, providerName, modelDir, endpoint, apiKey, remoteModel] {
        std::unique_ptr<EmbeddingProvider> provider;
        if (providerName == QLatin1String("local"))
            provider = std::make_unique<LocalOnnxProvider>(modelDir);
        else
            provider = std::make_unique<RemoteEmbeddingProvider>(endpoint, apiKey,
                                                                 remoteModel);
        QString message;
        if (!provider->isAvailable()) {
            message = QStringLiteral("连接失败：%1").arg(provider->description());
        } else {
            QVector<QVector<float>> vectors;
            QString error;
            if (provider->embed({QStringLiteral("test")}, vectors, &error)
                && !vectors.isEmpty()) {
                message = QStringLiteral("连接成功：向量 %1 维（%2）")
                              .arg(vectors.first().size())
                              .arg(provider->description());
            } else {
                message = QStringLiteral("连接失败：%1")
                              .arg(error.isEmpty() ? QStringLiteral("未知错误") : error);
            }
        }
        QMetaObject::invokeMethod(this, [this, message] {
            d->testing = false;
            setStatus(message);
        }, Qt::QueuedConnection);
    });
}

void SemanticSearch::buildIndex()
{
    if (d->busy)
        return;
    if (!m_library) {
        setStatus(QStringLiteral("词典库未就绪"));
        return;
    }
    const QStringList vocabulary = m_library->semanticVocabulary(m_vocabularyLimit);
    if (vocabulary.isEmpty()) {
        setStatus(QStringLiteral("没有可建立索引的词条（请先加载词典）"));
        return;
    }
    d->busy = true;
    d->cancelFlag.storeRelease(0);
    d->progress = 0;
    setStatus(QStringLiteral("正在准备语义索引…"));
    emit statusChanged();
    const int generation = ++d->generation;
    const QString providerName = d->provider;
    const QString modelDir = d->modelDir;
    const QString endpoint = d->endpoint;
    const QString apiKey = d->apiKey;
    const QString remoteModel = d->remoteModel;

    QtConcurrent::run([this, vocabulary, generation, providerName, modelDir, endpoint,
                       apiKey, remoteModel] {
        std::unique_ptr<EmbeddingProvider> embeddings;
        if (providerName == QLatin1String("local"))
            embeddings = std::make_unique<LocalOnnxProvider>(modelDir);
        else
            embeddings = std::make_unique<RemoteEmbeddingProvider>(endpoint, apiKey,
                                                                    remoteModel);
        if (!embeddings->isAvailable()) {
            const QString error = embeddings->description();
            QMetaObject::invokeMethod(this, [this, generation, error] {
                if (generation != d->generation)
                    return;
                d->busy = false;
                setStatus(QStringLiteral("语义模型不可用：%1").arg(error));
            }, Qt::QueuedConnection);
            return;
        }
        VectorIndex index;
        index.model = providerName == QLatin1String("local") ? QStringLiteral("local-onnx")
                                                              : remoteModel;
        const int batchSize = 16;
        QVector<QVector<float>> vectors;
        for (int offset = 0; offset < vocabulary.size(); offset += batchSize) {
            if (d->cancelFlag.loadAcquire() != 0) {
                QMetaObject::invokeMethod(this, [this, generation] {
                    if (generation != d->generation)
                        return;
                    d->busy = false;
                    d->progress = 0;
                    setStatus(QStringLiteral("已取消建立语义索引"));
                }, Qt::QueuedConnection);
                return;
            }
            const QStringList batch = vocabulary.mid(offset, batchSize);
            QVector<QVector<float>> batchVectors;
            QString error;
            if (!embeddings->embed(batch, batchVectors, &error)) {
                QMetaObject::invokeMethod(this, [this, generation, error] {
                    if (generation != d->generation)
                        return;
                    d->busy = false;
                    setStatus(QStringLiteral("建立语义索引失败：%1").arg(error));
                }, Qt::QueuedConnection);
                return;
            }
            for (const QVector<float> &vector : batchVectors)
                vectors.append(vector);
            const int done = qMin(offset + batch.size(), vocabulary.size());
            QMetaObject::invokeMethod(this, [this, generation, done, total = vocabulary.size()] {
                if (generation != d->generation)
                    return;
                d->progress = total > 0 ? int(qint64(done) * 100 / total) : 0;
                d->status = QStringLiteral("正在建立语义索引 %1/%2（%3%）…")
                                .arg(done).arg(total).arg(d->progress);
                emit statusChanged();
            }, Qt::QueuedConnection);
        }
        if (vectors.isEmpty() || vectors.first().isEmpty()) {
            QMetaObject::invokeMethod(this, [this, generation] {
                if (generation != d->generation)
                    return;
                d->busy = false;
                setStatus(QStringLiteral("语义模型返回空向量"));
            }, Qt::QueuedConnection);
            return;
        }
        index.dim = vectors.first().size();
        index.words = vocabulary;
        index.vectors.resize(vocabulary.size() * index.dim);
        for (int i = 0; i < vectors.size(); ++i) {
            for (int h = 0; h < index.dim; ++h) {
                index.vectors[i * index.dim + h] =
                    qint8(qBound(-127.0f, vectors.at(i).value(h) * 127.0f, 127.0f));
            }
        }
        const QString dir = semanticDataDir();
        QFile wordsFile(dir + QStringLiteral("/words.txt"));
        if (wordsFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            QTextStream stream(&wordsFile);
            stream.setEncoding(QStringConverter::Utf8);
            for (const QString &word : index.words)
                stream << word << QLatin1Char('\n');
        }
        QFile vectorsFile(dir + QStringLiteral("/vectors.bin"));
        if (vectorsFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            vectorsFile.write(reinterpret_cast<const char *>(index.vectors.constData()),
                              qint64(index.vectors.size()));
        }
        QJsonObject meta;
        meta.insert(QStringLiteral("model"), index.model);
        meta.insert(QStringLiteral("dim"), index.dim);
        meta.insert(QStringLiteral("count"), index.words.size());
        QFile metaFile(dir + QStringLiteral("/meta.json"));
        if (metaFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
            metaFile.write(QJsonDocument(meta).toJson(QJsonDocument::Compact));
        QMetaObject::invokeMethod(this, [this, generation, index]() mutable {
            if (generation != d->generation)
                return;
            d->busy = false;
            d->progress = 100;
            d->index = index;
            d->indexLoaded = true;
            d->wordCount = index.words.size();
            d->embeddings.reset();
            d->providerAttempted = false;
            setStatus(QStringLiteral("语义索引就绪：%1 个词").arg(index.words.size()));
        }, Qt::QueuedConnection);
    });
}

QString SemanticSearch::indexInfo() const
{
    const QDir dir(semanticDataDir());
    qint64 total = 0;
    const QFileInfoList files = dir.entryInfoList(QDir::Files);
    for (const QFileInfo &file : files)
        total += file.size();
    if (total <= 0)
        return QStringLiteral("语义索引：未建立");
    const QString size = total >= 1024 * 1024
        ? QStringLiteral("%1 MB").arg(double(total) / (1024.0 * 1024.0), 0, 'f', 1)
        : QStringLiteral("%1 KB").arg(double(total) / 1024.0, 0, 'f', 0);
    return QStringLiteral("语义索引 %1（%2 词）").arg(size).arg(d->wordCount);
}

void SemanticSearch::clearIndex()
{
    if (d->busy)
        return;
    QDir(semanticDataDir()).removeRecursively();
    d->indexLoaded = false;
    d->wordCount = 0;
    d->index = VectorIndex();
    setStatus(QStringLiteral("已清理语义索引"));
    emit statusChanged();
}

QStringList SemanticSearch::search(const QString &text, int max)
{
    if (text.trimmed().isEmpty())
        return {};
    if (!d->indexLoaded) {
        const QString dir = semanticDataDir();
        QFile metaFile(dir + QStringLiteral("/meta.json"));
        if (!metaFile.open(QIODevice::ReadOnly))
            return {};
        const QJsonObject meta = QJsonDocument::fromJson(metaFile.readAll()).object();
        VectorIndex index;
        index.model = meta.value(QStringLiteral("model")).toString();
        index.dim = meta.value(QStringLiteral("dim")).toInt();
        const int count = meta.value(QStringLiteral("count")).toInt();
        QFile wordsFile(dir + QStringLiteral("/words.txt"));
        QFile vectorsFile(dir + QStringLiteral("/vectors.bin"));
        if (index.dim <= 0 || !wordsFile.open(QIODevice::ReadOnly)
            || !vectorsFile.open(QIODevice::ReadOnly))
            return {};
        QTextStream stream(&wordsFile);
        stream.setEncoding(QStringConverter::Utf8);
        while (!stream.atEnd())
            index.words.append(stream.readLine());
        const QByteArray raw = vectorsFile.readAll();
        if (index.words.size() != count || raw.size() != count * index.dim)
            return {};
        index.vectors.resize(raw.size());
        memcpy(index.vectors.data(), raw.constData(), size_t(raw.size()));
        d->index = index;
        d->indexLoaded = true;
        d->wordCount = count;
        emit statusChanged();
    }
    if (!d->embeddings) {
        if (d->provider == QLatin1String("local"))
            d->embeddings = std::make_unique<LocalOnnxProvider>(d->modelDir);
        else
            d->embeddings = std::make_unique<RemoteEmbeddingProvider>(d->endpoint, d->apiKey,
                                                                      d->remoteModel);
    }
    QVector<QVector<float>> vectors;
    QString error;
    if (!d->embeddings->embed({text}, vectors, &error) || vectors.isEmpty()) {
        fprintf(stderr, "[semantic] query embed failed: %s\n", qUtf8Printable(error));
        return {};
    }
    const QVector<float> &query = vectors.first();
    if (query.size() != d->index.dim)
        return {};
    const int count = d->index.words.size();
    QVector<QPair<float, int>> scores;
    scores.reserve(count);
    for (int i = 0; i < count; ++i) {
        float dot = 0.0f;
        for (int h = 0; h < d->index.dim; ++h)
            dot += query.at(h) * float(d->index.vectors.at(i * d->index.dim + h));
        scores.append({dot, i});
    }
    const int keep = qMin(qMax(1, max), count);
    std::partial_sort(scores.begin(), scores.begin() + keep, scores.end(),
                      [](const QPair<float, int> &a, const QPair<float, int> &b) {
                          return a.first > b.first;
                      });
    QStringList out;
    for (int i = 0; i < keep; ++i)
        out.append(d->index.words.at(scores.at(i).second));
    return out;
}
