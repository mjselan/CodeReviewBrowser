#pragma once

#include <QColor>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QVector>

class QTextDocument;

class CodeHighlighter : public QSyntaxHighlighter {
    Q_OBJECT

public:
    struct SyntaxColors {
        QColor keyword;
        QColor type;
        QColor preprocessor;
        QColor string;
        QColor comment;
        QColor number;
        QColor function;
        QColor attribute;
        QColor heading;
        QColor emphasis;
        QColor codeSpan;
    };

    static SyntaxColors lightColors();
    static SyntaxColors darkColors();

    explicit CodeHighlighter(QTextDocument *parent = nullptr);

    void setLanguage(const QString &languageId);
    QString language() const { return m_language; }

    void setDarkMode(bool dark);
    bool isDarkMode() const { return m_darkMode; }

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

protected:
    void highlightBlock(const QString &text) override;

private:
    enum class Role {
        Keyword,
        Type,
        Preprocessor,
        String,
        Comment,
        Number,
        Function,
        Attribute,
        Heading,
        Emphasis,
        Strong,
        CodeSpan,
        Count
    };

    enum BlockState {
        StateNone = 0,
        StateCppComment = 1,
        StatePyTripleDouble = 2,
        StatePyTripleSingle = 3,
        StateXmlComment = 4,
        StateMdFenceBacktick = 5,
        StateMdFenceTilde = 6
    };

    struct Rule {
        QRegularExpression pattern;
        Role role = Role::Keyword;
        int captureGroup = 0;
    };

    void compileRules(const QString &languageId);
    void addRule(const QString &pattern, Role role, int captureGroup = 0,
                 QRegularExpression::PatternOptions options =
                     QRegularExpression::NoPatternOption);
    void updateFormats();
    void applyRules(const QString &text);
    void applyFormat(qsizetype start, qsizetype count, Role role);

    void highlightCStyle(const QString &text, bool blockComments,
                         const QString &lineComment,
                         bool singleQuoteStrings = true,
                         bool backtickStrings = false,
                         bool digitSeparators = false);
    void highlightHashComments(const QString &text);
    void highlightIniComments(const QString &text);
    void highlightPythonLexer(const QString &text);
    void highlightXmlLexer(const QString &text);
    void highlightMarkdown(const QString &text);

    QString m_language;
    bool m_darkMode = false;
    bool m_enabled = true;
    QVector<Rule> m_rules;
    QVector<QTextCharFormat> m_formats;
};
