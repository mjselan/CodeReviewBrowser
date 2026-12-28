#include "fileselectionmodel.h"

#include "core/fileopsworker.h"
#include "core/folderscanworker.h"
#include "core/pathutil.h"
#include "core/textfileio.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QThread>

#include <algorithm>

FileSelectionModel::FileSelectionModel(QObject *parent)
    : QObject(parent),
      m_scanThread(new QThread(this)),
      m_worker(new FolderScanWorker),
      m_opsThread(new QThread(this)),
      m_opsWorker(new FileOpsWorker)
{
    m_worker->moveToThread(m_scanThread);
    connect(m_scanThread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &FolderScanWorker::progress,
            this, &FileSelectionModel::scanProgress);
    connect(m_worker, &FolderScanWorker::finished,
            this, &FileSelectionModel::onScanFinished);
    m_scanThread->start();

    m_opsWorker->moveToThread(m_opsThread);
    connect(m_opsThread, &QThread::finished, m_opsWorker, &QObject::deleteLater);
    connect(m_opsWorker, &FileOpsWorker::statsComputed,
            this, &FileSelectionModel::onStatsComputed);
    connect(m_opsWorker, &FileOpsWorker::exportComputed,
            this, &FileSelectionModel::onExportComputed);
    connect(m_opsWorker, &FileOpsWorker::manifestLoaded,
            this, &FileSelectionModel::onManifestLoaded);
    m_opsThread->start();

    connect(this, &FileSelectionModel::changed,
            this, &FileSelectionModel::requestStats);
}

FileSelectionModel::~FileSelectionModel()
{
    cancelPendingScan();
    if (m_opsWorker) {
        m_opsWorker->setWantedStats(0);
        m_opsWorker->setWantedOps(0);
    }
    m_activeStatsId = 0;
    m_scanThread->quit();
    m_scanThread->wait();
    m_opsThread->quit();
    m_opsThread->wait();
}

void FileSelectionModel::setRoot(const QString &root)
{
    const QFileInfo info(root);
    const QString canonical = info.isDir() ? info.canonicalFilePath()
                                           : QDir::cleanPath(root);
    if (m_root == canonical) {
        return;
    }
    cancelPendingScan();
    if (m_opsWorker) {
        m_opsWorker->setWantedStats(0);
        m_opsWorker->setWantedOps(0);
    }
    m_root = canonical;
    m_selected.clear();
    m_cachedStats = {};
    m_eligibleCache.clear();
    m_stateCache.clear();
    m_restoring = false;
    m_activeStatsId = 0;
    m_activeOpsId = 0;
    m_activeFilterId = 0;
    restorePersisted(); // reads QSettings only; file filtering runs on worker
    emit changed();
    emit folderStatesChanged();
    requestStats();
}

QString FileSelectionModel::normalizeRelative(const QString &path) const
{
    QString cleaned = QDir::fromNativeSeparators(path.trimmed());
    if (cleaned.isEmpty()) {
        return {};
    }
    if (!m_root.isEmpty()) {
        const QString absolute = QFileInfo(cleaned).isAbsolute()
                                     ? QDir::cleanPath(cleaned)
                                     : QDir::cleanPath(QDir(m_root).absoluteFilePath(cleaned));
        if (!PathUtil::isWithinRoot(m_root, absolute)) {
            return {};
        }
        // Resolve symlinked ancestors (e.g. /var -> /private/var on macOS) so
        // the relative path does not gain a bogus "../.." prefix. Only the
        // directory is canonicalized to keep the final entry name intact.
        const QFileInfo absoluteInfo(absolute);
        const QString canonicalDir = absoluteInfo.absoluteDir().canonicalPath();
        const QString target = canonicalDir.isEmpty()
                                   ? absolute
                                   : QDir(canonicalDir).filePath(absoluteInfo.fileName());
        const QString canonicalRoot = QFileInfo(m_root).canonicalFilePath();
        const QString base = canonicalRoot.isEmpty() ? m_root : canonicalRoot;
        cleaned = QDir(base).relativeFilePath(target);
        if (!PathUtil::isSafeRelative(cleaned)) {
            return {};
        }
    }
    cleaned = QDir::cleanPath(cleaned);
    while (cleaned.startsWith(QStringLiteral("./"))) {
        cleaned = cleaned.mid(2);
    }
    return PathUtil::isSafeRelative(cleaned) ? cleaned : QString();
}

