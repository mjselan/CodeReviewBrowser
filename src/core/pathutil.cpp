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
    const QString canonicalRoot = rootInfo.isSymLink()
                                      ? rootInfo.canonicalFilePath()
                                      : QDir::cleanPath(rootInfo.absoluteFilePath());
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
    QString prefix = QDir::fromNativeSeparators(canonicalRoot);
    if (!prefix.endsWith(u'/')) {
        prefix += u'/';
    }
    const QString target = QDir::fromNativeSeparators(canonicalCandidate);
    return target.compare(prefix, sensitivity) == 0
           || target.startsWith(prefix, sensitivity);
}

} // namespace PathUtil
