#include "core/codetreeexporter.h"
#include "core/textfileio.h"
#include "ui/codehighlighter.h"
#include "ui/texteditorpane.h"

#include <QColor>
#include <QFile>
#include <QTextCharFormat>
#include <QTextDocument>
#include <QTextLayout>
#include <QTemporaryDir>
#include <QtTest>

namespace {

// QSyntaxHighlighter formats live in the block's QTextLayout, not in the
// document's character format table.
QColor colorForText(const QTextDocument &doc, const QString &needle,
                    int occurrence = 0)
{
    const QString plain = doc.toPlainText();
    qsizetype index = -1;
    for (int i = 0; i <= occurrence; ++i) {
        index = plain.indexOf(needle, index + 1);
        if (index < 0) {
            return QColor();
        }
    }

    qsizetype offset = index;
    for (QTextBlock block = doc.firstBlock(); block.isValid();
         block = block.next()) {
        if (offset < block.length()) {
            const QTextLayout *layout = block.layout();
            for (const auto &range : layout->formats()) {
                if (offset >= range.start && offset < range.start + range.length
                    && range.format.hasProperty(
                        QTextCharFormat::ForegroundBrush)) {
                    return range.format.foreground().color();
                }
            }
            return QColor();
        }
        offset -= block.length();
    }
    return QColor();
}

bool hasForeground(const QTextDocument &doc, const QString &needle)
{
    return colorForText(doc, needle).isValid();
}

QTextBlock blockAt(const QTextDocument &doc, int index)
{
    QTextBlock block = doc.firstBlock();
    for (int i = 0; i < index && block.isValid(); ++i) {
        block = block.next();
    }
    return block;
}

class CountingHighlighter : public CodeHighlighter {
    Q_OBJECT

public:
    using CodeHighlighter::CodeHighlighter;
    int highlightCalls = 0;

protected:
    void highlightBlock(const QString &text) override
    {
        ++highlightCalls;
        CodeHighlighter::highlightBlock(text);
    }
};

} // namespace

class TestCodeHighlighter : public QObject {
    Q_OBJECT

private slots:
    void cppKeywordsStringsAndComments()
    {
        QTextDocument doc;
        CodeHighlighter highlighter(&doc);
        highlighter.setLanguage(QStringLiteral("cpp"));
        doc.setPlainText(QStringLiteral(
            "int main() {\n"
            "    const char *s = \"int keyword\";\n"
            "    // int in line comment\n"
            "    /* multi\n"
            "       int in block comment */\n"
            "    int x = 42;\n"
            "}\n"));
        doc.setModified(false);
        highlighter.rehighlight();
        QVERIFY(!doc.isModified());

        const auto light = CodeHighlighter::lightColors();
        QCOMPARE(colorForText(doc, QStringLiteral("int"), 0), light.keyword);
        QCOMPARE(colorForText(doc, QStringLiteral("main"), 0), light.function);
        QCOMPARE(colorForText(doc, QStringLiteral("keyword"), 0), light.string);
        QVERIFY(colorForText(doc, QStringLiteral("keyword"), 0) != light.keyword);
        QCOMPARE(colorForText(doc, QStringLiteral("int in line comment")),
                 light.comment);
        QCOMPARE(colorForText(doc, QStringLiteral("int in block comment")),
                 light.comment);
        QCOMPARE(colorForText(doc, QStringLiteral("42")), light.number);

        // The block comment stays open across the line boundary and closes on
        // the following block.
        QVERIFY(blockAt(doc, 3).userState() != 0);
        QCOMPARE(blockAt(doc, 4).userState(), 0);
    }

    void markdownHeadingsAndFences()
    {
        QTextDocument doc;
        CodeHighlighter highlighter(&doc);
        highlighter.setLanguage(QStringLiteral("md"));
        doc.setPlainText(QStringLiteral(
            "# Title\n"
            "```cpp\n"
            "# Not a heading\n"
            "**bold** and `code`\n"
            "```\n"
            "## After\n"));
        highlighter.rehighlight();

        const auto light = CodeHighlighter::lightColors();
        QCOMPARE(colorForText(doc, QStringLiteral("# Title")), light.heading);
        QVERIFY(!hasForeground(doc, QStringLiteral("# Not a heading")));
        QCOMPARE(colorForText(doc, QStringLiteral("**bold**")), light.emphasis);
        QCOMPARE(colorForText(doc, QStringLiteral("`code`")), light.codeSpan);
        QCOMPARE(colorForText(doc, QStringLiteral("## After")), light.heading);
        QVERIFY(doc.findBlock(1).userState() != 0);
        QCOMPARE(doc.findBlock(3).userState(), 0);
    }

