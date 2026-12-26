#pragma once

#include <QTreeView>

class FileSelectionModel;
class QFileSystemModel;
class SelectionProxyModel;

class FolderTreePane : public QTreeView {
    Q_OBJECT

public:
    explicit FolderTreePane(QWidget *parent = nullptr);

    void setRoot(const QString &root);
    void setSelectionModel(FileSelectionModel *selection);
    void clearProbeCache();
    QString currentFolder() const;

signals:
    void folderActivated(const QString &absolutePath);

private:
    void expandToRoot();

    QFileSystemModel *m_model = nullptr;
    SelectionProxyModel *m_proxy = nullptr;
    FileSelectionModel *m_selection = nullptr;
    QString m_root;
    bool m_expanding = false;
};
