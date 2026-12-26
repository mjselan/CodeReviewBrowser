#pragma once

#include "core/textfileio.h"

#include <QWidget>

class CodeHighlighter;
class QLabel;
class QPlainTextEdit;
class QStackedWidget;

class TextEditorPane : public QWidget {
    Q_OBJECT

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

private:
    QStackedWidget *m_stack = nullptr;
    QPlainTextEdit *m_editor = nullptr;
    CodeHighlighter *m_highlighter = nullptr;
    QLabel *m_placeholder = nullptr;
    QString m_filePath;
    TextFileIO::Document m_document;
    TextFileIO::Encoding m_encoding = TextFileIO::Encoding::Utf8;
    TextFileIO::LineEnding m_lineEnding = TextFileIO::LineEnding::Lf;
    qint64 m_byteSize = 0;
    int m_zoomPercent = 100;
    bool m_previewAvailable = false;
};
