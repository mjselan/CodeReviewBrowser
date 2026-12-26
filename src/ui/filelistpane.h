#pragma once

#include <QWidget>

class FileSelectionModel;
class SelectionProxyModel;
class QTableView;
class QFileSystemModel;

class FileListPane : public QWidget {
    Q_OBJECT

public:
    explicit FileListPane(QWidget *parent = nullptr);

    void setFolder(const QString &absolutePath);
    void setRoot(const QString &root);
    void setSelectionModel(FileSelectionModel *selection);
    void clearProbeCache();

signals:
    void fileActivated(const QString &absolutePath);
    void folderActivated(const QString &absolutePath);

private:
    QTableView *m_view = nullptr;
    QFileSystemModel *m_model = nullptr;
    SelectionProxyModel *m_proxy = nullptr;
    FileSelectionModel *m_selection = nullptr;
    QString m_root;
};
