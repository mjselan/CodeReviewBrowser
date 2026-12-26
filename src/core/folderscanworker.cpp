#include "folderscanworker.h"

#include "core/textfileio.h"

#include <QDir>
#include <QDirIterator>

#include <algorithm>

namespace {

bool pathLess(const QString &lhs, const QString &rhs)
{
    const int fold = QString::compare(lhs.toCaseFolded(), rhs.toCaseFolded());
    return fold != 0 ? fold < 0 : lhs < rhs;
}

} // namespace

void FolderScanWorker::scan(const QString &root, const QString &absoluteDir,
                            const QString &relativeDir, bool applyCheck,
                            bool checked)
{
    m_cancel.store(false, std::memory_order_relaxed);

    QStringList allFiles;
    QDirIterator countIt(absoluteDir,
                         QDir::Files | QDir::NoDotAndDotDot,
                         QDirIterator::Subdirectories);
    while (countIt.hasNext()) {
        if (m_cancel.load(std::memory_order_relaxed)) {
            emit finished(absoluteDir, relativeDir, {}, applyCheck, checked, true);
            return;
        }
        countIt.next();
        allFiles.append(countIt.filePath());
    }

    const int total = allFiles.size();
    QStringList eligible;
    for (int i = 0; i < total; ++i) {
        if (m_cancel.load(std::memory_order_relaxed)) {
            emit finished(absoluteDir, relativeDir, {}, applyCheck, checked, true);
            return;
        }
        if (TextFileIO::probeFile(allFiles[i]).kind == TextFileIO::FileKind::Text) {
            const QString rel = QDir(root).relativeFilePath(allFiles[i]);
            if (!rel.isEmpty() && !rel.startsWith(QStringLiteral(".."))) {
                eligible.append(rel);
            }
        }
        if ((i + 1) % 128 == 0 || i + 1 == total) {
            emit progress((i + 1) * 100 / std::max(1, total));
        }
    }
    std::sort(eligible.begin(), eligible.end(), pathLess);
    emit finished(absoluteDir, relativeDir, eligible, applyCheck, checked, false);
}
