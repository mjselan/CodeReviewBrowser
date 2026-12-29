#include "ui/texteditorpane.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QFile>
#include <QNativeGestureEvent>
#include <QPlainTextEdit>
#include <QPointingDevice>
#include <QSignalSpy>
#include <QTextDocument>
#include <QTemporaryDir>
#include <QWheelEvent>
#include <QtTest>

class TestMarkdownPreview : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
    }

    void cleanup()
    {
        m_editorPane.clear();
        m_dir.reset();
    }

    void markdownPreviewShowsRenderedContent()
    {
        const QString path = m_dir->filePath(QStringLiteral("readme.md"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write("# Heading\n\n**bold** and *italic*\n\n`inline code`\n") != -1);
        file.close();

        QVERIFY(m_editorPane.loadFile(path));
        QVERIFY(m_editorPane.isCurrentFileMarkdown());
        QVERIFY(m_editorPane.isShowingMarkdownPreview());
        QVERIFY(!m_editorPane.isDirty());

        const QString html =
            m_editorPane.m_markdownPreview->document()->toHtml();
        QVERIFY(html.contains(QStringLiteral("Heading")));
        QVERIFY(html.contains(QStringLiteral("bold")));
        QVERIFY(html.contains(QStringLiteral("inline code")));
    }

    void nonMarkdownStaysRaw()
    {
        const QString path = m_dir->filePath(QStringLiteral("sample.cpp"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write("int main() {}\n") != -1);
        file.close();

        QVERIFY(m_editorPane.loadFile(path));
        QVERIFY(!m_editorPane.isCurrentFileMarkdown());
        QVERIFY(!m_editorPane.isShowingMarkdownPreview());
        QVERIFY(m_editorPane.isMarkdownPreviewEnabled());
    }

    void previewRendersUnsavedEditAndKeepsDirty()
    {
        const QString path = m_dir->filePath(QStringLiteral("draft.md"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write("# original\n") != -1);
        file.close();

        QVERIFY(m_editorPane.loadFile(path));
        QVERIFY(m_editorPane.isShowingMarkdownPreview());
        QVERIFY(!m_editorPane.isDirty());

        // Switch to Raw, edit, mark dirty.
        m_editorPane.setMarkdownPreviewEnabled(false);
        QVERIFY(!m_editorPane.isShowingMarkdownPreview());
        m_editorPane.m_editor->setPlainText(QStringLiteral("# edited\n"));
        m_editorPane.m_editor->document()->setModified(true);
        QVERIFY(m_editorPane.isDirty());

        // Toggle back to Preview: renders unsaved edit, keeps dirty.
        m_editorPane.setMarkdownPreviewEnabled(true);
        QVERIFY(m_editorPane.isShowingMarkdownPreview());
        QVERIFY(m_editorPane.isDirty());
        const QString html =
            m_editorPane.m_markdownPreview->document()->toHtml();
        QVERIFY(html.contains(QStringLiteral("edited")));
        QVERIFY(!html.contains(QStringLiteral("original")));
    }

    void toggleAndThemePreserveDirtyAndSave()
    {
        const QString path = m_dir->filePath(QStringLiteral("notes.md"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write("line one\r\nline two\r\n") != -1);
        file.close();

        QVERIFY(m_editorPane.loadFile(path));
        QVERIFY(!m_editorPane.isDirty());

        m_editorPane.setMarkdownPreviewEnabled(false);
        m_editorPane.setMarkdownPreviewEnabled(true);
        m_editorPane.refreshTheme();
        QVERIFY(!m_editorPane.isDirty());

        QString error;
        QVERIFY(m_editorPane.save(&error));
        QVERIFY(error.isEmpty());

        QFile check(path);
        QVERIFY(check.open(QIODevice::ReadOnly));
        QCOMPARE(check.readAll(), QByteArray("line one\r\nline two\r\n"));
    }

    void setZoomPercentUpdatesPreviewFont()
    {
        const QString path = m_dir->filePath(QStringLiteral("zoom.md"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("# z\n"), 4);
        file.close();

        QVERIFY(m_editorPane.loadFile(path));
        m_editorPane.setZoomPercent(150);
        QCOMPARE(m_editorPane.zoomPercent(), 150);
        QCOMPARE(m_editorPane.m_markdownPreview->font().pointSizeF(), 16.5);
        QCOMPARE(m_editorPane.m_markdownPreview->document()->defaultFont().pointSizeF(), 16.5);
        QVERIFY(m_editorPane.m_markdownPreview->document()->toHtml().contains(
            QStringLiteral("16.5pt")));
    }

    void wheelAndPinchZoom()
    {
        const QString path = m_dir->filePath(QStringLiteral("zoom_input.md"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("# z\n"), 4);
        file.close();

        QVERIFY(m_editorPane.loadFile(path));
        QVERIFY(m_editorPane.isShowingMarkdownPreview());
        QSignalSpy spy(&m_editorPane, &TextEditorPane::zoomDeltaRequested);

        // Wheel/gesture events arrive on the scroll area's viewport in real use.
        const auto sendWheel = [](QAbstractScrollArea *area,
                                  Qt::KeyboardModifiers mods,
                                  QPoint angleDelta, QPoint pixelDelta = {}) {
            QWidget *target = area->viewport();
            QWheelEvent event(QPointF(5, 5), target->mapToGlobal(QPointF(5, 5)),
                              pixelDelta, angleDelta, Qt::NoButton, mods,
                              Qt::NoScrollPhase, false);
            QApplication::sendEvent(target, &event);
        };

        // Modifier+wheel zooms the rendered Markdown preview...
        sendWheel(m_editorPane.m_markdownPreview, Qt::ControlModifier, {0, 120});
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toInt(), 1);

        // ...including macOS's Control key (Qt::MetaModifier on Darwin)...
        sendWheel(m_editorPane.m_markdownPreview, Qt::MetaModifier, {0, -120});
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toInt(), -1);

        // ...and the raw editor (with pixelDelta fallback).
        m_editorPane.setMarkdownPreviewEnabled(false);
        sendWheel(m_editorPane.m_editor, Qt::ControlModifier, {});
        QCOMPARE(spy.count(), 0); // plain wheel scrolls instead
        sendWheel(m_editorPane.m_editor, Qt::ControlModifier, {}, {0, 40});
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toInt(), 1);

        // Trackpad pinch arrives as ZoomNativeGesture on macOS.
        m_editorPane.setMarkdownPreviewEnabled(true);
        QNativeGestureEvent begin(Qt::BeginNativeGesture,
                                  QPointingDevice::primaryPointingDevice(), 2,
                                  QPointF(5, 5), QPointF(5, 5), QPointF(5, 5),
                                  0.0, {}, 0);
        QWidget *previewViewport = m_editorPane.m_markdownPreview->viewport();
        QApplication::sendEvent(previewViewport, &begin);
        QNativeGestureEvent pinch(Qt::ZoomNativeGesture,
                                  QPointingDevice::primaryPointingDevice(), 2,
                                  QPointF(5, 5), QPointF(5, 5), QPointF(5, 5),
                                  0.08, {}, 0);
        QApplication::sendEvent(previewViewport, &pinch);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toInt(), 1);
    }

    void clearResetsMarkdownState()
    {
        const QString path = m_dir->filePath(QStringLiteral("temp.md"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("# t\n"), 4);
        file.close();

        QVERIFY(m_editorPane.loadFile(path));
        QVERIFY(m_editorPane.isCurrentFileMarkdown());
        QVERIFY(m_editorPane.isShowingMarkdownPreview());

        m_editorPane.clear();
        QVERIFY(!m_editorPane.isCurrentFileMarkdown());
        QVERIFY(!m_editorPane.isShowingMarkdownPreview());
        QVERIFY(m_editorPane.filePath().isEmpty());
    }

private:
    std::unique_ptr<QTemporaryDir> m_dir;
    TextEditorPane m_editorPane;
};

int runMarkdownPreviewTests(int argc, char *argv[])
{
    TestMarkdownPreview test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_markdownpreview.moc"