QString FileSelectionModel::normalizeFolderRelative(const QString &path) const
{
    const QString rel = normalizeRelative(path);
    if (!rel.isEmpty()) {
        return rel;
    }
    const QString trimmed = QDir::fromNativeSeparators(path.trimmed());
    return (trimmed.isEmpty() || trimmed == QStringLiteral("."))
               ? QStringLiteral(".")
               : QString();
}

void FileSelectionModel::setFileChecked(const QString &relativePath, bool checked)
{
    const QString rel = normalizeRelative(relativePath);
    if (rel.isEmpty()) {
        return;
    }
    if (checked) {
        const QString absolute = QDir(m_root).absoluteFilePath(rel);
        if (TextFileIO::probeFile(absolute).kind != TextFileIO::FileKind::Text) {
            return;
        }
    }
    auto it = std::lower_bound(m_selected.begin(), m_selected.end(), rel, PathUtil::pathLess);
    bool modified = false;
    if (checked) {
        if (it == m_selected.end() || *it != rel) {
            m_selected.insert(it, rel);
            modified = true;
        }
    } else if (it != m_selected.end() && *it == rel) {
        m_selected.erase(it);
        modified = true;
    }
    if (modified) {
        persist();
        refreshCachedStates();
        emit changed();
    }
}

bool FileSelectionModel::isFileChecked(const QString &relativePath) const
{
    const QString rel = normalizeRelative(relativePath);
    return std::binary_search(m_selected.begin(), m_selected.end(), rel, PathUtil::pathLess);
}

Qt::CheckState FileSelectionModel::stateForFiles(const QStringList &eligible) const
{
    if (eligible.isEmpty()) {
        return Qt::Unchecked;
    }
    int checked = 0;
    for (const QString &rel : eligible) {
        if (std::binary_search(m_selected.begin(), m_selected.end(), rel, PathUtil::pathLess)) {
            ++checked;
        }
    }
    if (checked == 0) {
        return Qt::Unchecked;
    }
    return checked == eligible.size() ? Qt::Checked : Qt::PartiallyChecked;
}

void FileSelectionModel::refreshCachedStates()
{
    if (m_stateCache.isEmpty()) {
        return;
    }
    for (auto it = m_stateCache.begin(); it != m_stateCache.end(); ++it) {
        const QString absDir = QDir(m_root).absoluteFilePath(it.key());
        const auto files = m_eligibleCache.constFind(absDir);
        if (files != m_eligibleCache.constEnd()) {
            it.value() = stateForFiles(files.value());
        }
    }
    emit folderStatesChanged();
}

Qt::CheckState FileSelectionModel::folderCheckState(const QString &relativeDir) const
{
    const QString rel = normalizeFolderRelative(relativeDir);
    if (rel.isEmpty()) {
        return Qt::Unchecked;
    }
    const auto cached = m_stateCache.constFind(rel);
    if (cached != m_stateCache.constEnd()) {
        return cached.value();
    }
    const QString absDir = QDir(m_root).absoluteFilePath(rel);
    const auto eligible = m_eligibleCache.constFind(absDir);
    if (eligible != m_eligibleCache.constEnd()) {
        const Qt::CheckState state = stateForFiles(eligible.value());
        m_stateCache.insert(rel, state);
        return state;
    }
    // Never scan synchronously from model data() / view painting.
    const_cast<FileSelectionModel *>(this)->enqueueScan({rel, false, false});
    return Qt::Unchecked;
}

