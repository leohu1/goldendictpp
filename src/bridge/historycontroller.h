#pragma once

#include <QAbstractListModel>
#include <QDateTime>

struct HistoryEntry
{
    QString term;
    qint64 epoch = 0;
    int hits = 3;
};

class HistoryController : public QAbstractListModel
{
    Q_OBJECT

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles { TermRole = Qt::UserRole + 1, EpochRole, HitsRole, TimeStrRole, DateStrRole };

    explicit HistoryController(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_entries.size(); }

    void add(const QString &term, int hits = 3);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void removeAt(int index);
    // Writes the history as Markdown under Documents/AquaExports and returns the
    // file path (empty on failure).
    Q_INVOKABLE QString exportToFile() const;

signals:
    void countChanged();

private:
    void load();
    void save() const;

    QList<HistoryEntry> m_entries;
};
