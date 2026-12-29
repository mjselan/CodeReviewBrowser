#include "mainwindow.h"

#include "appicons.h"
#include "core/codetreeexporter.h"
#include "core/fileselectionmodel.h"
#include "core/filewatchservice.h"
#include "core/pathutil.h"
#include "ui/filelistpane.h"
#include "ui/foldertreepane.h"
#include "ui/selectionsummarypane.h"
#include "ui/texteditorpane.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDir>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPalette>
#include <QProgressDialog>
#include <QSettings>
#include <QSplitter>
#include <QStatusBar>
#include <QToolBar>
#include <QUrl>
#include <QWidget>

namespace {
constexpr int kMaxRecentFolders = 10;

// QMacStyle paints splitter handles as a hairline NSSplitView divider, which
// leaves almost no visual or comfortable grab target on macOS. Give the panes
// an explicit, palette-aware grip and hold the mouse while dragging so the
// divider can be reliably slid even when the pointer leaves the narrow handle.
class PaneSplitterHandle : public QSplitterHandle {
    Q_OBJECT

public:
    PaneSplitterHandle(Qt::Orientation orientation, QSplitter *parent)
        : QSplitterHandle(orientation, parent)
    {
        setAttribute(Qt::WA_Hover);
    }

protected:
    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::HoverEnter) {
            m_hovered = true;
            update();
        } else if (event->type() == QEvent::HoverLeave) {
            m_hovered = false;
            update();
        }
        return QSplitterHandle::event(event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        QSplitterHandle::mousePressEvent(event);
        if (event->button() == Qt::LeftButton) {
            m_pressed = true;
            grabMouse();
            update();
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        QSplitterHandle::mouseReleaseEvent(event);
        if (m_pressed) {
            m_pressed = false;
            releaseMouse();
            update();
        }
    }

    void paintEvent(QPaintEvent *event) override
    {
        QSplitterHandle::paintEvent(event);
#ifdef Q_OS_DARWIN
        QPainter painter(this);
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_pressed || m_hovered
                             ? palette().color(QPalette::Highlight)
                             : palette().color(QPalette::Mid));
        const QPoint center = rect().center();
        for (int i = -1; i <= 1; ++i) {
            const QPoint dot = orientation() == Qt::Horizontal
                                   ? QPoint(center.x(), center.y() + i * 6)
                                   : QPoint(center.x() + i * 6, center.y());
            painter.drawEllipse(QPointF(dot), 1.5, 1.5);
        }
#else
        Q_UNUSED(event);
#endif
    }

private:
    bool m_hovered = false;
    bool m_pressed = false;
};

