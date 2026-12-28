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

// Returns the character format at the first occurrence of needle, or an
// invalid format if the needle has no format.
QTextCharFormat formatForText(const QTextDocument &doc, const QString &needle,
                              int occurrence = 0)
{
    const QString plain = doc.toPlainText();
    qsizetype index = -1;
    for (int i = 0; i <= occurrence; ++i) {
        index = plain.indexOf(needle, index + 1);
        if (index < 0) {
            return QTextCharFormat();
        }
    }

    qsizetype offset = index;
    for (QTextBlock block = doc.firstBlock(); block.isValid();
         block = block.next()) {
        if (offset < block.length()) {
            const QTextLayout *layout = block.layout();
            for (const auto &range : layout->formats()) {
                if (offset >= range.start && offset < range.start + range.length) {
                    return range.format;
                }
            }
            return QTextCharFormat();
        }
        offset -= block.length();
    }
    return QTextCharFormat();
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

    void cppControlFlowStaysKeyword()
    {
        QTextDocument doc;
        CodeHighlighter highlighter(&doc);
        highlighter.setLanguage(QStringLiteral("cpp"));
        doc.setPlainText(QStringLiteral(
            "if (x) {\n"
            "    while (y) {\n"
            "        return (0);\n"
            "    }\n"
            "}\n"
            "func();\n"));
        highlighter.rehighlight();

        const auto light = CodeHighlighter::lightColors();
        QCOMPARE(colorForText(doc, QStringLiteral("if")), light.keyword);
        QCOMPARE(colorForText(doc, QStringLiteral("while")), light.keyword);
        QCOMPARE(colorForText(doc, QStringLiteral("return")), light.keyword);
        QCOMPARE(colorForText(doc, QStringLiteral("func")), light.function);
        QVERIFY(colorForText(doc, QStringLiteral("if")) != light.function);
        QVERIFY(colorForText(doc, QStringLiteral("while")) != light.function);
        QVERIFY(colorForText(doc, QStringLiteral("return")) != light.function);
    }

    void cppDigitSeparatorsNotStrings()
    {
        QTextDocument doc;
        CodeHighlighter highlighter(&doc);
        highlighter.setLanguage(QStringLiteral("cpp"));
        doc.setPlainText(QStringLiteral(
            "int n = 1'000'000;\n"
            "char c = 'a';\n"
            "char d = '\\n';\n"));
        highlighter.rehighlight();

        const auto light = CodeHighlighter::lightColors();
        // Digit separators must not open single-quoted strings.
        QCOMPARE(colorForText(doc, QStringLiteral("1'000'000")), light.number);
        QVERIFY(colorForText(doc, QStringLiteral("1'000'000")) != light.string);
        // Ordinary char literals still work as before.
        QCOMPARE(colorForText(doc, QStringLiteral("'a'")), light.string);
        QCOMPARE(colorForText(doc, QStringLiteral("'\\n'")), light.string);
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
            "```\n"
            "**bold** and `code`\n"
            "## After\n"));
        highlighter.rehighlight();

        const auto light = CodeHighlighter::lightColors();
        QCOMPARE(colorForText(doc, QStringLiteral("# Title")), light.heading);
        QVERIFY(!hasForeground(doc, QStringLiteral("# Not a heading")));
        QCOMPARE(colorForText(doc, QStringLiteral("**bold**")), light.emphasis);
        QCOMPARE(colorForText(doc, QStringLiteral("`code`")), light.codeSpan);
        QCOMPARE(colorForText(doc, QStringLiteral("## After")), light.heading);
        QVERIFY(blockAt(doc, 1).userState() != 0);
        QCOMPARE(blockAt(doc, 3).userState(), 0);
    }

    void markdownBoldNotItalicAndFenceSplit()
    {
        QTextDocument doc;
        CodeHighlighter highlighter(&doc);
        highlighter.setLanguage(QStringLiteral("md"));
        doc.setPlainText(QStringLiteral(
            "**bold** and *italic*\n"
            "```cpp\n"
            "# Not a heading\n"
            "~~~\n"
            "still in fence\n"
            "```\n"
            "after\n"));
        highlighter.rehighlight();

        const auto light = CodeHighlighter::lightColors();
        // **bold** is Strong: bold weight, not italic (same emphasis color).
        QVERIFY(formatForText(doc, QStringLiteral("**bold**")).fontWeight()
                == QFont::Bold);
        QVERIFY(!formatForText(doc, QStringLiteral("**bold**")).fontItalic());
        // *italic* is Emphasis: italic.
        QVERIFY(formatForText(doc, QStringLiteral("*italic*")).fontItalic());
        QCOMPARE(colorForText(doc, QStringLiteral("**bold**")), light.emphasis);
        QCOMPARE(colorForText(doc, QStringLiteral("*italic*")), light.emphasis);

        // A ~~~ line must not close a ``` fence.
        QVERIFY(blockAt(doc, 1).userState() != 0);  // ``` fence opened
        QVERIFY(blockAt(doc, 3).userState() != 0);  // ~~~ does not close ```
        QVERIFY(blockAt(doc, 4).userState() != 0);  // still inside ```
        QCOMPARE(blockAt(doc, 5).userState(), 0);   // ``` closes the fence
    }

    void setEnabledClearsFormatsWhenDisabled()
    {
        QTextDocument doc;
        CodeHighlighter highlighter(&doc);
        highlighter.setLanguage(QStringLiteral("cpp"));
        doc.setPlainText(QStringLiteral("int x = 1;\n"));
        highlighter.rehighlight();
        QVERIFY(hasForeground(doc, QStringLiteral("int")));

        highlighter.setEnabled(false);
        QVERIFY(!hasForeground(doc, QStringLiteral("int")));
        QVERIFY(doc.firstBlock().layout()->formats().isEmpty());

        highlighter.setEnabled(true);
        QVERIFY(hasForeground(doc, QStringLiteral("int")));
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

    void jsonStringValuesStayString()
    {
        QTextDocument doc;
        CodeHighlighter highlighter(&doc);
        highlighter.setLanguage(QStringLiteral("json"));
        doc.setPlainText(QStringLiteral(
            "{\"msg\": \"true 123\", \"flag\": false, \"nested\": \"42\"}"));
        highlighter.rehighlight();

        const auto light = CodeHighlighter::lightColors();
        QCOMPARE(colorForText(doc, QStringLiteral("\"msg\"")), light.attribute);
        QCOMPARE(colorForText(doc, QStringLiteral("\"nested\"")), light.attribute);
        // Keywords/numbers inside a string value keep String color.
        QCOMPARE(colorForText(doc, QStringLiteral("\"true 123\"")), light.string);
        QCOMPARE(colorForText(doc, QStringLiteral("true"), 0), light.string);
        QCOMPARE(colorForText(doc, QStringLiteral("123"), 0), light.string);
        QCOMPARE(colorForText(doc, QStringLiteral("\"42\"")), light.string);
        QVERIFY(colorForText(doc, QStringLiteral("true")) != light.keyword);
        QVERIFY(colorForText(doc, QStringLiteral("123")) != light.number);
        // Unquoted keywords/numbers are unaffected.
        QCOMPARE(colorForText(doc, QStringLiteral("false")), light.keyword);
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

    void longLinePreservesBlockCommentState()
    {
        QTextDocument doc;
        CodeHighlighter highlighter(&doc);
        highlighter.setLanguage(QStringLiteral("cpp"));
        const QString longLine = QStringLiteral("/* ") + QString(9000, u'x');
        doc.setPlainText(QStringLiteral("/* start\n") + longLine
                         + QStringLiteral("\nend */"));
        highlighter.rehighlight();

        // A long line inside an open block comment must preserve StateCppComment
        // instead of resetting it to StateNone.
        QVERIFY(blockAt(doc, 0).userState() != 0);
        QVERIFY(blockAt(doc, 1).userState() != 0);
        QCOMPARE(blockAt(doc, 2).userState(), 0);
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
        QCOMPARE(highlighter.highlightCalls,
                 afterLanguage + doc.blockCount());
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
