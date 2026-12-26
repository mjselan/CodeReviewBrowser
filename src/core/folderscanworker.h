#pragma once

#include <QObject>
#include <QStringList>

#include <atomic>

// Runs on a dedicated worker thread owned by FileSelectionModel. Recursively
// enumerates eligible text files without blocking the UI thread and supports
// cancellation at any point.
class FolderScanWorker : public QObject {
    Q_OBJECT

public:
    explicit FolderScanWorker(QObject *parent = nullptr) : QObject(parent) {}

    void cancel() { m_cancel.store(true, std::memory_order_relaxed); }

public slots:
    void scan(const QString &root, const QString &absoluteDir,
              const QString &relativeDir, bool applyCheck, bool checked);

signals:
    void progress(int percent);
    void finished(const QString &absoluteDir, const QString &relativeDir,
                  const QStringList &files, bool applyCheck, bool checked,
                  bool canceled);

private:
    std::atomic<bool> m_cancel{false};
};