class PaneSplitter : public QSplitter {
    Q_OBJECT

public:
    explicit PaneSplitter(Qt::Orientation orientation, QWidget *parent = nullptr)
        : QSplitter(orientation, parent)
    {
#ifdef Q_OS_DARWIN
        setHandleWidth(11);
#endif
    }

protected:
    QSplitterHandle *createHandle() override
    {
        return new PaneSplitterHandle(orientation(), this);
    }
};
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_selection(new FileSelectionModel(this)),
      m_watcher(new FileWatchService(this)),
      m_treePane(new FolderTreePane(this)),
      m_listPane(new FileListPane(this)),
      m_summaryPane(new SelectionSummaryPane(this)),
      m_editorPane(new TextEditorPane(this)),
      m_theme(new ThemeManager(this))
{
    setWindowTitle(QStringLiteral("CodeReviewBrowser"));
    setWindowIcon(appIcon());

    m_splitter = new PaneSplitter(Qt::Horizontal, this);
    m_splitter->setObjectName(QStringLiteral("mainSplitter"));
    m_splitter->addWidget(m_treePane);
    m_splitter->addWidget(m_listPane);
    m_splitter->addWidget(m_editorPane);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 2);
    m_splitter->setStretchFactor(2, 3);
    setCentralWidget(m_splitter);

    m_summaryDock = new QDockWidget(QStringLiteral("Selection Summary"), this);
    m_summaryDock->setObjectName(QStringLiteral("selectionSummaryDock"));
    m_summaryDock->setWidget(m_summaryPane);
    m_summaryDock->setAllowedAreas(Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
    addDockWidget(Qt::RightDockWidgetArea, m_summaryDock);

    m_treePane->setSelectionModel(m_selection);
    m_listPane->setSelectionModel(m_selection);
    m_summaryPane->setSelectionModel(m_selection);

    // Path / navigation bar
    auto *navBar = new QToolBar(QStringLiteral("Navigation"), this);
    navBar->setObjectName(QStringLiteral("navigationBar"));
    navBar->setMovable(false);
    addToolBar(Qt::TopToolBarArea, navBar);

    navBar->addAction(QStringLiteral("Open Folder"), this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, QStringLiteral("Open Folder"), m_root);
        if (!dir.isEmpty()) {
            openRoot(dir);
        }
    });
    m_backAction = navBar->addAction(QStringLiteral("Back"), this,
                                     &MainWindow::navigateBack);
    m_forwardAction = navBar->addAction(QStringLiteral("Forward"), this,
                                        &MainWindow::navigateForward);
    navBar->addAction(QStringLiteral("Up"), this, &MainWindow::navigateUp);
    navBar->addAction(QStringLiteral("Refresh"), this, &MainWindow::refreshViews);

    m_readOnlyAction = new QAction(QStringLiteral("Read-Only"), this);
    m_readOnlyAction->setCheckable(true);
    m_readOnlyAction->setChecked(true);
    navBar->addAction(m_readOnlyAction);
    connect(m_readOnlyAction, &QAction::toggled, this, &MainWindow::setReadOnly);

    m_previewAction = new QAction(QStringLiteral("Preview"), this);
    m_previewAction->setCheckable(true);
    m_previewAction->setToolTip(
        QStringLiteral("Toggle rendered Markdown preview"));
    navBar->addAction(m_previewAction);
    connect(m_previewAction, &QAction::toggled, this, [this](bool enabled) {
        m_editorPane->setMarkdownPreviewEnabled(enabled);
    });

    m_pathEdit = new QLineEdit(navBar);
    m_pathEdit->setPlaceholderText(QStringLiteral("Folder path..."));
    m_pathEdit->setClearButtonEnabled(true);
    navBar->addWidget(m_pathEdit);

    buildMenus();

    connect(m_theme, &ThemeManager::modeChanged, this,
            [this](ThemeManager::Mode) { m_editorPane->refreshTheme(); });
    connect(m_pathEdit, &QLineEdit::returnPressed, this,
            &MainWindow::onPathSubmitted);
    connect(m_treePane, &FolderTreePane::folderActivated,
            this, &MainWindow::onFolderActivated);
    connect(m_listPane, &FileListPane::folderActivated,
            this, &MainWindow::onFolderActivated);
    connect(m_listPane, &FileListPane::fileActivated,
            this, &MainWindow::onFileActivated);
    connect(m_selection, &FileSelectionModel::changed,
            this, &MainWindow::onSelectionChanged);
    connect(m_selection, &FileSelectionModel::statsReady, this,
            [this](const FileSelectionModel::Stats &stats) {
                m_selectionStats = stats;
                m_summaryPane->setStats(stats);
                updateStatus();
            });
    connect(m_selection, &FileSelectionModel::exportReady, this,
            [this](const CodeTreeExporter::Result &result, bool toClipboard,
                   const QString &error) {
                if (!error.isEmpty()) {
                    QMessageBox::warning(this, QStringLiteral("Export failed"),
                                         error);
                    return;
                }
                if (toClipboard) {
                    qApp->clipboard()->setText(result.content);
                }
                QString message =
                    QStringLiteral("Exported %1 files | %2 bytes | %3 lines")
                        .arg(result.fileCount)
                        .arg(result.totalBytes)
                        .arg(result.totalLines);
                if (!result.skipped.isEmpty()) {
                    message += QStringLiteral(" | %1 skipped")
                                   .arg(result.skipped.size());
                    QMessageBox::information(
                        this, QStringLiteral("Export completed"),
                        message + QStringLiteral("\n\nSkipped (missing, "
                                                 "unreadable, binary, ignored, "
                                                 "or too large):\n")
                                      + result.skipped.join(u'\n'));
                }
                statusBar()->showMessage(message, 10000);
            });
    connect(m_selection, &FileSelectionModel::manifestLoadReady, this,
            [this](const QStringList &, const QString &error) {
                if (!error.isEmpty()) {
                    QMessageBox::warning(this, QStringLiteral("Load Selection"),
                                         error);
                }
            });
    connect(m_editorPane, &TextEditorPane::dirtyChanged,
            this, &MainWindow::onEditorDirty);
    connect(m_editorPane, &TextEditorPane::statusChanged,
            this, &MainWindow::updateStatus);
    connect(m_editorPane, &TextEditorPane::cursorPositionChanged,
            this, &MainWindow::updateStatus);
    connect(m_editorPane, &TextEditorPane::zoomDeltaRequested, this,
            [this](int steps) {
                setZoomPercent(m_editorPane->zoomPercent() + steps * 10);
            });
    connect(m_editorPane, &TextEditorPane::localLinkRequested, this,
            &MainWindow::openFile);
    connect(m_editorPane, &TextEditorPane::markdownStateChanged, this,
            [this]() {
                const bool markdown = m_editorPane->isCurrentFileMarkdown();
                m_previewAction->setEnabled(markdown);
                if (!markdown && m_previewAction->isChecked()) {
                    m_previewAction->setChecked(false);
                }
                updateStatus();
            });
    connect(m_watcher, &FileWatchService::directoriesChanged, this, [this]() {
        m_selection->invalidateCache();
        m_treePane->clearProbeCache();
        m_listPane->clearProbeCache();
        refreshViews();
    });
    m_scanProgress = new QProgressDialog(QString(), QStringLiteral("Cancel"),
                                         0, 100, this);
    m_scanProgress->setWindowTitle(QStringLiteral("Scanning folder"));
    m_scanProgress->setMinimumDuration(500);
    m_scanProgress->hide();
    connect(m_selection, &FileSelectionModel::scanStarted, this,
            [this](const QString &dir, bool interactive) {
                if (interactive) {
                    m_scanProgress->setLabelText(
                        QStringLiteral("Scanning %1 for text files...").arg(dir));
                    m_scanProgress->show();
                }
            });
    connect(m_selection, &FileSelectionModel::scanProgress,
            m_scanProgress, &QProgressDialog::setValue);
    connect(m_selection, &FileSelectionModel::scanFinished,
            m_scanProgress, &QProgressDialog::reset);
    connect(m_scanProgress, &QProgressDialog::canceled,
            m_selection, &FileSelectionModel::cancelPendingScan);
    connect(m_watcher, &FileWatchService::fileChangedExternally,
            this, &MainWindow::onFileChangedExternally);
    connect(m_summaryPane, &SelectionSummaryPane::removeRequested,
            this, [this](const QString &rel) {
                m_selection->setFileChecked(rel, false);
            });
    connect(m_summaryPane, &SelectionSummaryPane::clearRequested,
            m_selection, &FileSelectionModel::clear);
    connect(m_summaryPane, &SelectionSummaryPane::saveRequested,
            this, &MainWindow::saveSelection);
    connect(m_summaryPane, &SelectionSummaryPane::loadRequested,
            this, &MainWindow::loadSelection);

    statusBar()->showMessage(QStringLiteral("Ready"));
    setAcceptDrops(true);
    readSettings();
}

