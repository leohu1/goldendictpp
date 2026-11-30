#include "historycontroller.h"
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTextStream>

#include <QSettings>

#include "settingspath.h"

namespace {
constexpr int kMaxEntries = 100;
constexpr auto kKey = "history/entries";
} // namespace

HistoryController::HistoryController(QObject *parent)
    : QAbstractListModel(parent)
{
    load();
}

void HistoryController::load()
{
    QSettings settings(aquaSettingsPath(), QSettings::IniFormat);
    const QStringList stored = settings.value(QLatin1String(kKey)).toStringList();
    m_entries.reserve(stored.size());
    for (const QString &line : stored) {
        // term \t epoch \t hits
        const QStringList parts = line.split(QLatin1Char('\t'));
        if (parts.size() < 3)
            continue;
        m_entries.append({parts.at(0), parts.at(1).toLongLong(), parts.at(2).toInt()});
    }
    if (!m_entries.isEmpty())
        emit countChanged();
}

void HistoryController::save() const
{
    QStringList stored;
    stored.reserve(m_entries.size());
    for (const HistoryEntry &e : m_entries)
        stored << QStringLiteral("%1\t%2\t%3").arg(e.term).arg(e.epoch).arg(e.hits);
    QSettings settings(aquaSettingsPath(), QSettings::IniFormat);
    settings.setValue(QLatin1String(kKey), stored);
    settings.sync();
}

int HistoryController::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_entries.size();
}

QVariant HistoryController::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size())
        return {};
    const HistoryEntry &e = m_entries.at(index.row());
    const QDateTime when = QDateTime::fromSecsSinceEpoch(e.epoch);
    const QDate today = QDate::currentDate();
    switch (role) {
    case TermRole:
        return e.term;
    case EpochRole:
        return e.epoch;
    case HitsRole:
        return e.hits;
    case TimeStrRole:
        return when.toString(QStringLiteral("HH:mm"));
    case DateStrRole: {
        const QDate d = when.date();
        if (d == today)
            return QStringLiteral("今天");
        if (d == today.addDays(-1))
            return QStringLiteral("昨天");
        return d.toString(QStringLiteral("yyyy-MM-dd"));
    }
    default:
        return {};
    }
}

QHash<int, QByteArray> HistoryController::roleNames() const
{
    return {{TermRole, "term"},
            {EpochRole, "epoch"},
            {HitsRole, "hits"},
            {TimeStrRole, "timeStr"},
            {DateStrRole, "dateStr"}};
}

void HistoryController::add(const QString &term, int hits)
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (!m_entries.isEmpty() && m_entries.first().term == term) {
        m_entries[0].epoch = now;
        m_entries[0].hits = hits;
        const QModelIndex idx = index(0);
        emit dataChanged(idx, idx, {EpochRole, HitsRole, TimeStrRole, DateStrRole});
        save();
        return;
    }
    beginInsertRows(QModelIndex(), 0, 0);
    m_entries.prepend({term, now, hits});
    if (m_entries.size() > kMaxEntries)
        m_entries.removeLast();
    endInsertRows();
    emit countChanged();
    save();
}

void HistoryController::clear()
{
    if (m_entries.isEmpty())
        return;
    beginResetModel();
    m_entries.clear();
    endResetModel();
    emit countChanged();
    save();
}

void HistoryController::removeAt(int index)
{
    if (index < 0 || index >= m_entries.size())
        return;
    beginRemoveRows(QModelIndex(), index, index);
    m_entries.removeAt(index);
    endRemoveRows();
    emit countChanged();
    save();
}

QString HistoryController::exportToFile() const
{
    // Documents may be unavailable when the app runs under a restricted profile;
    // fall back to the app data dir and finally the temp dir.
    QStringList candidates;
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (!docs.isEmpty())
        candidates << docs + QStringLiteral("/AquaExports");
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!appData.isEmpty())
        candidates << appData + QStringLiteral("/exports");
    const QString localData = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (!localData.isEmpty())
        candidates << localData + QStringLiteral("/exports");
    const QString settingsDir = QFileInfo(aquaSettingsPath()).absolutePath();
    if (!settingsDir.isEmpty())
        candidates << settingsDir + QStringLiteral("/exports");

    QStringList lines;
    lines << QStringLiteral("# Aqua 查询历史") << QString();
    lines << QStringLiteral("- 导出时间：%1")
                 .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")));
    lines << QStringLiteral("- 条目数：%1").arg(m_entries.size()) << QString();
    for (const HistoryEntry &entry : m_entries) {
        const QDateTime when = QDateTime::fromSecsSinceEpoch(entry.epoch);
        lines << QStringLiteral("- %1 · %2 · %3 命中")
                     .arg(when.toString(QStringLiteral("yyyy-MM-dd HH:mm")), entry.term)
                     .arg(entry.hits);
    }
    const QString text = lines.join(QLatin1Char('\n')) + QLatin1Char('\n');

    for (const QString &dir : candidates) {
        if (!QDir().mkpath(dir))
            continue;
        const QString path = dir + QStringLiteral("/history-%1.md")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
            continue;
        file.write(text.toUtf8());
        file.close();
        return path;
    }
    fprintf(stderr, "[export] no writable export directory\n");
    return QString();
}