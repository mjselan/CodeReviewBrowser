#include "filewatchservice.h"

#include "core/ignorerules.h"

#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QTimer>

namespace {
constexpr int kMaxWatchedDirs = 400;
}

FileWatchService::FileWatchService(QObject *parent)
    : QObject(parent),
      m_watcher(new QFileSystemWatcher(this)),
      m_dirDebounce(new QTimer(this)),
      m_fileDebounce(new QTimer(this))
{
    m_dirDebounce->setSingleShot(true);
    m_dirDebounce->setInterval(250);
    m_fileDebounce->setSingleShot(true);
    m_fileDebounce->setInterval(250);

    connect(m_watcher, &QFileSystemWatcher::directoryChanged,
            this, [this](const QString &dir) {
                // Forget removed folders so recreated ones get watched again.
                m_watchedDirs.removeIf([this](const QString &watched) {
                    if (QFileInfo(watched).isDir()) {
                        return false;
                    }
                    m_watcher->removePath(watched);
                    return true;
                });
                int budget = kMaxWatchedDirs - m_watchedDirs.size();
                const QDir changed(dir);
                for (const QString &child :
                     changed.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                    addDirectoryTree(changed.filePath(child), budget);
                }
                m_dirDebounce->start();
            });
    connect(m_dirDebounce, &QTimer::timeout,
            this, &FileWatchService::directoriesChanged);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
        if (m_suppressed.remove(path)) {
            // QSaveFile replaces the inode; restore the watch silently.
            m_watcher->addPath(path);
            return;
        }
        m_pendingFiles.insert(path);
        m_fileDebounce->start();
    });
    connect(m_fileDebounce, &QTimer::timeout, this, [this]() {
        const QSet<QString> files = m_pendingFiles;
        m_pendingFiles.clear();
        for (const QString &path : files) {
            if (QFileInfo::exists(path) && !m_watcher->files().contains(path)) {
                m_watcher->addPath(path);
            }
            emit fileChangedExternally(path);
        }
    });
}

void FileWatchService::addDirectoryTree(const QString &dir, int &budget)
{
    QStringList queue{dir};
    while (!queue.isEmpty() && budget > 0) {
        const QString current = QDir::cleanPath(queue.takeFirst());
        if (m_watchedDirs.contains(current) || !QFileInfo(current).isDir()) {
            continue;
        }
        const QString name = QFileInfo(current).fileName();
        if (IgnoreRules::isDefaultExcludedDir(name)) {
            continue;
        }
        m_watchedDirs.insert(current);
        m_watcher->addPath(current);
        --budget;
        const QDir directory(current);
        for (const QString &child :
             directory.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            queue.append(directory.filePath(child));
        }
    }
}

void FileWatchService::setRoot(const QString &root)
{
    // Stop any pending debounced notifications for the previous root so stale
    // fileChangedExternally signals cannot fire for the old repo.
    m_dirDebounce->stop();
    m_fileDebounce->stop();
    m_pendingFiles.clear();
    m_suppressed.clear();
    const QStringList files = m_watcher->files();
    if (!files.isEmpty()) {
        m_watcher->removePaths(files);
    }
    if (!m_watchedDirs.isEmpty()) {
        m_watcher->removePaths(m_watchedDirs.values());
        m_watchedDirs.clear();
    }
    m_root = root;
    if (!m_root.isEmpty()) {
        int budget = kMaxWatchedDirs;
        addDirectoryTree(m_root, budget);
    }
}

void FileWatchService::watchFile(const QString &filePath)
{
    if (!filePath.isEmpty() && QFileInfo::exists(filePath)) {
        m_watcher->addPath(filePath);
    }
}

void FileWatchService::unwatchFile(const QString &filePath)
{
    if (!filePath.isEmpty()) {
        m_watcher->removePath(filePath);
    }
}

void FileWatchService::suppressPath(const QString &filePath)
{
    m_suppressed.insert(filePath);
}