MainWindow::~MainWindow() { writeSettings(); }

void MainWindow::buildMenus()
{
    auto *fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
    fileMenu->addAction(QStringLiteral("&Open Folder..."), this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, QStringLiteral("Open Folder"), m_root);
        if (!dir.isEmpty()) {
            openRoot(dir);
        }
    });
    m_recentMenu = fileMenu->addMenu(QStringLiteral("Recent &Folders"));
    fileMenu->addSeparator();
    fileMenu->addAction(QStringLiteral("&Save Selection..."),
                        this, &MainWindow::saveSelection);
    fileMenu->addAction(QStringLiteral("&Load Selection..."),
                        this, &MainWindow::loadSelection);
    fileMenu->addSeparator();
    fileMenu->addAction(QStringLiteral("&Export codetree.txt..."), this,
                        [this]() { exportBundle(false); });
    fileMenu->addAction(QStringLiteral("&Copy codetree.txt"), this,
                        [this]() { exportBundle(true); });
    fileMenu->addSeparator();
    m_saveAction = fileMenu->addAction(QStringLiteral("&Save File"),
                                       QKeySequence::Save, this, [this]() {
                                           QString error;
                                           if (!saveCurrentFile(&error)) {
                                               QMessageBox::warning(
                                                   this, QStringLiteral("Save failed"),
                                                   error);
                                           }
                                       });
    fileMenu->addAction(QStringLiteral("E&xit"), this, &QWidget::close);

    auto *viewMenu = menuBar()->addMenu(QStringLiteral("&View"));
    viewMenu->addAction(QStringLiteral("Back"), this, &MainWindow::navigateBack);
    viewMenu->addAction(QStringLiteral("Forward"), this, &MainWindow::navigateForward);
    viewMenu->addAction(QStringLiteral("Up One Level"), this, &MainWindow::navigateUp);
    viewMenu->addAction(QStringLiteral("Refresh"), this, &MainWindow::refreshViews);
    viewMenu->addSeparator();
    viewMenu->addAction(QStringLiteral("Zoom In"), QKeySequence::ZoomIn,
                        this, [this]() {
                            setZoomPercent(m_editorPane->zoomPercent() + 10);
                        });
    viewMenu->addAction(QStringLiteral("Zoom Out"), QKeySequence::ZoomOut,
                        this, [this]() {
                            setZoomPercent(m_editorPane->zoomPercent() - 10);
                        });
    viewMenu->addAction(QStringLiteral("Reset Zoom"),
                        QKeySequence(QStringLiteral("Ctrl+0")),
                        this, [this]() { setZoomPercent(100); });
    viewMenu->addSeparator();
    viewMenu->addAction(m_readOnlyAction);
    viewMenu->addAction(m_previewAction);
    viewMenu->addAction(m_summaryDock->toggleViewAction());

    auto *themeMenu = viewMenu->addMenu(QStringLiteral("&Theme"));
    for (const auto &[label, mode] : {
             QPair<QString, ThemeManager::Mode>{QStringLiteral("System"),
                                                ThemeManager::Mode::System},
             {QStringLiteral("Light"), ThemeManager::Mode::Light},
             {QStringLiteral("Dark"), ThemeManager::Mode::Dark},
         }) {
        themeMenu->addAction(label, this, [this, mode]() { setThemeMode(mode); });
    }

    auto *helpMenu = menuBar()->addMenu(QStringLiteral("&Help"));
    helpMenu->addAction(QStringLiteral("About CodeReviewBrowser"), this, [this]() {
        QMessageBox::about(
            this, QStringLiteral("About CodeReviewBrowser"),
            QStringLiteral("CodeReviewBrowser %1\n\n"
                           "Browse project files, select text files for review, "
                           "and export codetree.txt context bundles.")
                .arg(QLatin1String(CODEREVIEWBROWSER_VERSION)));
    });
}

