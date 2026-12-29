#include "texteditorpane.h"

#include "core/codetreeexporter.h"
#include "ui/codehighlighter.h"

#include <QDragEnterEvent>
#include <QDesktopServices>
#include <QDropEvent>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFontDatabase>
#include <QLabel>
#include <QMimeData>
#include <QNativeGestureEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPalette>
#include <QPlainTextEdit>
#include <QResizeEvent>
#include <QStackedWidget>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextDocument>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace {

bool isZoomWheel(const QWheelEvent *event)
{
#ifdef Q_OS_DARWIN
    // On macOS Qt maps the Command key to ControlModifier and the physical
    // Control key to MetaModifier. Accept either so both ⌘+scroll and
    // Ctrl+scroll zoom the document.
    return (event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier)) != 0;
#else
    return (event->modifiers() & Qt::ControlModifier) != 0;
#endif
}

// QNativeGestureEvent::value() for ZoomNativeGesture is a small incremental
// scaling factor (usually 0.01–0.1). Accumulate it so trackpad pinches
// produce stable 10% zoom steps instead of one step per gesture event.
int zoomStepsFromPinch(double value, double *accumulator)
{
    *accumulator += value;
    constexpr double kStep = 0.05;
    int steps = 0;
    while (qAbs(*accumulator) >= kStep) {
        const int step = *accumulator > 0 ? 1 : -1;
        steps += step;
        *accumulator -= step * kStep;
    }
    return steps;
}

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
        if (isZoomWheel(event)) {
            int dy = event->angleDelta().y();
            if (dy == 0) {
                dy = event->pixelDelta().y();
            }
            if (dy != 0) {
                emit zoomRequested(dy > 0 ? 1 : -1);
                event->accept();
                return;
            }
        }
        QPlainTextEdit::wheelEvent(event);
    }

    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::NativeGesture) {
            auto *gesture = static_cast<QNativeGestureEvent *>(event);
            switch (gesture->gestureType()) {
            case Qt::BeginNativeGesture:
                m_zoomGestureAccum = 0.0;
                break;
            case Qt::ZoomNativeGesture: {
                const int steps = zoomStepsFromPinch(gesture->value(),
                                                     &m_zoomGestureAccum);
                if (steps != 0) {
                    emit zoomRequested(steps);
                }
                event->accept();
                return true;
            }
            default:
                break;
            }
        }
        return QPlainTextEdit::event(event);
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
    double m_zoomGestureAccum = 0.0;
};

void LineNumberArea::paintEvent(QPaintEvent *event)
{
    static_cast<CodeEditor *>(m_editor)->paintLineNumbers(event);
}

} // namespace

MarkdownPreviewBrowser::MarkdownPreviewBrowser(QWidget *parent)
    : QTextBrowser(parent)
{
    setOpenLinks(false);
    setOpenExternalLinks(false);
}

void MarkdownPreviewBrowser::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        event->ignore(); // let MainWindow handle file/folder drops
        return;
    }
    QTextBrowser::dragEnterEvent(event);
}

void MarkdownPreviewBrowser::dropEvent(QDropEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        event->ignore();
        return;
    }
    QTextBrowser::dropEvent(event);
}

void MarkdownPreviewBrowser::wheelEvent(QWheelEvent *event)
{
    if (isZoomWheel(event)) {
        int dy = event->angleDelta().y();
        if (dy == 0) {
            dy = event->pixelDelta().y();
        }
        if (dy != 0) {
            emit zoomDeltaRequested(dy > 0 ? 1 : -1);
            event->accept();
            return;
        }
    }
    QTextBrowser::wheelEvent(event);
}

bool MarkdownPreviewBrowser::event(QEvent *event)
{
    if (event->type() == QEvent::NativeGesture) {
        auto *gesture = static_cast<QNativeGestureEvent *>(event);
        switch (gesture->gestureType()) {
        case Qt::BeginNativeGesture:
            m_zoomGestureAccum = 0.0;
            break;
        case Qt::ZoomNativeGesture: {
            const int steps = zoomStepsFromPinch(gesture->value(),
                                                 &m_zoomGestureAccum);
            if (steps != 0) {
                emit zoomDeltaRequested(steps);
            }
            event->accept();
            return true;
        }
        default:
            break;
        }
    }
    return QTextBrowser::event(event);
}

TextEditorPane::TextEditorPane(QWidget *parent)
    : QWidget(parent),
      m_stack(new QStackedWidget(this)),
      m_editor(new CodeEditor(this)),
      m_markdownPreview(new MarkdownPreviewBrowser(this)),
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
    m_stack->addWidget(m_markdownPreview);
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
    connect(m_markdownPreview, &MarkdownPreviewBrowser::zoomDeltaRequested,
            this, &TextEditorPane::zoomDeltaRequested);
    connect(m_markdownPreview, &QTextBrowser::anchorClicked, this,
            &TextEditorPane::onMarkdownAnchorClicked);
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
    m_markdownFile = false;

    if (doc.error.isEmpty() && !doc.binary && !doc.tooLarge) {
        // Configure the highlighter before feeding the document so the text is
        // highlighted exactly once; skip very large files to keep preview fast.
        m_highlighter->setEnabled(doc.byteSize <= 4 * 1024 * 1024);
        m_highlighter->setLanguage(CodeTreeExporter::fenceLanguage(filePath));
        m_editor->setPlainText(doc.text);
        m_editor->setDocumentTitle(filePath);
        m_editor->document()->setModified(false);
        m_previewAvailable = true;
        m_markdownFile = CodeTreeExporter::fenceLanguage(filePath) == QStringLiteral("md");
        if (m_markdownPreviewEnabled && m_markdownFile
            && m_byteSize <= 4 * 1024 * 1024) {
            renderMarkdownPreview();
            m_stack->setCurrentWidget(m_markdownPreview);
        } else {
            m_stack->setCurrentWidget(m_editor);
        }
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
    emit markdownStateChanged();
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
    m_markdownFile = false;
    m_markdownPreview->clear();
    m_editor->clear();
    m_editor->setDocumentTitle(QString());
    m_editor->document()->setModified(false);
    m_placeholder->clear();
    m_stack->setCurrentWidget(m_placeholder);
    emit statusChanged();
    emit markdownStateChanged();
}

