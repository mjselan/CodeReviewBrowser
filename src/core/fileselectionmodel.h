#pragma once

#include "core/codetreeexporter.h"

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVector>
#include <Qt>

class FileOpsWorker;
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
    // Returns the last asynchronously computed stats (never reads files).
    Stats stats() const { return m_cachedStats; }
    void clear();
    void invalidateCache();

    bool saveManifest(const QString &filePath, QString *error = nullptr) const;
    // Asynchronous file-reading operations (never block the UI thread).
    void requestStats();
    void requestExport(const QString &outputPath, bool toClipboard);
    void requestLoadManifest(const QString &filePath);

    void setAutoPersist(bool enabled) { m_autoPersist = enabled; }
    void cancelPendingScan();

signals:
    void changed();
    void folderStatesChanged();
    void statsReady(const Stats &stats);
    void exportReady(const CodeTreeExporter::Result &result,
                     bool toClipboard, const QString &error);
    void manifestLoadReady(const QStringList &files, const QString &error);
    void scanStarted(const QString &relativeDir, bool interactive);
    void scanProgress(int percent);
    void scanFinished();

private slots:
    void onScanFinished(const QString &absoluteDir, const QString &relativeDir,
                        const QStringList &files, bool applyCheck,
                        bool checked, bool canceled, quint64 id);
    void onStatsComputed(int fileCount, qint64 totalBytes, qint64 totalLines,
                         quint64 id);
    void onExportComputed(const CodeTreeExporter::Result &result,
                          bool toClipboard, const QString &error, quint64 id);
    void onManifestLoaded(const QStringList &files, const QString &error,
                          quint64 id);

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
    Stats m_cachedStats;

    // Cached eligible text files per absolute folder and tri-state per
    // relative folder. Folder scans run on a worker thread so painting the
    // tree/list never performs synchronous recursive disk I/O.
    mutable QHash<QString, QStringList> m_eligibleCache;
    mutable QHash<QString, Qt::CheckState> m_stateCache;

    QThread *m_scanThread = nullptr;
    FolderScanWorker *m_worker = nullptr;
    QVector<ScanRequest> m_queue;
    ScanRequest m_inFlight;
    bool m_scanRunning = false;
    quint64 m_lastId = 0;
    quint64 m_activeId = 0; // results with any other id are stale

    QThread *m_opsThread = nullptr;
    FileOpsWorker *m_opsWorker = nullptr;
    quint64 m_lastStatsId = 0;
    quint64 m_activeStatsId = 0;
    quint64 m_lastOpsId = 0;
    quint64 m_activeOpsId = 0;
    quint64 m_activeFilterId = 0;
    bool m_restoring = false;
};