void MainWindow::pushHistory(const QString &path)
{
    if (m_historyIndex >= 0 && m_history[m_historyIndex] == path) {
        return;
    }
    m_history.erase(m_history.begin() + m_historyIndex + 1, m_history.end());
    m_history.append(path);
    m_historyIndex = m_history.size() - 1;
    if (m_history.size() > 50) {
        m_history.removeFirst();
        --m_historyIndex;
    }
    updateHistoryActions();
}

void MainWindow::updateHistoryActions()
{
    if (m_backAction) {
        m_backAction->setEnabled(m_historyIndex > 0);
    }
    if (m_forwardAction) {
        m_forwardAction->setEnabled(m_historyIndex >= 0
                                    && m_historyIndex + 1 < m_history.size());
    }
}

bool MainWindow::applyRoot(const QString &path, bool pushHistoryEntry)
{
    const QFileInfo info(path);
    if (!info.exists()) {
        return false;
    }
    const QString canonical = info.isDir() ? info.canonicalFilePath()
                                           : info.absoluteDir().canonicalPath();
    if (!m_currentFile.isEmpty()) {
        m_watcher->unwatchFile(m_currentFile);
    }
    m_editorPane->clear();
    m_currentFile.clear();

    m_root = canonical;
    m_currentFolder = canonical;
    m_selection->setRoot(canonical);
    m_treePane->setRoot(canonical);
    m_listPane->setRoot(canonical);
    m_listPane->setFolder(canonical);
    m_watcher->setRoot(canonical);
    m_treePane->clearProbeCache();
    m_listPane->clearProbeCache();
    m_pathEdit->setText(QDir::toNativeSeparators(canonical));
    if (pushHistoryEntry) {
        pushHistory(canonical);
    }

    m_recentFolders.removeAll(canonical);
    m_recentFolders.prepend(canonical);
    while (m_recentFolders.size() > kMaxRecentFolders) {
        m_recentFolders.removeLast();
    }
    populateRecentMenu();

    setWindowTitle(QStringLiteral("%1 - CodeReviewBrowser")
                       .arg(QFileInfo(canonical).fileName()));
    updateStatus();
    return true;
}

