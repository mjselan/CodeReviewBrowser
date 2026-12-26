#include "texteditorpane.h"

#include "core/codetreeexporter.h"
#include "ui/codehighlighter.h"

#include <QDragEnterEvent>
#include <QEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFontDatabase>
#include <QLabel>
#include <QMimeData>
#include <QPaintEvent>
#include <QPainter>
#include <QPalette>
#include <QPlainTextEdit>
#include <QResizeEvent>
#include <QStackedWidget>
#include <QTextBlock>
#include <QTextDocument>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace {

class LineNumberArea : public QWidget {
public:
    explicit LineNumberArea(QPlainTextEdit *editor) : QWidget(editor), m_editor(editor) {}

    QSize sizeHint() const override
    {
        return QSize(width(), 0);
    }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QPlainTextEdit *m_editor;
};

class CodeEditor : public QPlainTextEdit {
    Q_OBJECT

public:
    void refreshGutter()
    {
        updateGutterWidth(0);
        m_gutter->update();
    }

signals:
    void zoomRequested(int steps);
    void darkModeChanged(bool dark);

protected:
    void changeEvent(QEvent *event) override
    {
        QPlainTextEdit::changeEvent(event);
        if (event->type() == QEvent::PaletteChange
            || event->type() == QEvent::ApplicationPaletteChange) {
            emit darkModeChanged(palette().color(QPalette::Base).lightnessF() < 0.5);
        }
    }

    bool canInsertFromMimeData(const QMimeData *mime) const override
    {
        return !mime->hasUrls() && QPlainTextEdit::canInsertFromMimeData(mime);
    }

    void insertFromMimeData(const QMimeData *mime) override
    {
        if (!mime->hasUrls()) {
            QPlainTextEdit::insertFromMimeData(mime);
        }
    }

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (event->mimeData()->hasUrls()) {
            event->ignore(); // let MainWindow handle file/folder drops
            return;
        }
        QPlainTextEdit::dragEnterEvent(event);
    }

    void dropEvent(QDropEvent *event) override
    {
        if (event->mimeData()->hasUrls()) {
            event->ignore();
            return;
        }
        QPlainTextEdit::dropEvent(event);
    }

    void wheelEvent(QWheelEvent *event) override
    {
        if (event->modifiers() & Qt::ControlModifier) {
            emit zoomRequested(event->angleDelta().y() > 0 ? 1 : -1);
            event->accept();
            return;
        }
        QPlainTextEdit::wheelEvent(event);
    }

public:
    explicit CodeEditor(QWidget *parent = nullptr) : QPlainTextEdit(parent)
    {
        m_gutter = new LineNumberArea(this);
        connect(this, &QPlainTextEdit::blockCountChanged,
                this, &CodeEditor::updateGutterWidth);
        connect(this, &QPlainTextEdit::updateRequest,
                this, &CodeEditor::updateGutter);
        updateGutterWidth(0);
    }

    void paintLineNumbers(QPaintEvent *event)
    {
        QPainter painter(m_gutter);
        painter.fillRect(event->rect(), palette().color(QPalette::AlternateBase));

        QTextBlock block = firstVisibleBlock();
        int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
        const int current = textCursor().blockNumber();
        while (block.isValid() && top <= event->rect().bottom()) {
            const int bottom = top + qRound(blockBoundingRect(block).height());
            if (block.isVisible() && bottom >= event->rect().top()) {
                painter.setPen(block.blockNumber() == current
                                   ? palette().color(QPalette::WindowText)
                                   : palette().color(QPalette::Disabled,
                                                     QPalette::WindowText));
                painter.drawText(0, top, m_gutter->width() - 8, fontMetrics().height(),
                                 Qt::AlignRight | Qt::AlignVCenter,
                                 QString::number(block.blockNumber() + 1));
            }
            block = block.next();
            top = bottom;
        }
    }

    int gutterWidth() const
    {
        const int digits = QString::number(qMax(1, blockCount())).size();
        return 12 + fontMetrics().horizontalAdvance(u'9') * digits;
    }

private:
    void updateGutterWidth(int)
    {
        setViewportMargins(gutterWidth(), 0, 0, 0);
    }

    void updateGutter(const QRect &rect, int dy)
    {
        if (dy != 0) {
            m_gutter->scroll(0, dy);
        } else {
            m_gutter->update(0, rect.y(), m_gutter->width(), rect.height());
        }
        if (rect.contains(viewport()->rect())) {
            updateGutterWidth(0);
        }
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QPlainTextEdit::resizeEvent(event);
        const QRect cr = contentsRect();
        m_gutter->setGeometry(QRect(cr.left(), cr.top(), gutterWidth(), cr.height()));
    }

    LineNumberArea *m_gutter = nullptr;
};

void LineNumberArea::paintEvent(QPaintEvent *event)
{
    static_cast<CodeEditor *>(m_editor)->paintLineNumbers(event);
}

} // namespace

TextEditorPane::TextEditorPane(QWidget *parent)
    : QWidget(parent),
      m_stack(new QStackedWidget(this)),
      m_editor(new CodeEditor(this)),
      m_placeholder(new QLabel(this))
{
    QFont font(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    font.setPointSize(11);
    m_editor->setFont(font);
    m_editor->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_editor->setTabStopDistance(4 * m_editor->fontMetrics().horizontalAdvance(u' '));
    m_editor->setDocumentTitle(QString());

    m_placeholder->setAlignment(Qt::AlignCenter);
    m_placeholder->setWordWrap(true);
    m_placeholder->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_stack->addWidget(m_editor);
    m_stack->addWidget(m_placeholder);
    m_stack->setCurrentWidget(m_placeholder);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_stack);

    m_highlighter = new CodeHighlighter(m_editor->document());
    m_highlighter->setDarkMode(
        m_editor->palette().color(QPalette::Base).lightnessF() < 0.5);

    connect(static_cast<CodeEditor *>(m_editor), &CodeEditor::zoomRequested,
            this, &TextEditorPane::zoomDeltaRequested);
    connect(static_cast<CodeEditor *>(m_editor), &CodeEditor::darkModeChanged,
            m_highlighter, &CodeHighlighter::setDarkMode);
    connect(m_editor, &QPlainTextEdit::modificationChanged, this, [this](bool dirty) {
        emit dirtyChanged(dirty);
        emit statusChanged();
    });
    connect(m_editor, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
        emit cursorPositionChanged(cursorLine(), cursorColumn());
        emit statusChanged();
    });
}

