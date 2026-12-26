#include "fileopsworker.h"

#include "core/ignorerules.h"
#include "core/pathutil.h"
#include "core/textfileio.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

int FileOpsWorker::countLines(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return 0;
    }
    qint64 breaks = 0;
    char last = 0;
    bool prevCr = false;
    bool hasContent = false;
    while (!file.atEnd()) {
        const QByteArray chunk = file.read(64 * 1024);
        if (chunk.isEmpty()) {
            break;
        }
        hasContent = true;
        for (char c : chunk) {
            if (c == '\r') {
                ++breaks;
                prevCr = true;
            } else if (c == '\n') {
                if (!prevCr) {
                    ++breaks;
                }
                prevCr = false;
            } else {
                prevCr = false;
            }
            last = c;
        }
    }
    if (!hasContent) {
        return 0;
    }
    const bool endsWithBreak = (last == '\n' || last == '\r');
    return static_cast<int>(breaks + (endsWithBreak ? 0 : 1));
}

void FileOpsWorker::computeStats(const QString &root, const QStringList &files,
                                 quint64 id)
{
    int fileCount = files.size();
    qint64 totalBytes = 0;
    qint64 totalLines = 0;
    for (const QString &rel : files) {
        if (m_wantedStats.load(std::memory_order_relaxed) != id) {
            return;
        }
        const QString abs = QDir(root).absoluteFilePath(rel);
        const QFileInfo info(abs);
        totalBytes += info.size();
        const qint64 mtime = info.lastModified().toMSecsSinceEpoch();
        auto cached = m_statCache.constFind(abs);
        if (cached != m_statCache.constEnd() && cached->size == info.size()
            && cached->mtime == mtime) {
            totalLines += cached->lines;
            continue;
        }
        const int lines = countLines(abs);
        m_statCache.insert(abs, {info.size(), mtime, lines});
        totalLines += lines;
    }
    emit statsComputed(fileCount, totalBytes, totalLines, id);
}

void FileOpsWorker::exportBundle(const QString &root, const QStringList &files,
                                 const QString &outputPath, bool toClipboard,
                                 quint64 id)
{
    CodeTreeExporter::Result result;
    QString error;
    if (m_wantedOps.load(std::memory_order_relaxed) != id) {
        return;
    }
    if (outputPath.isEmpty()) {
        result = CodeTreeExporter::build(root, files);
    } else if (!CodeTreeExporter::writeToFile(root, files, outputPath,
                                              &result, &error)) {
        // keep the error from writeToFile
    }
    if (m_wantedOps.load(std::memory_order_relaxed) != id) {
        return;
    }
    Q_UNUSED(toClipboard)
    emit exportComputed(result, toClipboard, error, id);
}

void FileOpsWorker::filterSelection(const QString &root,
                                    const QStringList &candidates, quint64 id)
{
    const IgnoreRules ignores = IgnoreRules::fromRoot(root);
    QStringList loaded;
    for (const QString &raw : candidates) {
        if (m_wantedOps.load(std::memory_order_relaxed) != id) {
            return;
        }
        const QString rel = QDir::cleanPath(QDir::fromNativeSeparators(raw.trimmed()));
        if (!PathUtil::isSafeRelative(rel)) {
            continue;
        }
        const QString abs = QDir(root).absoluteFilePath(rel);
        if (!PathUtil::isWithinRoot(root, abs) || ignores.isIgnored(abs, false)
            || TextFileIO::probeFile(abs).kind != TextFileIO::FileKind::Text) {
            continue;
        }
        loaded.append(rel);
    }
    std::sort(loaded.begin(), loaded.end(), PathUtil::pathLess);
    loaded.erase(std::unique(loaded.begin(), loaded.end()), loaded.end());
    emit manifestLoaded(loaded, QString(), id);
}

void FileOpsWorker::loadManifest(const QString &root, const QString &path,
                                 quint64 id)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        emit manifestLoaded({}, file.errorString(), id);
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        emit manifestLoaded({}, QStringLiteral("Invalid selection manifest JSON"),
                            id);
        return;
    }
    QStringList candidates;
    const QJsonArray array = doc.object().value(QStringLiteral("files")).toArray();
    for (const QJsonValue &value : array) {
        if (value.isString()) {
            candidates.append(value.toString());
        }
    }
    filterSelection(root, candidates, id);
}