void MainWindow::openRoot(const QString &path)
{
    if (promptSaveIfDirty()) {
        applyRoot(path);
    }
}

void MainWindow::populateRecentMenu()
{
    if (!m_recentMenu) {
        return;
    }
    m_recentMenu->clear();
    for (const QString &recent : m_recentFolders) {
        QAction *action = m_recentMenu->addAction(
            QDir::toNativeSeparators(recent).replace(u'&', QStringLiteral("&&")),
            this, &MainWindow::openRecentFolder);
        action->setData(recent);
    }
}

void MainWindow::openRecentFolder()
{
    if (auto *action = qobject_cast<QAction *>(sender())) {
        const QString path = action->data().toString();
        if (!path.isEmpty()) {
            openRoot(path);
        }
    }
}

void MainWindow::openFile(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile()) {
        return;
    }
    if (!promptSaveIfDirty()) {
        return;
    }
    const QString canonical = info.canonicalFilePath();
    if (!PathUtil::isWithinRoot(m_root, canonical)) {
        if (!applyRoot(info.absoluteDir().canonicalPath())) {
            return;
        }
    }
    if (!m_currentFile.isEmpty()) {
        m_watcher->unwatchFile(m_currentFile);
    }
    m_currentFile = canonical;
    m_watcher->watchFile(m_currentFile);
    m_editorPane->loadFile(m_currentFile);
    updateStatus();
}

void MainWindow::onFileActivated(const QString &absolutePath)
{
    openFile(absolutePath);
}

void MainWindow::onFolderActivated(const QString &absolutePath)
{
    const QFileInfo info(absolutePath);
    if (!info.isDir()) {
        return;
    }
    m_currentFolder = info.canonicalFilePath();
    m_listPane->setFolder(m_currentFolder);
    m_pathEdit->setText(QDir::toNativeSeparators(m_currentFolder));
}

void MainWindow::onPathSubmitted()
{
    const QString typed = QDir::fromNativeSeparators(m_pathEdit->text().trimmed());
    if (typed.isEmpty()) {
        return;
    }
    const QFileInfo info(typed);
    if (info.isDir()) {
        openRoot(info.canonicalFilePath());
    } else if (info.isFile()) {
        openFile(info.canonicalFilePath());
    } else {
        QMessageBox::warning(this, QStringLiteral("Open Folder"),
                             QStringLiteral("Path does not exist: %1").arg(typed));
    }
}

void MainWindow::navigateBack()
{
    if (m_historyIndex > 0 && promptSaveIfDirty()) {
        --m_historyIndex;
        applyRoot(m_history[m_historyIndex], false);
        updateHistoryActions();
    }
}

void MainWindow::navigateForward()
{
    if (m_historyIndex + 1 < m_history.size() && promptSaveIfDirty()) {
        ++m_historyIndex;
        applyRoot(m_history[m_historyIndex], false);
        updateHistoryActions();
    }
}

void MainWindow::navigateUp()
{
    if (m_root.isEmpty()) {
        return;
    }
    QDir current(m_currentFolder.isEmpty() ? m_root : m_currentFolder);
    if (current.cdUp()) {
        const QString parent = current.canonicalPath();
        // Never climb above the opened root.
        if (!PathUtil::isWithinRoot(m_root, parent)) {
            return;
        }
        m_currentFolder = parent;
        m_listPane->setFolder(parent);
        m_pathEdit->setText(QDir::toNativeSeparators(parent));
    }
}

