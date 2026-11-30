#pragma once

#include <QAbstractListModel>
#include <QSettings>
#include <QStringList>

struct FavoriteEntry
{
    QString term;
    qint64 epoch = 0;
};

class FavoritesController : public QAbstractListModel
{
    Q_OBJECT

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles { TermRole = Qt::UserRole + 1, EpochRole };

    explicit FavoritesController(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_entries.size(); }

    Q_INVOKABLE bool isFavorite(const QString &term) const;
    Q_INVOKABLE void toggle(const QString &term);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void removeAt(int index);
    Q_INVOKABLE QString exportToFile() const;

signals:
    void countChanged();
    void changed();

private:
    void load();
    void save() const;

    QSettings m_settings;
    QList<FavoriteEntry> m_entries;
};
