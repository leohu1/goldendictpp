#include "historycontroller.h"

namespace {
constexpr int kMaxEntries = 100;
}

HistoryController::HistoryController(QObject *parent)
    : QAbstractListModel(parent)
{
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
        return;
    }
    beginInsertRows(QModelIndex(), 0, 0);
    m_entries.prepend({term, now, hits});
    if (m_entries.size() > kMaxEntries)
        m_entries.removeLast();
    endInsertRows();
    emit countChanged();
}

void HistoryController::clear()
{
    if (m_entries.isEmpty())
        return;
    beginResetModel();
    m_entries.clear();
    endResetModel();
    emit countChanged();
}