    void jsonAndIniHighlighting()
    {
        QTextDocument doc;
        CodeHighlighter highlighter(&doc);
        highlighter.setLanguage(QStringLiteral("json"));
        doc.setPlainText(QStringLiteral(
            "{\"key\": true, \"num\": 42, \"value\": \"false\"}"));
        highlighter.rehighlight();

        const auto light = CodeHighlighter::lightColors();
        QCOMPARE(colorForText(doc, QStringLiteral("\"key\"")), light.attribute);
        QCOMPARE(colorForText(doc, QStringLiteral("\"value\"")), light.attribute);
        QCOMPARE(colorForText(doc, QStringLiteral("true")), light.keyword);
        QCOMPARE(colorForText(doc, QStringLiteral("42")), light.number);
        QCOMPARE(colorForText(doc, QStringLiteral("\"false\"")), light.string);
        QVERIFY(colorForText(doc, QStringLiteral("\"false\""))
                != light.keyword);

        doc.clear();
        highlighter.setLanguage(QStringLiteral("ini"));
        doc.setPlainText(QStringLiteral(
            "[section]\n"
            "; leading comment\n"
            "key = 123 # trailing comment\n"));
        highlighter.rehighlight();
        QCOMPARE(colorForText(doc, QStringLiteral("[section]")), light.heading);
        QCOMPARE(colorForText(doc, QStringLiteral("; leading comment")),
                 light.comment);
        QCOMPARE(colorForText(doc, QStringLiteral("key")), light.attribute);
        QCOMPARE(colorForText(doc, QStringLiteral("123")), light.number);
        QCOMPARE(colorForText(doc, QStringLiteral("trailing comment")),
                 light.comment);
    }

    void longLineGuard()
    {
        QTextDocument doc;
        CodeHighlighter highlighter(&doc);
        highlighter.setLanguage(QStringLiteral("cpp"));
        const QString blob = QStringLiteral("int keyword; ")
                             + QString(9000, u'x')
                             + QStringLiteral(" // comment");
        doc.setPlainText(blob);
        doc.setModified(false);
        highlighter.rehighlight();
        QVERIFY(!doc.isModified());
        QVERIFY(doc.firstBlock().layout()->formats().isEmpty());
    }

    void darkModeSwitchesColorsAndRehighlights()
    {
        QTextDocument doc;
        CountingHighlighter highlighter(&doc);
        doc.setPlainText(QStringLiteral("int x = 1;\nint y = 2;\n"));
        highlighter.setLanguage(QStringLiteral("cpp"));
        QCOMPARE(highlighter.language(), QStringLiteral("cpp"));
        QVERIFY(highlighter.highlightCalls >= 2);
        const int afterLanguage = highlighter.highlightCalls;

        highlighter.setLanguage(QStringLiteral("cpp"));
        QCOMPARE(highlighter.highlightCalls, afterLanguage);
        QVERIFY(!highlighter.isDarkMode());
        QCOMPARE(colorForText(doc, QStringLiteral("int"), 0),
                 CodeHighlighter::lightColors().keyword);

        highlighter.setDarkMode(true);
        QVERIFY(highlighter.isDarkMode());
        QCOMPARE(highlighter.highlightCalls, afterLanguage + 2);
        QCOMPARE(colorForText(doc, QStringLiteral("int"), 0),
                 CodeHighlighter::darkColors().keyword);

        const int afterDark = highlighter.highlightCalls;
        highlighter.setDarkMode(true);
        QCOMPARE(highlighter.highlightCalls, afterDark);
    }

    void editorPaneLosslessAndReadOnly()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("sample.cpp"));
        const QByteArray bytes = "\xEF\xBB\xBF"
                                 "int main() {\r\n"
                                 "    return 0;\r\n"
                                 "}\r\n";
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();

        TextEditorPane pane;
        QString error;
        QVERIFY(pane.loadFile(path, &error));
        QVERIFY(error.isEmpty());
        QVERIFY(!pane.isDirty());
        QCOMPARE(pane.encodingLabel(),
                 TextFileIO::encodingLabel(TextFileIO::Encoding::Utf8Bom));
        QCOMPARE(pane.lineEndingLabel(),
                 TextFileIO::lineEndingLabel(TextFileIO::LineEnding::Crlf));

        pane.setReadOnly(true);
        qDebug() << "RO after true" << pane.isReadOnly();
        QVERIFY(pane.isReadOnly());
        QVERIFY(!pane.save(&error));
        QVERIFY(!error.isEmpty());

        pane.setReadOnly(false);
        qDebug() << "RO after false" << pane.isReadOnly() << "dirty" << pane.isDirty();
        QVERIFY(!pane.isReadOnly());
        QVERIFY(!pane.isDirty());
        QVERIFY(pane.save(&error));
        QVERIFY(error.isEmpty());
        QFile check(path);
        QVERIFY(check.open(QIODevice::ReadOnly));
        QCOMPARE(check.readAll(), bytes);
    }

    void fenceLanguageExtensions()
    {
        QCOMPARE(CodeTreeExporter::fenceLanguage(QStringLiteral("a.toml")),
                 QStringLiteral("ini"));
        QCOMPARE(CodeTreeExporter::fenceLanguage(QStringLiteral("a.ps1")),
                 QStringLiteral("ps1"));
        QCOMPARE(CodeTreeExporter::fenceLanguage(QStringLiteral("a.cs")),
                 QStringLiteral("cs"));
        QCOMPARE(CodeTreeExporter::fenceLanguage(QStringLiteral("a.rs")),
                 QStringLiteral("rs"));
        QCOMPARE(CodeTreeExporter::fenceLanguage(QStringLiteral("a.go")),
                 QStringLiteral("go"));
        QCOMPARE(CodeTreeExporter::fenceLanguage(QStringLiteral("a.java")),
                 QStringLiteral("java"));
        QCOMPARE(CodeTreeExporter::fenceLanguage(QStringLiteral("a.pro")),
                 QStringLiteral("pro"));
    }
};

int runCodeHighlighterTests(int argc, char *argv[])
{
    TestCodeHighlighter test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_codehighlighter.moc"
