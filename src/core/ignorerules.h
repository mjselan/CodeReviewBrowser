#pragma once

#include <QRegularExpression>
#include <QString>
#include <QVector>

// Single source of truth for directories skipped by both the folder scanner
// and the filesystem watcher, plus optional .gitignore pattern matching.
class IgnoreRules {
public:
    static bool isDefaultExcludedDir(const QString &dirName);

    static IgnoreRules fromRoot(const QString &root);
    void loadGitignore(const QString &absoluteDir, const QString &relativeDir);

    bool isIgnored(const QString &absolutePath, bool isDir) const;
    bool isIgnoredRelative(const QString &relativePath, bool isDir) const;

private:
    struct Pattern {
        QRegularExpression regex;
        QString base; // directory (relative to root) containing the .gitignore
        bool basenameOnly = false;
        bool dirOnly = false;
        bool negated = false;
    };

    static QRegularExpression wildcardRegex(const QString &pattern);
    void addLine(const QString &line, const QString &base, bool dirOnlyDefault);

    QString m_root;
    QVector<Pattern> m_patterns;
};
