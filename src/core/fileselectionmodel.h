#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVector>
#include <Qt>

class FolderScanWorker;
class QThread;

class FileSelectionModel : public QObject {
    Q_OBJECT

public:
    struct Stats {
        int fileCount = 0;
        qint64 totalBytes = 0;
        qint64 totalLines = 0;
    };

    explicit FileSelectionModel(QObject *parent = nullptr);
    ~FileSelectionModel() override;

    void setRoot(const QString &root);
    QString root() const { return m_root; }

    void setFileChecked(const QString &relativePath, bool checked);
    bool isFileChecked(const QString &relativePath) const;
    void setFolderChecked(const QString &relativeDir, bool checked);
    Qt::CheckState folderCheckState(const QString &relativeDir) const;

    QStringList selectedFiles() const;
    Stats stats() const;
    void clear();
    void invalidateCache();

    bool saveManifest(const QString &filePath, QString *error = nullptr) const;
    bool loadManifest(const QString &filePath, QString *error = nullptr);
    void setAutoPersist(bool enabled) { m_autoPersist = enabled; }
    void cancelPendingScan();

signals:
    void changed();
    void folderStatesChanged();
    void scanStarted(const QString &relativeDir, bool interactive);
    void scanProgress(int percent);
    void scanFinished();

private slots:
    void onScanFinished(const QString &absoluteDir, const QString &relativeDir,
                        const QStringList &files, bool applyCheck,
                        bool checked, bool canceled, quint64 id);

private:
    struct ScanRequest {
        QString dir;
        bool interactive = false;
        bool checked = false;
    };

    QString normalizeRelative(const QString &path) const;
    QString normalizeFolderRelative(const QString &path) const;
    Qt::CheckState stateForFiles(const QStringList &eligible) const;
    void refreshCachedStates();
    void enqueueScan(const ScanRequest &request);
    void startNextScan();
    QString settingsKey() const;
    void persist();
    void restorePersisted();

    QString m_root;
    QStringList m_selected; // canonical relative paths, kept sorted
    bool m_autoPersist = true;

    // Cached eligible text files per absolute folder and tri-state per
    // relative folder. Folder scans run on a worker thread so painting the
    // tree/list never performs synchronous recursive disk I/O.
    mutable QHash<QString, QStringList> m_eligibleCache;
    mutable QHash<QString, Qt::CheckState> m_stateCache;
    struct FileStat {
        qint64 size = 0;
        qint64 mtime = 0;
        int lines = 0;
    };
    mutable QHash<QString, FileStat> m_statCache;

    QThread *m_scanThread = nullptr;
    FolderScanWorker *m_worker = nullptr;
    QVector<ScanRequest> m_queue;
    ScanRequest m_inFlight;
    bool m_scanRunning = false;
    quint64 m_lastId = 0;
    quint64 m_activeId = 0; // results with any other id are stale
};
