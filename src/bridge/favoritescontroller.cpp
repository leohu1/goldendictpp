#include "favoritescontroller.h"

#include <QDateTime>

FavoritesController::FavoritesController(QObject *parent)
    : QAbstractListModel(parent)
{
}

int FavoritesController::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_entries.size();
}

QVariant FavoritesController::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size())
        return {};
    const FavoriteEntry &e = m_entries.at(index.row());
    switch (role) {
    case TermRole:
        return e.term;
    case EpochRole:
        return e.epoch;
    default:
        return {};
    }
}

QHash<int, QByteArray> FavoritesController::roleNames() const
{
    return {{TermRole, "term"}, {EpochRole, "epoch"}};
}

bool FavoritesController::isFavorite(const QString &term) const
{
    for (const auto &e : m_entries) {
        if (e.term == term)
            return true;
    }
    return false;
}

void FavoritesController::toggle(const QString &term)
{
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].term == term) {
            beginRemoveRows(QModelIndex(), i, i);
            m_entries.removeAt(i);
            endRemoveRows();
            emit countChanged();
            emit changed();
            return;
        }
    }
    beginInsertRows(QModelIndex(), 0, 0);
    m_entries.prepend({term, QDateTime::currentSecsSinceEpoch()});
    endInsertRows();
    emit countChanged();
    emit changed();
}

void FavoritesController::clear()
{
    if (m_entries.isEmpty())
        return;
    beginResetModel();
    m_entries.clear();
    endResetModel();
    emit countChanged();
    emit changed();
}
