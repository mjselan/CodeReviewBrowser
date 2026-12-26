#include "ignorerules.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>

namespace {

const QStringList kExcludedDirs{
    QStringLiteral(".git"),
    QStringLiteral("build"),
    QStringLiteral("out"),
    QStringLiteral("node_modules"),
    QStringLiteral(".vs"),
    QStringLiteral(".qtcreator"),
    QStringLiteral("__pycache__"),
    QStringLiteral(".venv"),
    QStringLiteral("venv"),
};

} // namespace

bool IgnoreRules::isDefaultExcludedDir(const QString &dirName)
{
    return kExcludedDirs.contains(dirName.toLower());
}

QRegularExpression IgnoreRules::wildcardRegex(const QString &pattern)
{
    QString rx = QStringLiteral("^");
    for (qsizetype i = 0; i < pattern.size(); ++i) {
        const QChar c = pattern[i];
        if (c == u'*') {
            if (i + 1 < pattern.size() && pattern[i + 1] == u'*') {
                ++i;
                if (i + 1 < pattern.size() && pattern[i + 1] == u'/') {
                    ++i;
                    rx += QStringLiteral("(?:.*/)?");
                } else {
                    rx += QStringLiteral(".*");
                }
            } else {
                rx += QStringLiteral("[^/]*");
            }
        } else if (c == u'?') {
            rx += QStringLiteral("[^/]");
        } else {
            rx += QRegularExpression::escape(QString(c));
        }
    }
    rx += u'$';
    return QRegularExpression(rx);
}

void IgnoreRules::addLine(const QString &rawLine, const QString &base,
                          bool dirOnlyDefault)
{
    QString line = rawLine.trimmed();
    if (line.isEmpty() || line.startsWith(u'#')) {
        return;
    }
    Pattern pattern;
    if (line.startsWith(u'!')) {
        pattern.negated = true;
        line = line.mid(1).trimmed();
    }
    if (line.isEmpty()) {
        return;
    }
    if (line.endsWith(u'/')) {
        pattern.dirOnly = true;
        line.chop(1);
    } else if (dirOnlyDefault) {
        pattern.dirOnly = true;
    }
    if (line.startsWith(u'/')) {
        line.remove(0, 1);
    } else if (!line.contains(u'/')) {
        pattern.basenameOnly = true;
    }
    pattern.base = base;
    pattern.regex = wildcardRegex(line);
    if (pattern.regex.isValid()) {
        m_patterns.append(pattern);
    }
}

IgnoreRules IgnoreRules::fromRoot(const QString &root)
{
    IgnoreRules rules;
    rules.m_root = QDir::cleanPath(root);
    rules.loadGitignore(rules.m_root, QString());
    return rules;
}

void IgnoreRules::loadGitignore(const QString &absoluteDir,
                                const QString &relativeDir)
{
    QFile file(QDir(absoluteDir).filePath(QStringLiteral(".gitignore")));
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QString text = QString::fromUtf8(file.readAll());
    for (const QString &line : text.split(u'\n')) {
        addLine(line, relativeDir, false);
    }
}

bool IgnoreRules::isIgnored(const QString &absolutePath, bool isDir) const
{
    const QString clean = QDir::cleanPath(absolutePath);
    const QString rel = m_root.isEmpty() ? clean
                                         : QDir(m_root).relativeFilePath(clean);
    return isIgnoredRelative(rel, isDir);
}

bool IgnoreRules::isIgnoredRelative(const QString &relativePath, bool isDir) const
{
    QString rel = QDir::fromNativeSeparators(relativePath);
    while (rel.startsWith(u'/')) {
        rel.remove(0, 1);
    }
    if (rel.isEmpty() || rel == QStringLiteral(".")) {
        return false;
    }
    const QStringList segments = rel.split(u'/', Qt::SkipEmptyParts);
    // Default exclusions apply to any directory level and cannot be negated.
    if (isDir && std::any_of(segments.cbegin(), segments.cend(),
                             [](const QString &name) {
                                 return IgnoreRules::isDefaultExcludedDir(name);
                             })) {
        return true;
    }
    if (!isDir) {
        for (qsizetype i = 0; i + 1 < segments.size(); ++i) {
            if (IgnoreRules::isDefaultExcludedDir(segments[i])) {
                return true;
            }
        }
    }

    bool ignored = false;
    for (const Pattern &pattern : m_patterns) {
        if (pattern.dirOnly && !isDir) {
            continue;
        }
        QString candidate = rel;
        if (!pattern.base.isEmpty()) {
            const QString prefix = pattern.base + u'/';
            if (!candidate.startsWith(prefix)) {
                continue;
            }
            candidate = candidate.mid(prefix.size());
        }
        bool matched = false;
        if (pattern.basenameOnly) {
            for (const QString &segment : segments) {
                if (pattern.regex.match(segment).hasMatch()) {
                    matched = true;
                    break;
                }
            }
            // A basename pattern from a nested .gitignore only applies at or
            // below that directory; candidate is already relative to base.
            if (!pattern.base.isEmpty()) {
                matched = false;
                for (const QString &segment : candidate.split(u'/')) {
                    if (pattern.regex.match(segment).hasMatch()) {
                        matched = true;
                        break;
                    }
                }
            }
        } else {
            matched = pattern.regex.match(candidate).hasMatch();
        }
        if (matched) {
            ignored = !pattern.negated;
        }
    }
    return ignored;
}