void FileSelectionModel::enqueueScan(const ScanRequest &incoming)
{
    ScanRequest request = incoming;
    request.dir = normalizeFolderRelative(incoming.dir);
    if (request.dir.isEmpty() || !m_worker) {
        return;
    }

    // Deduplicate by folder; interactive requests always win over passive
    // paint-triggered state requests for the same folder.
    for (ScanRequest &queued : m_queue) {
        if (queued.dir == request.dir) {
            if (request.interactive || !queued.interactive) {
                queued = request;
            }
            return;
        }
    }

    if (m_scanRunning) {
        if (request.interactive) {
            // A user action supersedes a passive scan, but never another
            // user action, which would otherwise be silently dropped.
            if (!m_inFlight.interactive) {
                m_worker->setWanted(0);
                m_queue.prepend(request);
            } else {
                m_queue.append(request);
            }
        } else {
            if (m_queue.size() > 64) {
                m_queue.removeLast();
            }
            m_queue.append(request);
        }
        return;
    }

    m_inFlight = request;
    m_scanRunning = true;
    emit scanStarted(request.dir, request.interactive);
    m_activeId = ++m_lastId;
    m_worker->setWanted(m_activeId);
    QMetaObject::invokeMethod(
        m_worker, "scan", Qt::QueuedConnection,
        Q_ARG(QString, m_root),
        Q_ARG(QString, QDir(m_root).absoluteFilePath(request.dir)),
        Q_ARG(QString, request.dir),
        Q_ARG(bool, request.interactive),
        Q_ARG(bool, request.checked),
        Q_ARG(quint64, m_activeId));
}

void FileSelectionModel::startNextScan()
{
    if (m_queue.isEmpty()) {
        m_scanRunning = false;
        emit scanFinished();
        return;
    }
    int index = 0;
    if (!m_queue.at(0).interactive) {
        for (int i = 1; i < m_queue.size(); ++i) {
            if (m_queue.at(i).interactive) {
                index = i;
                break;
            }
        }
    }
    const ScanRequest next = m_queue.takeAt(index);
    m_inFlight = next;
    m_scanRunning = true;
    emit scanStarted(next.dir, next.interactive);
    m_activeId = ++m_lastId;
    m_worker->setWanted(m_activeId);
    QMetaObject::invokeMethod(
        m_worker, "scan", Qt::QueuedConnection,
        Q_ARG(QString, m_root),
        Q_ARG(QString, QDir(m_root).absoluteFilePath(next.dir)),
        Q_ARG(QString, next.dir),
        Q_ARG(bool, next.interactive),
        Q_ARG(bool, next.checked),
        Q_ARG(quint64, m_activeId));
}

void FileSelectionModel::onScanFinished(const QString &absoluteDir,
                                        const QString &relativeDir,
                                        const QStringList &files,
                                        bool applyCheck, bool checked,
                                        bool canceled, quint64 id)
{
    if (id != m_activeId) {
        return; // canceled, or left over from a previous root
    }
    // Keep m_scanRunning true while emitting signals so re-entrant paint
    // requests enqueue instead of starting a second worker scan.
    m_scanRunning = true;
    if (canceled) {
        startNextScan();
        return;
    }

    m_eligibleCache.insert(absoluteDir, files);
    m_stateCache.insert(relativeDir, stateForFiles(files));

    if (applyCheck) {
        if (checked) {
            for (const QString &rel : files) {
                auto it = std::lower_bound(m_selected.begin(), m_selected.end(),
                                           rel, PathUtil::pathLess);
                if (it == m_selected.end() || *it != rel) {
                    m_selected.insert(it, rel);
                }
            }
        } else {
            QStringList remove = files;
            std::sort(remove.begin(), remove.end(), PathUtil::pathLess);
            QStringList kept;
            kept.reserve(m_selected.size());
            std::set_difference(m_selected.begin(), m_selected.end(),
                                remove.begin(), remove.end(),
                                std::back_inserter(kept), PathUtil::pathLess);
            m_selected = kept;
        }
        persist();
        refreshCachedStates();
        emit changed();
    } else {
        emit folderStatesChanged();
    }
    emit scanFinished();
    startNextScan();
}

