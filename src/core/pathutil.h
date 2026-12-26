#pragma once

#include <QString>

namespace PathUtil {

// True for relative paths that stay inside their root. Allows names such as
// "..notes" while rejecting "..", "../foo", and absolute paths.
bool isSafeRelative(const QString &relativePath);

// Compares canonical paths so symlinks inside the root cannot escape it.
bool isWithinRoot(const QString &root, const QString &candidatePath);

// Case-folding-aware strict weak ordering with an exact-string tiebreak, used
// everywhere selection lists are sorted or binary-searched.
bool pathLess(const QString &lhs, const QString &rhs);

} // namespace PathUtil