void TextEditorPane::setZoomPercent(int percent)
{
    m_zoomPercent = qBound(50, percent, 300);
    QFont font = m_editor->font();
    font.setPointSizeF(11.0 * m_zoomPercent / 100.0);
    m_editor->setFont(font);
    m_editor->setTabStopDistance(4 * m_editor->fontMetrics().horizontalAdvance(u' '));
    static_cast<CodeEditor *>(m_editor)->refreshGutter();

    QFont previewFont = m_markdownPreview->font();
    previewFont.setPointSizeF(11.0 * m_zoomPercent / 100.0);
    m_markdownPreview->setFont(previewFont);
    m_markdownPreview->document()->setDefaultFont(previewFont);
    if (isShowingMarkdownPreview()) {
        renderMarkdownPreview();
    }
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

void TextEditorPane::setMarkdownPreviewEnabled(bool enabled)
{
    if (m_markdownPreviewEnabled == enabled) {
        return;
    }
    m_markdownPreviewEnabled = enabled;
    if (m_markdownFile && m_previewAvailable && m_byteSize <= 4 * 1024 * 1024) {
        if (enabled) {
            renderMarkdownPreview();
            m_stack->setCurrentWidget(m_markdownPreview);
        } else {
            m_stack->setCurrentWidget(m_editor);
        }
    }
    emit markdownStateChanged();
}

bool TextEditorPane::isCurrentFileMarkdown() const
{
    return m_previewAvailable && !m_filePath.isEmpty()
        && CodeTreeExporter::fenceLanguage(m_filePath) == QStringLiteral("md");
}

bool TextEditorPane::isShowingMarkdownPreview() const
{
    return m_stack->currentWidget() == m_markdownPreview;
}

void TextEditorPane::renderMarkdownPreview()
{
    if (!m_markdownFile || m_filePath.isEmpty() || m_byteSize > 4 * 1024 * 1024) {
        return;
    }
    // Read from the editor buffer so unsaved Raw edits render immediately
    // without losing dirty state.
    QString markdownText = m_editor->document()->toRawText();
    markdownText.replace(QChar::ParagraphSeparator, u'\n');

    QTextDocument *doc = m_markdownPreview->document();
    const QFileInfo info(m_filePath);
    doc->setBaseUrl(QUrl::fromLocalFile(info.absolutePath() + u'/'));
    doc->setDefaultFont(m_markdownPreview->font());

    // Palette-derived styling so the preview is theme-aware (light and dark).
    const QPalette pal = palette();
    const QColor base = pal.color(QPalette::Base);
    const QColor windowText = pal.color(QPalette::WindowText);
    const QColor alternate = pal.color(QPalette::AlternateBase);
    const QColor mid = pal.color(QPalette::Mid);
    const QColor link = pal.color(QPalette::Link);
    doc->setDefaultStyleSheet(QStringLiteral(
        "body { color: %1; background-color: %2; font-family: sans-serif; }"
        "pre, code { background-color: %3; color: %4; }"
        "blockquote { border-left: 3px solid %5; margin: 0; padding-left: 1em; }"
        "table, th, td { border: 1px solid %6; border-collapse: collapse; }"
        "hr { border: none; border-top: 1px solid %7; }"
        "a { color: %8; }")
        .arg(windowText.name(), base.name(), alternate.name(), windowText.name(),
             mid.name(), mid.name(), mid.name(), link.name()));
    // setDefaultStyleSheet() only affects content parsed afterward, so it is
    // set before setMarkdown().
    doc->setMarkdown(markdownText);
}

void TextEditorPane::onMarkdownAnchorClicked(const QUrl &url)
{
    if (url.scheme() == u"http" || url.scheme() == u"https") {
        QDesktopServices::openUrl(url);
        return;
    }
    const QString fragment = url.fragment();
    if (!fragment.isEmpty() && url.path().isEmpty()) {
        m_markdownPreview->scrollToAnchor(fragment);
        return;
    }
    const QString linkPath = url.toLocalFile();
    if (linkPath.isEmpty()) {
        return;
    }
    QFileInfo info(linkPath);
    if (!info.isAbsolute()) {
        info = QFileInfo(QFileInfo(m_filePath).absoluteDir(), linkPath);
    }
    const QString canonical = info.canonicalFilePath();
    if (QFileInfo(canonical).isFile()) {
        emit localLinkRequested(canonical);
    }
}

void TextEditorPane::refreshTheme()
{
    m_highlighter->setDarkMode(
        m_editor->palette().color(QPalette::Base).lightnessF() < 0.5);
    if (isShowingMarkdownPreview()) {
        renderMarkdownPreview();
    }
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
