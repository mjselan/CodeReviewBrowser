#include "core/codetreeexporter.h"

#include <QDir>
#include <QFile>
#include <QObject>
#include <QTemporaryDir>
#include <QtTest>

class TestCodeTreeExporter : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        QVERIFY(m_dir.isValid());
        QVERIFY(QDir().mkpath(m_dir.filePath(QStringLiteral("src/api"))));
        QVERIFY(QDir().mkpath(m_dir.filePath(QStringLiteral("src/ui"))));
        write(QStringLiteral("src/api/ConversationModel.cpp"), "int answer = 42;\n");
        write(QStringLiteral("src/api/ConversationModel.h"), "#pragma once\n");
        write(QStringLiteral("src/main.cpp"), "int main() { return 0; }\n");
        write(QStringLiteral("src/ui/MainWindow.cpp"), "// window\n");
        write(QStringLiteral("src/ui/MainWindow.h"), "#pragma once\n");
        write(QStringLiteral("src/image.bin"), QByteArray("\0\0\1", 3));
    }

    void deterministicTreeHeader()
    {
        const QStringList files{
            QStringLiteral("src/ui/MainWindow.h"),
            QStringLiteral("src/main.cpp"),
            QStringLiteral("src/api/ConversationModel.h"),
            QStringLiteral("src/ui/MainWindow.cpp"),
            QStringLiteral("src/api/ConversationModel.cpp"),
        };
        const auto native = [](const QString &rel) {
            return QDir::toNativeSeparators(rel);
        };
        const QString expected =
            QStringLiteral("📁 src\n"
                           "├── 📁 api\n"
                           "│   ├── 📄 %1\n"
                           "│   └── 📄 %2\n"
                           "├── 📄 %3\n"
                           "└── 📁 ui\n"
                           "    ├── 📄 %4\n"
                           "    └── 📄 %5")
                .arg(native(QStringLiteral("src/api/ConversationModel.cpp")),
                     native(QStringLiteral("src/api/ConversationModel.h")),
                     native(QStringLiteral("src/main.cpp")),
                     native(QStringLiteral("src/ui/MainWindow.cpp")),
                     native(QStringLiteral("src/ui/MainWindow.h")));
        QCOMPARE(CodeTreeExporter::treeHeader(files), expected);
    }

    void bundleOrderAndTotals()
    {
        const QStringList files{
            QStringLiteral("src/main.cpp"),
            QStringLiteral("src/api/ConversationModel.cpp"),
            QStringLiteral("src/api/ConversationModel.h"),
            QStringLiteral("src/ui/MainWindow.cpp"),
            QStringLiteral("src/ui/MainWindow.h"),
            QStringLiteral("src/missing.cpp"),
            QStringLiteral("src/image.bin"),
        };
        const auto result = CodeTreeExporter::build(m_dir.path(), files);
        QCOMPARE(result.fileCount, 5);
        QCOMPARE(result.totalBytes, qint64(17 + 13 + 25 + 10 + 13));
        QCOMPARE(result.totalLines, 5);
        QCOMPARE(result.skipped,
                 (QStringList{QStringLiteral("src/image.bin"),
                              QStringLiteral("src/missing.cpp")}));

        const auto native = [](const QString &rel) {
            return QDir::toNativeSeparators(rel);
        };
        const QString content = result.content;
        QVERIFY(content.startsWith(QStringLiteral("📁 src\n")));
        const int apiHeader = content.indexOf(
            QStringLiteral("// Directory: ") + native(QStringLiteral("src/api")));
        const int uiHeader = content.indexOf(
            QStringLiteral("// Directory: ") + native(QStringLiteral("src/ui")));
        const int mainFile = content.indexOf(
            QStringLiteral("// File: ") + native(QStringLiteral("src/main.cpp")));
        QVERIFY(apiHeader > 0);
        QVERIFY(mainFile > apiHeader);
        QVERIFY(uiHeader > mainFile);
        QVERIFY(content.contains(QStringLiteral("```cpp\nint main() { return 0; }\n```")));
        QVERIFY(content.contains(QStringLiteral("```h\n#pragma once\n```")));
        QVERIFY(!content.contains(QStringLiteral("missing.cpp")));
        QVERIFY(!content.contains(QStringLiteral("image.bin")));
    }

    void fenceCollisionEscaping()
    {
        QCOMPARE(CodeTreeExporter::fenceLanguage(QStringLiteral("CMakeLists.txt")),
                 QStringLiteral("cmake"));
        QCOMPARE(CodeTreeExporter::fenceLanguage(QStringLiteral("foo.h")),
                 QStringLiteral("h"));
        QCOMPARE(CodeTreeExporter::fenceLanguage(QStringLiteral("foo.unknown")),
                 QString());
        QCOMPARE(CodeTreeExporter::fenceForContent(QStringLiteral("plain text")),
                 QStringLiteral("```"));
        QCOMPARE(CodeTreeExporter::fenceForContent(QStringLiteral("```fenced```")),
                 QStringLiteral("````"));
        QCOMPARE(CodeTreeExporter::fenceForContent(QStringLiteral("``````")),
                 QString(7, u'`'));

        write(QStringLiteral("docs.md"), QStringLiteral("```cpp\nint x;\n```\n").toUtf8());
        const auto result = CodeTreeExporter::build(
            m_dir.path(), QStringList{QStringLiteral("docs.md")});
        QCOMPARE(result.fileCount, 1);
        QVERIFY(result.content.contains(
            QStringLiteral("````md\n```cpp\nint x;\n```\n````")));
    }

    void writeToFile()
    {
        const QString out = m_dir.filePath(QStringLiteral("codetree.txt"));
        CodeTreeExporter::Result result;
        QString error;
        QVERIFY(CodeTreeExporter::writeToFile(
            m_dir.path(), QStringList{QStringLiteral("src/main.cpp")},
            out, &result, &error));
        QVERIFY(error.isEmpty());
        QCOMPARE(result.fileCount, 1);
        QFile file(out);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(file.readAll()), result.content);
    }

private:
    void write(const QString &relativePath, const QByteArray &content)
    {
        QFile file(m_dir.filePath(relativePath));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }

    QTemporaryDir m_dir;
};

int runCodeTreeExporterTests(int argc, char *argv[])
{
    TestCodeTreeExporter test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_codetreeexporter.moc"
