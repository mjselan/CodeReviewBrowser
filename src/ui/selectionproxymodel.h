#pragma once

#include <QHash>
#include <QIdentityProxyModel>

class FileSelectionModel;

// Adds tri-state checkboxes to a QFileSystemModel for both the folder tree
// and the file detail list, backed by the shared FileSelectionModel.
class SelectionProxyModel : public QIdentityProxyModel {
    Q_OBJECT

public:
    explicit SelectionProxyModel(QObject *parent = nullptr);

    void setRoot(const QString &root);
    void setSelection(FileSelectionModel *selection);
    void refresh();
    void clearProbeCache();

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &index, const QVariant &value,
                 int role = Qt::EditRole) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    bool hasChildren(const QModelIndex &parent = QModelIndex()) const override;
    bool canFetchMore(const QModelIndex &parent) const override;
    void fetchMore(const QModelIndex &parent) override;

private:
    enum class ProbeKind { Text, Binary, Unreadable };

    QString relativePath(const QModelIndex &index) const;
    ProbeKind probe(const QModelIndex &index, const QString &rel) const;
    QString absolutePath(const QModelIndex &index) const;
    void emitCheckStateChanged(const QModelIndex &parent);

    QString m_root;
    FileSelectionModel *m_selection = nullptr;
    mutable QHash<QString, ProbeKind> m_probeCache;
};
