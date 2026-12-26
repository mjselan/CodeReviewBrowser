#include "folderscanworker.h"

#include "core/ignorerules.h"
#include "core/pathutil.h"
#include "core/textfileio.h"

#include <QDir>
#include <QFileInfo>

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
                            bool checked, quint64 id)
{
    IgnoreRules ignores = IgnoreRules::fromRoot(root);

    // Pruned iterative traversal: excluded directories (build, node_modules,
    // .git, .gitignore rules) are never entered. Symlinked directories are
    // not followed, and symlinked files escaping the root are rejected.
    QVector<QPair<QString, QString>> candidates;
    QVector<QPair<QString, QString>> dirs{{absoluteDir, relativeDir}};
    while (!dirs.isEmpty()) {
        if (m_wanted.load(std::memory_order_relaxed) != id) {
            emit finished(absoluteDir, relativeDir, {}, applyCheck, checked, true, id);
            return;
        }
        const auto [dir, rel] = dirs.takeLast();
        if (rel != QStringLiteral(".")
            && (IgnoreRules::isDefaultExcludedDir(QFileInfo(dir).fileName())
                || ignores.isIgnored(dir, true))) {
            continue;
        }
        if (QFile(dir + QStringLiteral("/.gitignore")).exists()) {
            ignores.loadGitignore(dir, rel);
        }
        const QDir directory(dir);
        const QFileInfoList entries = directory.entryInfoList(
            QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden);
        for (const QFileInfo &info : entries) {
            // Pruned traversal never follows symlinked directories; only
            // symlinks need a canonical-path check to prevent escaping root.
            if (info.isSymLink()
                && !PathUtil::isWithinRoot(root, info.absoluteFilePath())) {
                continue;
            }
            const QString abs = QDir::cleanPath(info.absoluteFilePath());
            const QString entryRel = QDir(root).relativeFilePath(abs);
            if (!PathUtil::isSafeRelative(entryRel)) {
                continue;
            }
            if (info.isDir()) {
                if (info.isSymLink()
                    || IgnoreRules::isDefaultExcludedDir(info.fileName())) {
                    continue;
                }
                dirs.append({info.absoluteFilePath(), entryRel});
            } else if (info.isFile()) {
                if (ignores.isIgnored(abs, false)) {
                    continue;
                }
                candidates.append({abs, entryRel});
            }
        }
    }

    const int total = candidates.size();
    QStringList eligible;
    for (int i = 0; i < total; ++i) {
        if (m_wanted.load(std::memory_order_relaxed) != id) {
            emit finished(absoluteDir, relativeDir, {}, applyCheck, checked, true, id);
            return;
        }
        if (TextFileIO::probeFile(candidates[i].first).kind
            == TextFileIO::FileKind::Text) {
            eligible.append(candidates[i].second);
        }
        if ((i + 1) % 128 == 0 || i + 1 == total) {
            emit progress((i + 1) * 100 / std::max(1, total));
        }
    }
    std::sort(eligible.begin(), eligible.end(), pathLess);
    emit finished(absoluteDir, relativeDir, eligible, applyCheck, checked, false, id);
}