bool TextEditorPane::loadFile(const QString &filePath, QString *error)
{
    const TextFileIO::Document doc = TextFileIO::load(filePath);
    m_document = doc;
    m_filePath = filePath;
    m_byteSize = doc.byteSize;
    m_encoding = doc.encoding;
    m_lineEnding = doc.lineEnding;
    m_previewAvailable = false;

    if (doc.error.isEmpty() && !doc.binary && !doc.tooLarge) {
        // Configure the highlighter before feeding the document so the text is
        // highlighted exactly once; skip very large files to keep preview fast.
        m_highlighter->setEnabled(doc.byteSize <= 4 * 1024 * 1024);
        m_highlighter->setLanguage(CodeTreeExporter::fenceLanguage(filePath));
        m_editor->setPlainText(doc.text);
        m_editor->setDocumentTitle(filePath);
        m_editor->document()->setModified(false);
        m_stack->setCurrentWidget(m_editor);
        m_previewAvailable = true;
    } else {
        const QFileInfo info(filePath);
        QString reason;
        if (doc.binary) {
            reason = QStringLiteral("Binary file — preview/editing disabled");
        } else if (doc.tooLarge) {
            reason = doc.error;
        } else {
            reason = QStringLiteral("Unreadable file: %1").arg(doc.error);
        }
        m_placeholder->setText(
            QStringLiteral("%1\n\nType: %2\nSize: %3 bytes\n\n%4")
                .arg(info.fileName(),
                     info.suffix().isEmpty() ? QStringLiteral("Unknown")
                                             : info.suffix().toUpper(),
                     QString::number(info.size()),
                     reason));
        m_editor->clear();
        m_editor->document()->setModified(false);
        m_stack->setCurrentWidget(m_placeholder);
    }
    if (error) {
        *error = doc.error;
    }
    emit statusChanged();
    return m_previewAvailable;
}

bool TextEditorPane::save(QString *error)
{
    if (error) {
        error->clear();
    }
    if (m_editor->isReadOnly()) {
        if (error) {
            *error = QStringLiteral("Read-only mode — unlock editing before saving");
        }
        return false;
    }
    if (!m_previewAvailable || m_filePath.isEmpty()) {
        if (error) {
            *error = QStringLiteral("No editable document loaded");
        }
        return false;
    }
    // toPlainText() turns non-breaking spaces into ordinary spaces, which
    // would silently rewrite the file. toRawText() keeps them.
    QString text = m_editor->document()->toRawText();
    text.replace(QChar::ParagraphSeparator, u'\n');
    if (!TextFileIO::save(m_document, text, error)) {
        return false;
    }
    m_editor->document()->setModified(false);
    m_document.byteSize = QFileInfo(m_filePath).size();
    m_byteSize = m_document.byteSize;
    emit statusChanged();
    return true;
}

bool TextEditorPane::isDirty() const
{
    return m_previewAvailable && m_editor->document()->isModified();
}

QString TextEditorPane::filePath() const { return m_filePath; }

void TextEditorPane::clear()
{
    m_highlighter->setLanguage(QString());
    m_filePath.clear();
    m_byteSize = 0;
    m_previewAvailable = false;
    m_editor->clear();
    m_editor->setDocumentTitle(QString());
    m_editor->document()->setModified(false);
    m_placeholder->clear();
    m_stack->setCurrentWidget(m_placeholder);
    emit statusChanged();
}

void TextEditorPane::setZoomPercent(int percent)
{
    m_zoomPercent = qBound(50, percent, 300);
    QFont font = m_editor->font();
    font.setPointSizeF(11.0 * m_zoomPercent / 100.0);
    m_editor->setFont(font);
    m_editor->setTabStopDistance(4 * m_editor->fontMetrics().horizontalAdvance(u' '));
    static_cast<CodeEditor *>(m_editor)->refreshGutter();
    emit statusChanged();
}

int TextEditorPane::zoomPercent() const { return m_zoomPercent; }

void TextEditorPane::setReadOnly(bool readOnly)
{
    m_editor->setReadOnly(readOnly);
}

bool TextEditorPane::isReadOnly() const
{
    return m_editor->isReadOnly();
}

void TextEditorPane::refreshTheme()
{
    m_highlighter->setDarkMode(
        m_editor->palette().color(QPalette::Base).lightnessF() < 0.5);
}

QString TextEditorPane::encodingLabel() const
{
    return m_previewAvailable ? TextFileIO::encodingLabel(m_encoding) : QString();
}
QString TextEditorPane::lineEndingLabel() const
{
    return m_previewAvailable ? TextFileIO::lineEndingLabel(m_lineEnding) : QString();
}
int TextEditorPane::lineCount() const { return m_editor->document()->blockCount(); }
int TextEditorPane::cursorLine() const { return m_editor->textCursor().blockNumber() + 1; }
int TextEditorPane::cursorColumn() const
{
    return m_editor->textCursor().columnNumber() + 1;
}

#include "texteditorpane.moc"
