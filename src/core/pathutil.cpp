#include "pathutil.h"

#include <QDir>
#include <QFileInfo>

namespace PathUtil {

bool isSafeRelative(const QString &relativePath)
{
    QString rel = QDir::fromNativeSeparators(relativePath.trimmed());
    if (rel.isEmpty() || rel == QStringLiteral(".") || QDir::isAbsolutePath(rel)) {
        return false;
    }
    return rel != QStringLiteral("..") && !rel.startsWith(QStringLiteral("../"));
}

bool isWithinRoot(const QString &root, const QString &candidatePath)
{
    if (root.isEmpty() || candidatePath.isEmpty()) {
        return false;
    }
    const QFileInfo rootInfo(root);
    const QFileInfo candidateInfo(candidatePath);
    // Always resolve symlinks anywhere in the path (ancestors included),
    // so a symlinked /var or home dir cannot escape the root.
    const QString canonicalRoot = rootInfo.canonicalFilePath();
    const QString canonicalCandidate = candidateInfo.canonicalFilePath();
    if (canonicalRoot.isEmpty() || canonicalCandidate.isEmpty()) {
        return false;
    }
    const auto sensitivity =
#ifdef Q_OS_WIN
        Qt::CaseInsensitive;
#else
        Qt::CaseSensitive;
#endif
    const QString rootClean = QDir::fromNativeSeparators(canonicalRoot);
    const QString target = QDir::fromNativeSeparators(canonicalCandidate);
    // candidate == root is within the root.
    if (target.compare(rootClean, sensitivity) == 0) {
        return true;
    }
    // A trailing '/' on the prefix avoids sibling collisions (/proj vs /proj2).
    const QString prefix =
        rootClean.endsWith(u'/') ? rootClean : rootClean + u'/';
    return target.startsWith(prefix, sensitivity);
}

bool pathLess(const QString &lhs, const QString &rhs)
{
    const int fold = QString::compare(lhs.toCaseFolded(), rhs.toCaseFolded());
    return fold != 0 ? fold < 0 : lhs < rhs;
}

} // namespace PathUtil
