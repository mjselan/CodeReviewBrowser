#pragma once

#include "core/textfileio.h"

#include <QTextBrowser>
#include <QWidget>

class CodeHighlighter;
class QLabel;
class QPlainTextEdit;
class QStackedWidget;
class QUrl;
class QWheelEvent;

class TestMarkdownPreview;

class MarkdownPreviewBrowser : public QTextBrowser {
    Q_OBJECT

public:
    explicit MarkdownPreviewBrowser(QWidget *parent = nullptr);

signals:
    void zoomDeltaRequested(int steps);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    bool event(QEvent *event) override;

private:
    double m_zoomGestureAccum = 0.0;
};

class TextEditorPane : public QWidget {
    Q_OBJECT

    friend class TestMarkdownPreview;

public:
    explicit TextEditorPane(QWidget *parent = nullptr);

    bool loadFile(const QString &filePath, QString *error = nullptr);
    bool save(QString *error = nullptr);
    bool isDirty() const;
    QString filePath() const;
    void clear();
    void setZoomPercent(int percent);
    int zoomPercent() const;
    void setReadOnly(bool readOnly);
    bool isReadOnly() const;
    void refreshTheme();
    bool isPreviewAvailable() const { return m_previewAvailable; }

    // Markdown preview
    void setMarkdownPreviewEnabled(bool enabled);
    bool isMarkdownPreviewEnabled() const { return m_markdownPreviewEnabled; }
    bool isCurrentFileMarkdown() const;
    bool isShowingMarkdownPreview() const;

    QString encodingLabel() const;
    QString lineEndingLabel() const;
    qint64 byteSize() const { return m_byteSize; }
    int lineCount() const;
    int cursorLine() const;
    int cursorColumn() const;

signals:
    void dirtyChanged(bool dirty);
    void cursorPositionChanged(int line, int column);
    void statusChanged();
    void zoomDeltaRequested(int steps);
    void localLinkRequested(const QString &absolutePath);
    void markdownStateChanged();

private:
    QStackedWidget *m_stack = nullptr;
    QPlainTextEdit *m_editor = nullptr;
    MarkdownPreviewBrowser *m_markdownPreview = nullptr;
    CodeHighlighter *m_highlighter = nullptr;
    QLabel *m_placeholder = nullptr;
    QString m_filePath;
    TextFileIO::Document m_document;
    TextFileIO::Encoding m_encoding = TextFileIO::Encoding::Utf8;
    TextFileIO::LineEnding m_lineEnding = TextFileIO::LineEnding::Lf;
    qint64 m_byteSize = 0;
    int m_zoomPercent = 100;
    bool m_previewAvailable = false;
    bool m_markdownPreviewEnabled = true;
    bool m_markdownFile = false;

    void renderMarkdownPreview();
    void onMarkdownAnchorClicked(const QUrl &url);
};
