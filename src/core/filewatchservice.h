#pragma once

#include <QObject>
#include <QSet>
#include <QStringList>

class QFileSystemWatcher;
class QTimer;

class TestFileWatchService;

class FileWatchService : public QObject {
    Q_OBJECT

public:
    explicit FileWatchService(QObject *parent = nullptr);

    void setRoot(const QString &root);
    void watchFile(const QString &filePath);
    void unwatchFile(const QString &filePath);
    // Suppresses the watcher event caused by saving a file ourselves.
    void suppressPath(const QString &filePath);
    QString root() const { return m_root; }

signals:
    void directoriesChanged();
    void fileChangedExternally(const QString &filePath);

private:
    friend class TestFileWatchService;
    void addDirectoryTree(const QString &dir, int &budget);

    QString m_root;
    QFileSystemWatcher *m_watcher = nullptr;
    QTimer *m_dirDebounce = nullptr;
    QTimer *m_fileDebounce = nullptr;
    QSet<QString> m_watchedDirs;
    QSet<QString> m_pendingFiles;
    QSet<QString> m_suppressed;
};