void MainWindow::refreshViews()
{
    m_listPane->setFolder(m_currentFolder.isEmpty() ? m_root : m_currentFolder);
}

void MainWindow::onSelectionChanged()
{
    m_selectionStats = {static_cast<int>(m_selection->selectedFiles().size()),
                        0, 0};
    m_summaryPane->setStats(m_selectionStats);
    updateStatus();
}

void MainWindow::onEditorDirty(bool dirty)
{
    const QString star = dirty ? QStringLiteral("*") : QString();
    const QString name = m_currentFile.isEmpty()
                             ? QStringLiteral("CodeReviewBrowser")
                             : QFileInfo(m_currentFile).fileName();
    setWindowTitle(QStringLiteral("%1%2 - CodeReviewBrowser").arg(star, name));
}

void MainWindow::onFileChangedExternally(const QString &filePath)
{
    m_treePane->clearProbeCache();
    m_listPane->clearProbeCache();
    if (filePath != m_currentFile) {
        return;
    }
    if (!m_editorPane->isDirty()) {
        m_editorPane->loadFile(filePath);
        return;
    }
    const auto answer = QMessageBox::question(
        this, QStringLiteral("File changed on disk"),
        QStringLiteral("\"%1\" was modified externally. Reload and discard your "
                       "unsaved changes?")
            .arg(QFileInfo(filePath).fileName()),
        QMessageBox::Yes | QMessageBox::No);
    if (answer == QMessageBox::Yes) {
        m_editorPane->loadFile(filePath);
    }
}

bool MainWindow::promptSaveIfDirty()
{
    if (!m_editorPane->isDirty()) {
        return true;
    }
    const auto answer = QMessageBox::information(
        this, QStringLiteral("Unsaved changes"),
        QStringLiteral("\"%1\" has unsaved changes. Save them before continuing?")
            .arg(QFileInfo(m_currentFile).fileName()),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Cancel) {
        return false;
    }
    if (answer == QMessageBox::Save) {
        QString error;
        if (!saveCurrentFile(&error)) {
            QMessageBox::warning(this, QStringLiteral("Save failed"), error);
            return false;
        }
    }
    return true;
}

bool MainWindow::saveCurrentFile(QString *error)
{
    const QString path = m_currentFile;
    const bool ok = m_editorPane->save(error);
    if (ok) {
        m_watcher->suppressPath(path); // the event arrives later
    }
    m_watcher->watchFile(path);
    return ok;
}

void MainWindow::saveSelection()
{
    if (m_root.isEmpty()) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Save Selection"),
        QDir(m_root).filePath(QStringLiteral("selection.json")),
        QStringLiteral("JSON (*.json);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!m_selection->saveManifest(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("Save Selection"), error);
    }
}

void MainWindow::loadSelection()
{
    if (m_root.isEmpty()) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Load Selection"), m_root,
        QStringLiteral("JSON (*.json);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }
    m_selection->requestLoadManifest(path);
}

void MainWindow::exportBundle(bool toClipboard)
{
    if (m_root.isEmpty() || m_selection->selectedFiles().isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Export codetree.txt"),
                                 QStringLiteral("No files are selected for export."));
        return;
    }
    // The export reads from disk, so offer to save editor changes first.
    if (!promptSaveIfDirty()) {
        return;
    }
    QString outputPath;
    if (!toClipboard) {
        outputPath = QFileDialog::getSaveFileName(
            this, QStringLiteral("Export codetree.txt"),
            QDir(m_root).filePath(QStringLiteral("codetree.txt")),
            QStringLiteral("Text Files (*.txt);;All Files (*)"));
        if (outputPath.isEmpty()) {
            return;
        }
    }
    statusBar()->showMessage(QStringLiteral("Exporting..."));
    m_selection->requestExport(outputPath, toClipboard);
}

void MainWindow::setZoomPercent(int percent)
{
    m_editorPane->setZoomPercent(percent);
    updateStatus();
}

void MainWindow::setThemeMode(ThemeManager::Mode mode)
{
    m_theme->setMode(mode);
}

