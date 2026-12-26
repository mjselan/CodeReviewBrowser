#include "codetreeexporter.h"

#include "core/pathutil.h"
#include "core/textfileio.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>

#include <algorithm>
#include <memory>
#include <vector>

namespace CodeTreeExporter {
namespace {

struct Node {
    QString name;
    bool isFile = false;
    QString relativePath; // only meaningful for files
    std::vector<std::unique_ptr<Node>> children;

    Node *child(const QString &childName)
    {
        for (const auto &entry : children) {
            if (entry->name == childName) {
                return entry.get();
            }
        }
        auto added = std::make_unique<Node>();
        added->name = childName;
        Node *raw = added.get();
        children.push_back(std::move(added));
        return raw;
    }
};

bool nameLess(const std::unique_ptr<Node> &lhs, const std::unique_ptr<Node> &rhs)
{
    const int fold = QString::compare(lhs->name.toCaseFolded(),
                                      rhs->name.toCaseFolded());
    return fold != 0 ? fold < 0 : lhs->name < rhs->name;
}

void sortChildren(Node &node)
{
    std::sort(node.children.begin(), node.children.end(), nameLess);
    for (auto &child : node.children) {
        if (!child->isFile) {
            sortChildren(*child);
        }
    }
}

void renderChildren(const Node &parent, const QString &prefix, QStringList &lines)
{
    for (std::size_t i = 0; i < parent.children.size(); ++i) {
        const Node &node = *parent.children[i];
        const bool last = i + 1 == parent.children.size();
        const QString connector = last ? QStringLiteral("└── ")
                                       : QStringLiteral("├── ");
        const QString childPrefix = prefix + (last ? QStringLiteral("    ")
                                                   : QStringLiteral("│   "));
        if (node.isFile) {
            lines << prefix + connector + QStringLiteral("📄 ")
                         + QDir::toNativeSeparators(node.relativePath);
        } else {
            lines << prefix + connector + QStringLiteral("📁 ") + node.name;
            renderChildren(node, childPrefix, lines);
        }
    }
}

QStringList sortedUnique(const QStringList &files)
{
    QStringList result;
    for (const QString &raw : files) {
        const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(raw.trimmed()));
        if (PathUtil::isSafeRelative(clean)) {
            result.append(clean);
        }
    }
    std::sort(result.begin(), result.end(), [](const QString &lhs, const QString &rhs) {
        const int fold = QString::compare(lhs.toCaseFolded(), rhs.toCaseFolded());
        return fold != 0 ? fold < 0 : lhs < rhs;
    });
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

} // namespace

QString fenceLanguage(const QString &filePath)
{
    const QString fileName = QFileInfo(filePath).fileName().toLower();
    if (fileName == QStringLiteral("cmakelists.txt") || fileName.endsWith(u".cmake")) {
        return QStringLiteral("cmake");
    }
    const QString ext = QFileInfo(filePath).suffix().toLower();
    if (ext == QStringLiteral("cpp") || ext == QStringLiteral("cc")
        || ext == QStringLiteral("cxx") || ext == QStringLiteral("c")) {
        return QStringLiteral("cpp");
    }
    if (ext == QStringLiteral("h") || ext == QStringLiteral("hpp")
        || ext == QStringLiteral("hh") || ext == QStringLiteral("hxx")) {
        return QStringLiteral("h");
    }
    static const QHash<QString, QString> languages{
        {QStringLiteral("json"), QStringLiteral("json")},
        {QStringLiteral("ini"), QStringLiteral("ini")},
        {QStringLiteral("cfg"), QStringLiteral("ini")},
        {QStringLiteral("py"), QStringLiteral("py")},
        {QStringLiteral("xml"), QStringLiteral("xml")},
        {QStringLiteral("md"), QStringLiteral("md")},
        {QStringLiteral("txt"), QStringLiteral("txt")},
        {QStringLiteral("js"), QStringLiteral("js")},
        {QStringLiteral("ts"), QStringLiteral("ts")},
        {QStringLiteral("qml"), QStringLiteral("qml")},
        {QStringLiteral("sh"), QStringLiteral("sh")},
        {QStringLiteral("bat"), QStringLiteral("bat")},
        {QStringLiteral("yml"), QStringLiteral("yaml")},
        {QStringLiteral("yaml"), QStringLiteral("yaml")},
        {QStringLiteral("html"), QStringLiteral("html")},
        {QStringLiteral("css"), QStringLiteral("css")},
        {QStringLiteral("sql"), QStringLiteral("sql")},
        {QStringLiteral("cmake"), QStringLiteral("cmake")},
        {QStringLiteral("toml"), QStringLiteral("ini")},
        {QStringLiteral("ps1"), QStringLiteral("ps1")},
        {QStringLiteral("cs"), QStringLiteral("cs")},
        {QStringLiteral("rs"), QStringLiteral("rs")},
        {QStringLiteral("go"), QStringLiteral("go")},
        {QStringLiteral("java"), QStringLiteral("java")},
        {QStringLiteral("pro"), QStringLiteral("pro")},
        {QStringLiteral("cmd"), QStringLiteral("bat")},
        {QStringLiteral("markdown"), QStringLiteral("md")},
    };
    return languages.value(ext);
}

QString fenceForContent(const QString &content)
{
    qsizetype longest = 0;
    qsizetype run = 0;
    for (QChar ch : content) {
        if (ch == u'`') {
            ++run;
            longest = std::max(longest, run);
        } else {
            run = 0;
        }
    }
    return QString(std::max<qsizetype>(3, longest + 1), u'`');
}

QString treeHeader(const QStringList &relativeFiles)
{
    Node root;
    for (const QString &rel : sortedUnique(relativeFiles)) {
        const QStringList parts = rel.split(u'/', Qt::SkipEmptyParts);
        Node *current = &root;
        for (qsizetype i = 0; i < parts.size(); ++i) {
            const bool isFile = i + 1 == parts.size();
            if (isFile) {
                auto file = std::make_unique<Node>();
                file->name = parts.at(i);
                file->isFile = true;
                file->relativePath = rel;
                current->children.push_back(std::move(file));
            } else {
                current = current->child(parts.at(i));
            }
        }
    }
    sortChildren(root);

    QStringList lines;
    for (std::size_t i = 0; i < root.children.size(); ++i) {
        const Node &top = *root.children[i];
        const bool last = i + 1 == root.children.size();
        if (top.isFile) {
            lines << QStringLiteral("📄 ") + QDir::toNativeSeparators(top.relativePath);
        } else {
            lines << QStringLiteral("📁 ") + top.name;
            renderChildren(top, last ? QString() : QStringLiteral("│   "), lines);
        }
    }
    return lines.join(u'\n');
}

Result build(const QString &root, const QStringList &relativeFiles)
{
    Result result;
    const QStringList files = sortedUnique(relativeFiles);

    // Only files actually exported appear in the tree header. Missing,
    // unreadable, binary, and oversized paths are reported via skipped.
    QStringList included;
    QVector<TextFileIO::Document> docs;
    for (const QString &rel : files) {
        const QString absolute = QDir(root).absoluteFilePath(rel);
        if (!PathUtil::isWithinRoot(root, absolute)) {
            result.skipped.append(rel);
            continue;
        }
        const TextFileIO::Document doc = TextFileIO::load(absolute);
        if (doc.binary || doc.tooLarge || !doc.error.isEmpty()) {
            result.skipped.append(rel);
            continue;
        }
        included.append(rel);
        docs.append(doc);
    }

    QString out = treeHeader(included);
    out += QStringLiteral("\n\n");

    QString lastDir;
    bool haveDir = false;
    for (qsizetype i = 0; i < included.size(); ++i) {
        const QString &rel = included[i];
        const TextFileIO::Document &doc = docs[i];
        const qsizetype slash = rel.lastIndexOf(u'/');
        const QString relDir = slash < 0 ? QString() : rel.left(slash);
        if (!relDir.isEmpty() && (!haveDir || relDir != lastDir)) {
            out += QStringLiteral("// Directory: ") + QDir::toNativeSeparators(relDir)
                   + QStringLiteral("\n\n");
            lastDir = relDir;
            haveDir = true;
        }

        const QString fence = fenceForContent(doc.text);
        out += QStringLiteral("// File: ") + QDir::toNativeSeparators(rel)
               + QStringLiteral("\n\n");
        out += fence + fenceLanguage(rel) + QStringLiteral("\n");
        out += doc.text;
        if (!doc.text.isEmpty() && !doc.text.endsWith(u'\n')) {
            out += u'\n';
        }
        out += fence + QStringLiteral("\n\n");

        ++result.fileCount;
        result.totalBytes += doc.byteSize;
        result.totalLines += doc.lineCount;
    }
    result.content = out;
    return result;
}

bool writeToFile(const QString &root, const QStringList &relativeFiles,
                 const QString &outputPath, Result *result, QString *error)
{
    const Result built = build(root, relativeFiles);
    if (result) {
        *result = built;
    }
    QSaveFile file(outputPath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    const QByteArray bytes = built.content.toUtf8();
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    return true;
}

} // namespace CodeTreeExporter
