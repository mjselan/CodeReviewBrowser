#pragma once

#include "core/fileselectionmodel.h"
#include "core/thememanager.h"

#include <QMainWindow>

class FileSelectionModel;
class FileWatchService;
class FolderTreePane;
class FileListPane;
class SelectionSummaryPane;
class TextEditorPane;
class QAction;
class QDockWidget;
class QLineEdit;
class QMenu;
class QProgressDialog;
class QSplitter;

class TestMainWindow;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void openRoot(const QString &path);
    void openFile(const QString &path);
    QString rootPath() const { return m_root; }

protected:
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void navigateBack();
    void navigateForward();
    void navigateUp();
    void refreshViews();
    void onPathSubmitted();
    void onFileActivated(const QString &absolutePath);
    void onFolderActivated(const QString &absolutePath);
    void onSelectionChanged();
    void onEditorDirty(bool dirty);
    void onFileChangedExternally(const QString &filePath);
    void openRecentFolder();
    void saveSelection();
    void loadSelection();
    void exportBundle(bool toClipboard);
    void setZoomPercent(int percent);
    void setThemeMode(ThemeManager::Mode mode);
    void setReadOnly(bool readOnly);

private:
    friend class TestMainWindow;
    bool applyRoot(const QString &path, bool pushHistory = true);
    bool saveCurrentFile(QString *error = nullptr);
    void populateRecentMenu();
    void buildMenus();
    void updateStatus();
    void updateHistoryActions();
    void pushHistory(const QString &path);
    bool promptSaveIfDirty();
    void readSettings();
    void writeSettings();

    FileSelectionModel *m_selection = nullptr;
    FileWatchService *m_watcher = nullptr;
    FolderTreePane *m_treePane = nullptr;
    FileListPane *m_listPane = nullptr;
    SelectionSummaryPane *m_summaryPane = nullptr;
    TextEditorPane *m_editorPane = nullptr;
    ThemeManager *m_theme = nullptr;

    QSplitter *m_splitter = nullptr;
    QDockWidget *m_summaryDock = nullptr;
    QLineEdit *m_pathEdit = nullptr;
    QAction *m_backAction = nullptr;
    QAction *m_forwardAction = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_readOnlyAction = nullptr;
    QAction *m_previewAction = nullptr;
    QMenu *m_recentMenu = nullptr;
    QProgressDialog *m_scanProgress = nullptr;

    QString m_root;
    QString m_currentFolder;
    QString m_currentFile;
    QStringList m_history;
    int m_historyIndex = -1;
    QStringList m_recentFolders;
    FileSelectionModel::Stats m_selectionStats;
};