void FileSelectionModel::setFolderChecked(const QString &relativeDir, bool checked)
{
    const QString rel = normalizeFolderRelative(relativeDir);
    if (rel.isEmpty()) {
        return;
    }
    const QString absDir = QDir(m_root).absoluteFilePath(rel);
    const auto cached = m_eligibleCache.constFind(absDir);
    if (cached != m_eligibleCache.constEnd()) {
        const QStringList files = cached.value();
        if (checked) {
            for (const QString &file : files) {
                auto it = std::lower_bound(m_selected.begin(), m_selected.end(),
                                           file, PathUtil::pathLess);
                if (it == m_selected.end() || *it != file) {
                    m_selected.insert(it, file);
                }
            }
        } else {
            QStringList remove = files;
            std::sort(remove.begin(), remove.end(), PathUtil::pathLess);
            QStringList kept;
            kept.reserve(m_selected.size());
            std::set_difference(m_selected.begin(), m_selected.end(),
                                remove.begin(), remove.end(),
                                std::back_inserter(kept), PathUtil::pathLess);
            m_selected = kept;
        }
        m_stateCache.insert(rel, stateForFiles(files));
        persist();
        refreshCachedStates();
        emit changed();
        return;
    }
    enqueueScan({rel, true, checked});
}

void FileSelectionModel::cancelPendingScan()
{
    m_queue.clear();
    m_inFlight = {};
    m_scanRunning = false;
    m_activeId = 0;
    if (m_worker) {
        m_worker->setWanted(0);
    }
}

void FileSelectionModel::invalidateCache()
{
    // A change on disk must not discard folder checks the user asked for.
    QVector<ScanRequest> pending;
    if (m_scanRunning && m_inFlight.interactive) {
        pending.append(m_inFlight);
    }
    for (const ScanRequest &queued : m_queue) {
        if (queued.interactive) {
            pending.append(queued);
        }
    }
    cancelPendingScan();
    m_eligibleCache.clear();
    m_stateCache.clear();
    if (m_opsWorker) {
        QMetaObject::invokeMethod(m_opsWorker, "clearStatCache");
    }
    for (const ScanRequest &request : pending) {
        enqueueScan(request);
    }
    emit folderStatesChanged();
}

QStringList FileSelectionModel::selectedFiles() const { return m_selected; }

void FileSelectionModel::requestStats()
{
    if (!m_opsWorker || m_restoring) {
        return;
    }
    m_activeStatsId = ++m_lastStatsId;
    m_opsWorker->setWantedStats(m_activeStatsId);
    QMetaObject::invokeMethod(m_opsWorker, "computeStats", Qt::QueuedConnection,
                              Q_ARG(QString, m_root),
                              Q_ARG(QStringList, m_selected),
                              Q_ARG(quint64, m_activeStatsId));
}

void FileSelectionModel::requestExport(const QString &outputPath,
                                       bool toClipboard)
{
    if (!m_opsWorker) {
        return;
    }
    // A restore in progress is superseded: never leave m_restoring stuck true.
    if (m_restoring) {
        m_restoring = false;
        m_activeFilterId = 0;
    }
    m_activeOpsId = ++m_lastOpsId;
    m_opsWorker->setWantedOps(m_activeOpsId);
    QMetaObject::invokeMethod(m_opsWorker, "exportBundle", Qt::QueuedConnection,
                              Q_ARG(QString, m_root),
                              Q_ARG(QStringList, m_selected),
                              Q_ARG(QString, outputPath),
                              Q_ARG(bool, toClipboard),
                              Q_ARG(quint64, m_activeOpsId));
}

