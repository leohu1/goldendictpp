#include "favoritescontroller.h"
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTextStream>

#include <QDateTime>
#include "settingspath.h"

FavoritesController::FavoritesController(QObject *parent)
    : QAbstractListModel(parent)
    , m_settings(aquaSettingsPath(), QSettings::IniFormat)
{
    load();
}

void FavoritesController::load()
{
    m_entries.clear();
    const QStringList raw = m_settings.value(QStringLiteral("favorites/entries")).toStringList();
    for (const QString &item : raw) {
        const int sep = item.lastIndexOf(QLatin1Char('|'));
        if (sep <= 0)
            continue;
        FavoriteEntry entry;
        entry.term = item.left(sep);
        entry.epoch = item.mid(sep + 1).toLongLong();
        m_entries.append(entry);
    }
}

void FavoritesController::save()
{
    ++m_revision;
    emit revisionChanged();
    saveToDisk();
}

void FavoritesController::saveToDisk() const
{
    QStringList out;
    out.reserve(m_entries.size());
    for (const FavoriteEntry &entry : m_entries)
        out << entry.term + QLatin1Char('|') + QString::number(entry.epoch);
    QSettings settings(aquaSettingsPath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("favorites/entries"), out);
    settings.sync();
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
    if (term.trimmed().isEmpty())
        return false;
    for (const auto &e : m_entries) {
        if (e.term == term)
            return true;
    }
    return false;
}

void FavoritesController::toggle(const QString &term)
{
    const QString trimmed = term.trimmed();
    if (trimmed.isEmpty())
        return;
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].term == trimmed) {
            beginRemoveRows(QModelIndex(), i, i);
            m_entries.removeAt(i);
            endRemoveRows();
            emit countChanged();
            emit changed();
            save();
            return;
        }
    }
    beginInsertRows(QModelIndex(), 0, 0);
    m_entries.prepend({trimmed, QDateTime::currentSecsSinceEpoch()});
    endInsertRows();
    emit countChanged();
    emit changed();
    save();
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
    save();
}

void FavoritesController::removeAt(int index)
{
    if (index < 0 || index >= m_entries.size())
        return;
    beginRemoveRows(QModelIndex(), index, index);
    m_entries.removeAt(index);
    endRemoveRows();
    emit countChanged();
    emit changed();
    save();
}

QString FavoritesController::exportToFile() const
{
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
    lines << QStringLiteral("# Aqua 生词本") << QString();
    lines << QStringLiteral("- 导出时间：%1")
                 .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")));
    lines << QStringLiteral("- 条目数：%1").arg(m_entries.size()) << QString();
    for (const FavoriteEntry &entry : m_entries) {
        const QDateTime when = QDateTime::fromSecsSinceEpoch(entry.epoch);
        lines << QStringLiteral("- %1 · %2")
                     .arg(entry.term, when.toString(QStringLiteral("yyyy-MM-dd")));
    }
    const QString text = lines.join(QLatin1Char('\n')) + QLatin1Char('\n');

    for (const QString &dir : candidates) {
        if (!QDir().mkpath(dir))
            continue;
        const QString path = dir + QStringLiteral("/favorites-%1.md")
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