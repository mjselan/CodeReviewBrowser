#pragma once

#include "core/codetreeexporter.h"

#include <QHash>
#include <QObject>
#include <QStringList>

#include <atomic>

// Performs file-reading jobs off the UI thread: selection stats, codetree.txt
// export, and selection manifest loading. Each job carries a generation id so
// results from a previous root or superseded request can be ignored.
class FileOpsWorker : public QObject {
    Q_OBJECT

public:
    explicit FileOpsWorker(QObject *parent = nullptr) : QObject(parent) {}

    // Called from the UI thread; 0 cancels all in-flight work. Stats and
    // export/manifest/filter operations run on independent channels so
    // requesting stats never cancels an in-flight export or manifest load.
    void setWantedStats(quint64 id) { m_wantedStats.store(id, std::memory_order_relaxed); }
    void setWantedOps(quint64 id) { m_wantedOps.store(id, std::memory_order_relaxed); }

public slots:
    void clearStatCache() { m_statCache.clear(); }
    void computeStats(const QString &root, const QStringList &files, quint64 id);
    void exportBundle(const QString &root, const QStringList &files,
                      const QString &outputPath, bool toClipboard, quint64 id);
    void loadManifest(const QString &root, const QString &path, quint64 id);
    void filterSelection(const QString &root, const QStringList &candidates,
                         quint64 id);

signals:
    void statsComputed(int fileCount, qint64 totalBytes, qint64 totalLines,
                       quint64 id);
    void exportComputed(const CodeTreeExporter::Result &result,
                        bool toClipboard, const QString &error, quint64 id);
    void manifestLoaded(const QStringList &files, const QString &error,
                        quint64 id);

private:
    struct CachedStat {
        qint64 size = 0;
        qint64 mtime = 0;
        int lines = 0;
    };
    int countLines(const QString &path);

    std::atomic<quint64> m_wantedStats{0};
    std::atomic<quint64> m_wantedOps{0};
    QHash<QString, CachedStat> m_statCache;
};
