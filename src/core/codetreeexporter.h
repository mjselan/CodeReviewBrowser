#pragma once

#include <QString>
#include <QStringList>

namespace CodeTreeExporter {

struct Result {
    QString content;
    QStringList skipped;
    int fileCount = 0;
    qint64 totalBytes = 0;
    qint64 totalLines = 0;
};

// Deterministic tree header using 📁/📄 and ├──/└──/│ connectors.
QString treeHeader(const QStringList &relativeFiles);

// Builds the codetree.txt bundle in sorted path order.
Result build(const QString &root, const QStringList &relativeFiles);

bool writeToFile(const QString &root, const QStringList &relativeFiles,
                 const QString &outputPath, Result *result = nullptr,
                 QString *error = nullptr);

QString fenceLanguage(const QString &filePath);
QString fenceForContent(const QString &content);

} // namespace CodeTreeExporter