void FileSelectionModel::requestLoadManifest(const QString &filePath)
{
    if (!m_opsWorker) {
        return;
    }
    // A restore in progress is superseded: never leave m_restoring stuck true.
    if (m_restoring) {
        m_restoring = false;
        m_activeFilterId = 0;
    }
    m_activeOpsId = ++m_lastOpsId;
    m_opsWorker->setWantedOps(m_activeOpsId);
    QMetaObject::invokeMethod(m_opsWorker, "loadManifest", Qt::QueuedConnection,
                              Q_ARG(QString, m_root),
                              Q_ARG(QString, filePath),
                              Q_ARG(quint64, m_activeOpsId));
}

void FileSelectionModel::onStatsComputed(int fileCount, qint64 totalBytes,
                                         qint64 totalLines, quint64 id)
{
    if (id != m_activeStatsId) {
        return;
    }
    m_cachedStats = {fileCount, totalBytes, totalLines};
    emit statsReady(m_cachedStats);
}

void FileSelectionModel::onExportComputed(
    const CodeTreeExporter::Result &result, bool toClipboard,
    const QString &error, quint64 id)
{
    if (id != m_activeOpsId) {
        return;
    }
    emit exportReady(result, toClipboard, error);
}

void FileSelectionModel::onManifestLoaded(const QStringList &files,
                                          const QString &error, quint64 id)
{
    if (m_restoring && id == m_activeFilterId) {
        m_restoring = false;
        m_activeFilterId = 0;
        if (error.isEmpty()) {
            m_selected = files;
            persist();
            refreshCachedStates();
            emit changed(); // triggers requestStats()
        }
        return;
    }
    if (id != m_activeOpsId) {
        return;
    }
    if (error.isEmpty()) {
        m_selected = files;
        persist();
        refreshCachedStates();
        emit changed();
    }
    emit manifestLoadReady(files, error);
}

void FileSelectionModel::clear()
{
    if (m_selected.isEmpty()) {
        return;
    }
    m_selected.clear();
    persist();
    refreshCachedStates();
    emit changed();
}

QString FileSelectionModel::settingsKey() const
{
    const QByteArray hash = QCryptographicHash::hash(
        m_root.toUtf8(), QCryptographicHash::Sha1);
    return QStringLiteral("selection/%1").arg(QString::fromLatin1(hash.toHex()));
}

void FileSelectionModel::persist()
{
    if (!m_autoPersist || m_root.isEmpty()) {
        return;
    }
    QJsonArray files;
    for (const QString &rel : m_selected) {
        files.append(rel);
    }
    QSettings settings;
    settings.setValue(settingsKey(), QJsonDocument(QJsonObject{
        {QStringLiteral("version"), 1},
        {QStringLiteral("files"), files},
    }).toJson(QJsonDocument::Compact));
}

void FileSelectionModel::restorePersisted()
{
    if (!m_autoPersist || m_root.isEmpty()) {
        return;
    }
    QSettings settings;
    const QByteArray json = settings.value(settingsKey()).toByteArray();
    if (json.isEmpty()) {
        return;
    }
    // Collect candidates only; filtering against disk happens on the worker.
    QStringList candidates;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    const QJsonArray files = doc.object().value(QStringLiteral("files")).toArray();
    for (const QJsonValue &value : files) {
        if (value.isString()) {
            candidates.append(value.toString());
        }
    }
    m_restoring = true;
    m_activeFilterId = ++m_lastOpsId;
    m_opsWorker->setWantedOps(m_activeFilterId);
    QMetaObject::invokeMethod(m_opsWorker, "filterSelection", Qt::QueuedConnection,
                              Q_ARG(QString, m_root),
                              Q_ARG(QStringList, candidates),
                              Q_ARG(quint64, m_activeFilterId));
}

bool FileSelectionModel::saveManifest(const QString &filePath, QString *error) const
{
    QJsonArray files;
    for (const QString &rel : m_selected) {
        files.append(rel);
    }
    QJsonObject object{
        {QStringLiteral("version"), 1},
        {QStringLiteral("rootName"), QFileInfo(m_root).fileName()},
        {QStringLiteral("files"), files},
    };
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    const QByteArray json = QJsonDocument(object).toJson(QJsonDocument::Indented);
    if (file.write(json) != json.size() || !file.commit()) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    return true;
}


