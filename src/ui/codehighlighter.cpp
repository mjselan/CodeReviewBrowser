#include "codehighlighter.h"

#include <QRegularExpression>
#include <QTextDocument>

namespace {

constexpr qsizetype kMaxHighlightedLineLength = 8192;

QString wordPattern(const char *words)
{
    const QStringList list = QString::fromLatin1(words).split(u' ');
    return QStringLiteral(R"re(\b(?:%1)\b)re").arg(list.join(u'|'));
}

QString numberPattern()
{
    return QStringLiteral(
        R"re(\b(?:0[xX][0-9a-fA-F_']+|0[bB][01_']+|0[oO][0-7_']+|\d+(?:\.\d*)?(?:[eE][+-]?\d+)?)(?:[uUlLfFdD]?)\b)re");
}

QString doubleQuotedString()
{
    return QStringLiteral(R"re("(?:\\.|[^"\\])*")re");
}

bool isAsciiHexDigit(QChar ch)
{
    return (ch >= u'0' && ch <= u'9') || (ch >= u'a' && ch <= u'f')
        || (ch >= u'A' && ch <= u'F');
}

} // namespace

// --- Presets -----------------------------------------------------------------

CodeHighlighter::SyntaxColors CodeHighlighter::lightColors()
{
    return SyntaxColors{
        QColor(QStringLiteral("#0000C0")), // keyword
        QColor(QStringLiteral("#007080")), // type
        QColor(QStringLiteral("#9A3C00")), // preprocessor
        QColor(QStringLiteral("#008000")), // string
        QColor(QStringLiteral("#608060")), // comment
        QColor(QStringLiteral("#B00040")), // number
        QColor(QStringLiteral("#6A1B9A")), // function
        QColor(QStringLiteral("#8A4B00")), // attribute
        QColor(QStringLiteral("#0B4F9C")), // heading
        QColor(QStringLiteral("#B05000")), // emphasis
        QColor(QStringLiteral("#6B3FA0"))  // codeSpan
    };
}

CodeHighlighter::SyntaxColors CodeHighlighter::darkColors()
{
    return SyntaxColors{
        QColor(QStringLiteral("#569CD6")), // keyword
        QColor(QStringLiteral("#4EC9B0")), // type
        QColor(QStringLiteral("#C586C0")), // preprocessor
        QColor(QStringLiteral("#CE9178")), // string
        QColor(QStringLiteral("#6A9955")), // comment
        QColor(QStringLiteral("#B5CEA8")), // number
        QColor(QStringLiteral("#DCDCAA")), // function
        QColor(QStringLiteral("#9CDCFE")), // attribute
        QColor(QStringLiteral("#75BEFF")), // heading
        QColor(QStringLiteral("#D7BA7D")), // emphasis
        QColor(QStringLiteral("#C586C0"))  // codeSpan
    };
}

CodeHighlighter::CodeHighlighter(QTextDocument *parent)
    : QSyntaxHighlighter(parent)
{
    m_formats.resize(static_cast<int>(Role::Count));
    updateFormats();
}

void CodeHighlighter::setLanguage(const QString &languageId)
{
    if (languageId == m_language) {
        return;
    }
    m_language = languageId;
    compileRules(languageId);
    rehighlight();
}

void CodeHighlighter::setDarkMode(bool dark)
{
    if (dark == m_darkMode) {
        return;
    }
    m_darkMode = dark;
    updateFormats();
    rehighlight();
}

void CodeHighlighter::setEnabled(bool enabled)
{
    if (enabled == m_enabled) {
        return;
    }
    m_enabled = enabled;
    rehighlight();
}

void CodeHighlighter::updateFormats()
{
    const SyntaxColors c = m_darkMode ? darkColors() : lightColors();
    auto set = [this](Role role, const QColor &color, bool bold = false,
                      bool italic = false) {
        QTextCharFormat format;
        format.setForeground(color);
        if (bold) {
            format.setFontWeight(QFont::Bold);
        }
        if (italic) {
            format.setFontItalic(true);
        }
        m_formats[static_cast<int>(role)] = format;
    };

    set(Role::Keyword, c.keyword, true);
    set(Role::Type, c.type);
    set(Role::Preprocessor, c.preprocessor);
    set(Role::String, c.string);
    set(Role::Comment, c.comment, false, true);
    set(Role::Number, c.number);
    set(Role::Function, c.function);
    set(Role::Attribute, c.attribute);
    set(Role::Heading, c.heading, true);
    set(Role::Emphasis, c.emphasis, false, true);
    set(Role::Strong, c.emphasis, true);
    set(Role::CodeSpan, c.codeSpan);
}

void CodeHighlighter::addRule(const QString &pattern, Role role, int captureGroup,
                              QRegularExpression::PatternOptions options)
{
    Rule rule;
    rule.pattern = QRegularExpression(pattern, options);
    rule.role = role;
    rule.captureGroup = captureGroup;
    m_rules.append(rule);
}

void CodeHighlighter::compileRules(const QString &languageId)
{
    m_rules.clear();
    if (languageId.isEmpty() || languageId == u"txt") {
        return;
    }

    if (languageId == u"cpp" || languageId == u"h") {
        addRule(QStringLiteral(R"re(\b([A-Za-z_]\w*)\s*(?=\())re"),
               Role::Function, 1);
        addRule(wordPattern("alignas alignof and and_eq asm auto bool break case "
                            "catch char char8_t char16_t char32_t class compl "
                            "const consteval constexpr constinit const_cast "
                            "continue co_await co_return co_yield decltype "
                            "default delete do double dynamic_cast else enum "
                            "explicit export extern false float for friend goto "
                            "if inline int long mutable namespace new noexcept "
                            "not not_eq nullptr operator or or_eq private "
                            "protected public register reinterpret_cast requires "
                            "return short signed sizeof static static_assert "
                            "static_cast struct switch template this thread_local "
                            "throw true try typedef typeid typename union unsigned "
                            "using virtual void volatile wchar_t while xor xor_eq"),
               Role::Keyword);
        addRule(QStringLiteral(R"re(\bQ[A-Z]\w*\b|\b(?:size_t|ptrdiff_t|int\d+_t|uint\d+_t|std::\w+)\b)re"),
               Role::Type);
        addRule(QStringLiteral(R"re(^\s*#\s*(?:include|define|undef|if|ifdef|ifndef|elif|else|endif|pragma|error|warning|line)\b)re"),
               Role::Preprocessor);
        addRule(QStringLiteral(R"re(\b(?:Q_OBJECT|Q_PROPERTY|Q_ENUM|Q_INVOKABLE|Q_SLOTS|Q_SIGNALS|Q_EMIT|signals|slots|emit)\b|\[\[[^\]]+\]\])re"),
               Role::Attribute);
        addRule(numberPattern(), Role::Number);
        return;
    }

    if (languageId == u"cs" || languageId == u"rs" || languageId == u"go"
        || languageId == u"java") {
        addRule(QStringLiteral(R"re(\b([A-Za-z_]\w*)\s*(?=\())re"),
               Role::Function, 1);
        if (languageId == u"cs") {
            addRule(wordPattern("abstract as base bool break byte case catch char "
                                "checked class const continue decimal default "
                                "delegate do double else enum event explicit "
                                "extern false finally fixed float for foreach "
                                "goto if implicit in int interface internal is "
                                "lock long namespace new null object operator "
                                "out override params private protected public "
                                "readonly ref return sbyte sealed short sizeof "
                                "stackalloc static string struct switch this "
                                "throw true try typeof uint ulong unchecked "
                                "unsafe ushort using virtual void volatile while "
                                "var async await get set record nameof"),
                   Role::Keyword);
        } else if (languageId == u"rs") {
            addRule(wordPattern("as async await break const continue crate dyn "
                                "else enum extern false fn for if impl in let "
                                "loop match mod move mut pub ref return self Self "
                                "static struct super trait true type unsafe use "
                                "where while bool char str i8 i16 i32 i64 i128 "
                                "isize u8 u16 u32 u64 u128 usize f32 f64"),
                   Role::Keyword);
        } else if (languageId == u"go") {
            addRule(wordPattern("break case chan const continue default defer "
                                "else fallthrough for func go goto if import "
                                "interface map package range return select struct "
                                "switch type var bool byte complex64 complex128 "
                                "error float32 float64 int int8 int16 int32 "
                                "int64 rune string uint uint8 uint16 uint32 "
                                "uint64 uintptr true false nil make new len cap "
                                "append copy delete panic recover"),
                   Role::Keyword);
        } else {
            addRule(wordPattern("abstract assert boolean break byte case catch "
                                "char class const continue default do double "
                                "else enum extends final finally float for goto "
                                "if implements import instanceof int interface "
                                "long native new package private protected "
                                "public return short static strictfp super "
                                "switch synchronized this throw throws transient "
                                "try void volatile while true false null var "
                                "record sealed permits yield"),
                   Role::Keyword);
        }
        addRule(numberPattern(), Role::Number);
        return;
    }

    if (languageId == u"cmake") {
        addRule(QStringLiteral(R"re(\b(?:if|elseif|else|endif|foreach|endforeach|while|endwhile|function|endfunction|macro|endmacro|include|set|unset|list|add_executable|add_library|target_link_libraries|target_include_directories|target_compile_definitions|find_package|install|option|message|project|cmake_minimum_required|add_subdirectory|file|string|math|return|break|continue)\b)re"),
               Role::Keyword);
        addRule(QStringLiteral(R"re(\$\{[A-Za-z0-9_.:+-]+\})re"),
               Role::Type);
        addRule(numberPattern(), Role::Number);
        return;
    }

    if (languageId == u"json") {
        addRule(QStringLiteral(R"re(\b-?(?:0|[1-9]\d*)(?:\.\d+)?(?:[eE][+-]?\d+)?\b)re"),
               Role::Number);
        addRule(wordPattern("true false null"), Role::Keyword);
        addRule(doubleQuotedString(), Role::String);
        addRule(QStringLiteral(R"re("(?:\\.|[^"\\])*"(?=\s*:))re"),
               Role::Attribute);
        return;
    }

    if (languageId == u"ini") {
        addRule(QStringLiteral(R"re(^\s*\[[^\]]+\])re"), Role::Heading);
        addRule(QStringLiteral(R"re(^\s*([A-Za-z0-9_.\-]+)\s*(?==))re"),
               Role::Attribute, 1);
        addRule(wordPattern("true false yes no on off"), Role::Keyword,
                0, QRegularExpression::CaseInsensitiveOption);
        addRule(numberPattern(), Role::Number);
        addRule(doubleQuotedString(), Role::String);
        addRule(QStringLiteral(R"re('(?:''|[^'])*')re"), Role::String);
        return;
    }

    if (languageId == u"py") {
        addRule(wordPattern("and as assert async await break class continue def "
                            "del elif else except finally for from global if "
                            "import in is lambda nonlocal not or pass raise "
                            "return try while with yield match case True False "
                            "None"),
               Role::Keyword);
        addRule(wordPattern("int float str bool list dict set tuple bytes "
                            "object type self cls Exception ValueError TypeError "
                            "KeyError RuntimeError"),
               Role::Type);
        addRule(QStringLiteral(R"re(^\s*@[A-Za-z_]\w*(?:\.[A-Za-z_]\w*)*)re"),
               Role::Attribute);
        addRule(QStringLiteral(R"re(\bdef\s+([A-Za-z_]\w*)\b)re"),
               Role::Function, 1);
        addRule(numberPattern(), Role::Number);
        return;
    }

    if (languageId == u"xml" || languageId == u"html") {
        addRule(QStringLiteral(R"re(</?[A-Za-z_][\w:.-]*|/?>)re"),
               Role::Keyword);
        addRule(QStringLiteral(R"re(\b([A-Za-z_:][\w:.-]*)\s*(?==))re"),
               Role::Attribute, 1);
        addRule(QStringLiteral(R"re(&[A-Za-z0-9#]+;)re"), Role::Type);
        return;
    }

    if (languageId == u"sh") {
        addRule(wordPattern("if then else elif fi for in do done while until "
                            "case esac function return export local source alias "
                            "unset set shift exit echo cd test"),
               Role::Keyword);
        addRule(QStringLiteral(R"re(\$[A-Za-z_]\w*|\$\{[^}]+\}|\$[0-9?$@#*!])re"),
               Role::Attribute);
        addRule(numberPattern(), Role::Number);
        return;
    }

    if (languageId == u"ps1") {
        addRule(wordPattern("function param begin process end if elseif else "
                            "switch for foreach while do until try catch finally "
                            "throw return break continue filter class enum using "
                            "export import local Write-Host Write-Output Get- "
                            "Set- New-"),
               Role::Keyword, 0, QRegularExpression::CaseInsensitiveOption);
        addRule(QStringLiteral(R"re(\$[A-Za-z_]\w*)re"), Role::Attribute);
        addRule(numberPattern(), Role::Number);
        return;
    }

    if (languageId == u"bat") {
        addRule(wordPattern("if else for in do goto call set echo off on exist "
                            "not defined equ neq lss leq gtr geq exit shift "
                            "pause rem"),
               Role::Keyword, 0, QRegularExpression::CaseInsensitiveOption);
        addRule(QStringLiteral(R"re(%[A-Za-z_][\w]*%|%%[A-Za-z_][\w]*|%[0-9])re"),
               Role::Attribute);
        addRule(doubleQuotedString(), Role::String);
        addRule(QStringLiteral(R"re(^\s*(?:rem\b|::).*$)re"), Role::Comment,
                0, QRegularExpression::CaseInsensitiveOption);
        return;
    }

    if (languageId == u"js" || languageId == u"ts" || languageId == u"qml") {
        addRule(QStringLiteral(R"re(\b([A-Za-z_$][\w$]*)\s*(?=\())re"),
               Role::Function, 1);
        addRule(wordPattern("break case catch class const continue debugger "
                            "default delete do else enum export extends false "
                            "finally for function if import in instanceof let "
                            "new null of return static super switch this throw "
                            "true try typeof var void while with yield async "
                            "await interface implements private protected "
                            "public readonly type as property signal anchors "
                            "Component Item"),
               Role::Keyword);
        addRule(numberPattern(), Role::Number);
        return;
    }

    if (languageId == u"css") {
        addRule(QStringLiteral(R"re(^\s*([A-Za-z_][\w-]*)\s*(?=:))re"),
               Role::Attribute, 1);
        addRule(QStringLiteral(R"re(@[A-Za-z_-]+)re"), Role::Preprocessor);
        addRule(wordPattern("none block inline flex grid absolute relative "
                            "hidden visible auto solid dashed bold italic "
                            "center left right top bottom"),
               Role::Keyword);
        addRule(numberPattern(), Role::Number);
        return;
    }

    if (languageId == u"sql") {
        addRule(wordPattern("SELECT FROM WHERE INSERT INTO VALUES UPDATE SET "
                            "DELETE CREATE TABLE DROP ALTER INDEX JOIN LEFT "
                            "RIGHT INNER OUTER ON GROUP BY ORDER HAVING LIMIT "
                            "AS AND OR NOT NULL TRUE FALSE PRIMARY KEY FOREIGN "
                            "REFERENCES UNIQUE DEFAULT"),
               Role::Keyword, 0, QRegularExpression::CaseInsensitiveOption);
        addRule(numberPattern(), Role::Number);
        return;
    }

    if (languageId == u"yaml") {
        addRule(QStringLiteral(R"re(^\s*([\w.\-/]+)\s*(?=:))re"),
               Role::Attribute, 1);
        addRule(wordPattern("true false yes no null ~"), Role::Keyword,
                0, QRegularExpression::CaseInsensitiveOption);
        addRule(numberPattern(), Role::Number);
        addRule(QStringLiteral(R"re(^\s*---\s*$|^\s*\.\.\.\s*$)re"),
               Role::Preprocessor);
        return;
    }

    if (languageId == u"pro") {
        addRule(wordPattern("QT CONFIG SOURCES HEADERS FORMS RESOURCES "
                            "INCLUDEPATH LIBS DEFINES TARGET TEMPLATE VERSION "
                            "DESTDIR OBJECTS_DIR MOC_DIR UI_DIR RCC_DIR "
                            "TRANSLATIONS contains equals include message error "
                            "warning isEmpty unix win32 macx debug release"),
               Role::Keyword);
        addRule(QStringLiteral(R"re(\$\$[A-Za-z_]\w*|\$\{[^}]+\})re"),
               Role::Attribute);
        addRule(numberPattern(), Role::Number);
        return;
    }

    if (languageId == u"md") {
        addRule(QStringLiteral(R"re(^\s{0,3}#{1,6}(?:\s+.*)?$)re"),
               Role::Heading);
        addRule(QStringLiteral(R"re(\[[^\]\n]+\]\([^)\n]*\))re"),
               Role::Attribute);
        addRule(QStringLiteral(R"re(\*[^*\n]+\*|_[^_\n]+_)re"),
               Role::Emphasis);
        addRule(QStringLiteral(R"re(\*\*[^*\n]+\*\*|__[^_\n]+__)re"),
               Role::Strong);
        addRule(QStringLiteral(R"re(`[^`\n]+`)re"), Role::CodeSpan);
    }
}

void CodeHighlighter::applyFormat(qsizetype start, qsizetype count, Role role)
{
    if (count > 0) {
        setFormat(static_cast<int>(start), static_cast<int>(count),
                  m_formats[static_cast<int>(role)]);
    }
}

void CodeHighlighter::applyRules(const QString &text)
{
    for (const Rule &rule : m_rules) {
        QRegularExpressionMatchIterator it = rule.pattern.globalMatch(text);
        while (it.hasNext()) {
            const QRegularExpressionMatch match = it.next();
            applyFormat(match.capturedStart(rule.captureGroup),
                        match.capturedLength(rule.captureGroup), rule.role);
        }
    }
}

// Lexers run after the word rules so strings and comments always win over
// keywords/numbers inside them, while never letting a comment marker inside a
// string (or vice versa) steal the wrong format.

void CodeHighlighter::highlightCStyle(const QString &text, bool blockComments,
                                      const QString &lineComment,
                                      bool singleQuoteStrings,
                                      bool backtickStrings,
                                      bool digitSeparators)
{
    const QChar line0 = lineComment.isEmpty() ? QChar() : lineComment.at(0);
    const QChar line1 = lineComment.size() > 1 ? lineComment.at(1) : QChar();

    qsizetype i = 0;
    if (blockComments && previousBlockState() == StateCppComment) {
        const qsizetype end = text.indexOf(QStringLiteral("*/"));
        if (end < 0) {
            applyFormat(0, text.size(), Role::Comment);
            setCurrentBlockState(StateCppComment);
            return;
        }
        applyFormat(0, end + 2, Role::Comment);
        i = end + 2;
    }

    while (i < text.size()) {
        const QChar ch = text.at(i);
        if (ch == u'"' || (singleQuoteStrings && ch == u'\'')
            || (backtickStrings && ch == u'`')) {
            // C++14 digit separators: 1'000'000 — a quote surrounded by hex
            // digits is not a string literal.
            if (singleQuoteStrings && ch == u'\'' && digitSeparators
                && i > 0 && i + 1 < text.size()
                && isAsciiHexDigit(text.at(i - 1))
                && isAsciiHexDigit(text.at(i + 1))) {
                ++i;
                continue;
            }
            const int start = i++;
            while (i < text.size()) {
                if (text.at(i) == u'\\') {
                    i += 2;
                    continue;
                }
                if (text.at(i) == ch) {
                    ++i;
                    break;
                }
                ++i;
            }
            applyFormat(start, i - start, Role::String);
            continue;
        }
        if (!line0.isNull() && ch == line0
            && (line1.isNull()
                || (i + 1 < text.size() && text.at(i + 1) == line1))) {
            applyFormat(i, text.size() - i, Role::Comment);
            break;
        }
        if (blockComments && ch == u'/' && i + 1 < text.size()
            && text.at(i + 1) == u'*') {
            const qsizetype end = text.indexOf(QStringLiteral("*/"), i + 2);
            if (end < 0) {
                applyFormat(i, text.size() - i, Role::Comment);
                setCurrentBlockState(StateCppComment);
                return;
            }
            applyFormat(i, end + 2 - i, Role::Comment);
            i = end + 2;
            continue;
        }
        ++i;
    }
}

void CodeHighlighter::highlightHashComments(const QString &text)
{
    qsizetype i = 0;
    while (i < text.size()) {
        const QChar ch = text.at(i);
        if (ch == u'"' || ch == u'\'') {
            const int start = i++;
            while (i < text.size()) {
                if (ch == u'"' && text.at(i) == u'\\') {
                    i += 2;
                    continue;
                }
                if (text.at(i) == ch) {
                    ++i;
                    break;
                }
                ++i;
            }
            applyFormat(start, i - start, Role::String);
            continue;
        }
        if (ch == u'#') {
            applyFormat(i, text.size() - i, Role::Comment);
            break;
        }
        ++i;
    }
}

void CodeHighlighter::highlightIniComments(const QString &text)
{
    qsizetype i = 0;
    while (i < text.size()) {
        const QChar ch = text.at(i);
        if (ch == u'"' || ch == u'\'') {
            const int start = i++;
            while (i < text.size()) {
                if (ch == u'"' && text.at(i) == u'\\') {
                    i += 2;
                    continue;
                }
                if (text.at(i) == ch) {
                    ++i;
                    break;
                }
                ++i;
            }
            applyFormat(start, i - start, Role::String);
            continue;
        }
        if (ch == u'#' || ch == u';') {
            applyFormat(i, text.size() - i, Role::Comment);
            break;
        }
        ++i;
    }
}

void CodeHighlighter::highlightPythonLexer(const QString &text)
{
    auto tripleAt = [&text](qsizetype index, QChar quote) {
        return index + 2 < text.size() && text.at(index) == quote
               && text.at(index + 1) == quote && text.at(index + 2) == quote;
    };

    qsizetype i = 0;
    if (previousBlockState() == StatePyTripleDouble
        || previousBlockState() == StatePyTripleSingle) {
        const QChar quote = previousBlockState() == StatePyTripleDouble ? u'"' : u'\'';
        qsizetype end = i;
        while (!tripleAt(end, quote) && end < text.size()) {
            ++end;
        }
        if (end >= text.size()) {
            applyFormat(0, text.size(), Role::String);
            setCurrentBlockState(previousBlockState());
            return;
        }
        applyFormat(0, end + 3, Role::String);
        i = end + 3;
    }

    while (i < text.size()) {
        if (tripleAt(i, u'"') || tripleAt(i, u'\'')) {
            const QChar quote = text.at(i);
            qsizetype end = i + 3;
            while (!tripleAt(end, quote) && end < text.size()) {
                ++end;
            }
            if (end >= text.size()) {
                applyFormat(i, text.size() - i, Role::String);
                setCurrentBlockState(quote == u'"' ? StatePyTripleDouble
                                                   : StatePyTripleSingle);
                return;
            }
            applyFormat(i, end + 3 - i, Role::String);
            i = end + 3;
            continue;
        }
        const QChar ch = text.at(i);
        if (ch == u'#' || ch == u'"' || ch == u'\'') {
            const int start = i++;
            if (ch == u'#') {
                applyFormat(start, text.size() - start, Role::Comment);
                break;
            }
            while (i < text.size()) {
                if (text.at(i) == u'\\') {
                    i += 2;
                    continue;
                }
                if (text.at(i) == ch) {
                    ++i;
                    break;
                }
                ++i;
            }
            applyFormat(start, i - start, Role::String);
            continue;
        }
        ++i;
    }
}

void CodeHighlighter::highlightXmlLexer(const QString &text)
{
    static const QString closeComment = QStringLiteral("-->");
    auto startsOpenComment = [&text](qsizetype index) {
        return index + 3 < text.size() && text.at(index) == u'<'
               && text.at(index + 1) == u'!' && text.at(index + 2) == u'-'
               && text.at(index + 3) == u'-';
    };

    qsizetype i = 0;
    if (previousBlockState() == StateXmlComment) {
        const qsizetype end = text.indexOf(closeComment);
        if (end < 0) {
            applyFormat(0, text.size(), Role::Comment);
            setCurrentBlockState(StateXmlComment);
            return;
        }
        applyFormat(0, end + closeComment.size(), Role::Comment);
        i = end + closeComment.size();
    }

    while (i < text.size()) {
        if (startsOpenComment(i)) {
            const qsizetype end = text.indexOf(closeComment, i + 4);
            if (end < 0) {
                applyFormat(i, text.size() - i, Role::Comment);
                setCurrentBlockState(StateXmlComment);
                return;
            }
            applyFormat(i, end + closeComment.size() - i, Role::Comment);
            i = end + closeComment.size();
            continue;
        }
        if (text.at(i) == u'"' || text.at(i) == u'\'') {
            const QChar quote = text.at(i);
            const int start = i++;
            while (i < text.size() && text.at(i) != quote) {
                ++i;
            }
            if (i < text.size()) {
                ++i;
            }
            applyFormat(start, i - start, Role::String);
            continue;
        }
        ++i;
    }
}

void CodeHighlighter::highlightMarkdown(const QString &text)
{
    static const QRegularExpression fenceOpenBacktick(
        QStringLiteral(R"re(^\s{0,3}`{3,})re"));
    static const QRegularExpression fenceOpenTilde(
        QStringLiteral(R"re(^\s{0,3}~{3,})re"));
    static const QRegularExpression fenceCloseBacktick(
        QStringLiteral(R"re(^\s{0,3}`{3,}\s*$)re"));
    static const QRegularExpression fenceCloseTilde(
        QStringLiteral(R"re(^\s{0,3}~{3,}\s*$)re"));

    if (previousBlockState() == StateMdFenceBacktick) {
        if (fenceCloseBacktick.match(text).hasMatch()) {
            applyFormat(0, text.size(), Role::CodeSpan);
            setCurrentBlockState(StateNone);
        } else {
            setCurrentBlockState(StateMdFenceBacktick);
        }
        return;
    }
    if (previousBlockState() == StateMdFenceTilde) {
        if (fenceCloseTilde.match(text).hasMatch()) {
            applyFormat(0, text.size(), Role::CodeSpan);
            setCurrentBlockState(StateNone);
        } else {
            setCurrentBlockState(StateMdFenceTilde);
        }
        return;
    }
    if (fenceOpenBacktick.match(text).hasMatch()) {
        applyFormat(0, text.size(), Role::CodeSpan);
        setCurrentBlockState(StateMdFenceBacktick);
        return;
    }
    if (fenceOpenTilde.match(text).hasMatch()) {
        applyFormat(0, text.size(), Role::CodeSpan);
        setCurrentBlockState(StateMdFenceTilde);
        return;
    }
    applyRules(text);
}

void CodeHighlighter::highlightBlock(const QString &text)
{
    // Guard against minified JSON/JS or huge single-line blobs, but preserve
    // any multi-line block state so a long line inside a comment does not
    // terminate the comment prematurely.
    if (text.size() > kMaxHighlightedLineLength) {
        setCurrentBlockState(previousBlockState() < 0 ? StateNone
                                                      : previousBlockState());
        return;
    }
    setCurrentBlockState(StateNone);
    if (!m_enabled || m_rules.isEmpty()) {
        return;
    }

    const QString id = m_language;
    if (id == u"cpp" || id == u"h" || id == u"cs" || id == u"rs"
        || id == u"go" || id == u"java") {
        applyRules(text);
        highlightCStyle(text, true, QStringLiteral("//"), true, false,
                        id == u"cpp" || id == u"h");
    } else if (id == u"js" || id == u"ts" || id == u"qml" || id == u"css") {
        applyRules(text);
        highlightCStyle(text, true, QStringLiteral("//"), true, id != u"css");
    } else if (id == u"sql") {
        applyRules(text);
        highlightCStyle(text, true, QStringLiteral("--"));
    } else if (id == u"pro") {
        applyRules(text);
        highlightCStyle(text, false, QStringLiteral("#"));
    } else if (id == u"cmake" || id == u"sh" || id == u"ps1") {
        applyRules(text);
        highlightHashComments(text);
    } else if (id == u"yaml") {
        applyRules(text);
        highlightHashComments(text);
    } else if (id == u"ini") {
        applyRules(text);
        highlightIniComments(text);
    } else if (id == u"py") {
        applyRules(text);
        highlightPythonLexer(text);
    } else if (id == u"xml" || id == u"html") {
        applyRules(text);
        highlightXmlLexer(text);
    } else if (id == u"md") {
        highlightMarkdown(text);
    } else {
        applyRules(text);
    }
}
