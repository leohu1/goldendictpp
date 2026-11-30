#include "historycontroller.h"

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