void MainWindow::setReadOnly(bool readOnly)
{
    m_editorPane->setReadOnly(readOnly);
    if (m_saveAction) {
        m_saveAction->setEnabled(!readOnly);
    }
    updateStatus();
}

void MainWindow::updateStatus()
{
    const auto stats = m_selectionStats;
    const QString parts[] = {
        m_editorPane->isReadOnly() ? QStringLiteral("RO") : QString(),
        m_editorPane->isShowingMarkdownPreview()
            ? QStringLiteral("MD Preview")
            : QString(),
        QStringLiteral("Ln %1, Col %2")
            .arg(m_editorPane->cursorLine())
            .arg(m_editorPane->cursorColumn()),
        QStringLiteral("%1 lines").arg(m_editorPane->lineCount()),
        m_editorPane->encodingLabel(),
        m_editorPane->lineEndingLabel(),
        QStringLiteral("%1 bytes").arg(m_editorPane->byteSize()),
        QStringLiteral("Zoom %1%").arg(m_editorPane->zoomPercent()),
        QStringLiteral("Selection: %1 files | %2 bytes | %3 lines")
            .arg(stats.fileCount)
            .arg(stats.totalBytes)
            .arg(stats.totalLines),
    };
    QStringList nonEmpty;
    for (const QString &part : parts) {
        if (!part.isEmpty()) {
            nonEmpty.append(part);
        }
    }
    statusBar()->showMessage(nonEmpty.join(QStringLiteral(" | ")));
}

void MainWindow::readSettings()
{
    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("geometry")).toByteArray());
    restoreState(settings.value(QStringLiteral("windowState")).toByteArray());
    m_splitter->restoreState(
        settings.value(QStringLiteral("splitterState")).toByteArray());
    const int savedTheme = settings.value(QStringLiteral("theme"), 0).toInt();
    m_theme->setMode(savedTheme >= 0 && savedTheme <= 2
                         ? static_cast<ThemeManager::Mode>(savedTheme)
                         : ThemeManager::Mode::System);
    setZoomPercent(settings.value(QStringLiteral("zoom"), 100).toInt());
    setReadOnly(settings.value(QStringLiteral("readOnly"), true).toBool());
    m_readOnlyAction->setChecked(m_editorPane->isReadOnly());
    const bool previewDefault = true;
    const bool previewEnabled =
        settings.value(QStringLiteral("markdownPreview"), previewDefault).toBool();
    m_editorPane->setMarkdownPreviewEnabled(previewEnabled);
    m_previewAction->setChecked(m_editorPane->isMarkdownPreviewEnabled());
    m_recentFolders = settings.value(QStringLiteral("recentFolders")).toStringList();
    populateRecentMenu();
    const QString lastRoot = settings.value(QStringLiteral("lastRoot")).toString();
    if (!lastRoot.isEmpty() && QFileInfo::exists(lastRoot)) {
        openRoot(lastRoot);
    } else {
        updateHistoryActions();
    }
}

void MainWindow::writeSettings()
{
    QSettings settings;
    settings.setValue(QStringLiteral("geometry"), saveGeometry());
    settings.setValue(QStringLiteral("windowState"), saveState());
    settings.setValue(QStringLiteral("splitterState"), m_splitter->saveState());
    settings.setValue(QStringLiteral("theme"), static_cast<int>(m_theme->mode()));
    settings.setValue(QStringLiteral("zoom"), m_editorPane->zoomPercent());
    settings.setValue(QStringLiteral("readOnly"), m_editorPane->isReadOnly());
    settings.setValue(
        QStringLiteral("markdownPreview"), m_editorPane->isMarkdownPreviewEnabled());
    settings.setValue(QStringLiteral("recentFolders"), m_recentFolders);
    settings.setValue(QStringLiteral("lastRoot"), m_root);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (promptSaveIfDirty()) {
        event->accept();
    } else {
        event->ignore();
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent *event)
{
    const QList<QUrl> urls = event->mimeData()->urls();
    if (urls.isEmpty()) {
        return;
    }
    const QString local = urls.first().toLocalFile();
    const QFileInfo info(local);
    if (info.isDir()) {
        openRoot(local);
    } else if (info.isFile()) {
        openFile(local);
    }
    event->acceptProposedAction();
}

#include "mainwindow.moc"
