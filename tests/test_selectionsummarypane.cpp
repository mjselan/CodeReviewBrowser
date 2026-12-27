#include "ui/selectionsummarypane.h"
#include "core/fileselectionmodel.h"

#include <QApplication>
#include <QLabel>
#include <QFile>
#include <QListWidget>
#include <QListWidgetItem>
#include <QObject>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QtTest>

class TestSelectionSummaryPane : public QObject {
    Q_OBJECT

private slots:
    void setStatsPreservesSelectionAndScrollWhenUnchanged()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        for (int i = 0; i < 40; ++i) {
            QFile file(dir.filePath(QStringLiteral("file%1.txt").arg(i)));
            QVERIFY(file.open(QIODevice::WriteOnly));
            QVERIFY(file.write("content\n") > 0);
        }

        SelectionSummaryPane pane;
        FileSelectionModel model;
        model.setAutoPersist(false);
        model.setRoot(dir.path());
        for (int i = 0; i < 40; ++i) {
            model.setFileChecked(QStringLiteral("file%1.txt").arg(i), true);
        }
        QCOMPARE(model.selectedFiles().size(), 40);

        pane.setSelectionModel(&model);
        pane.setStats(model.stats());

        // Lay out so the scrollbar gets a real range.
        pane.show();
        QApplication::processEvents();

        // Select the first item and scroll the list.
        QListWidgetItem *first = pane.m_list->item(0);
        first->setSelected(true);
        QScrollBar *scroll = pane.m_list->verticalScrollBar();
        QVERIFY(scroll->maximum() > 0);
        scroll->setValue(7);
        QCOMPARE(scroll->value(), 7);

        // Same selection again: the list must not be rebuilt, so scroll and
        // selection are preserved.
        pane.setStats(model.stats());
        QCOMPARE(scroll->value(), 7);
        QVERIFY(pane.m_list->item(0)->isSelected());
        QCOMPARE(pane.m_displayedFiles, model.selectedFiles());
    }

    void setStatsRestoresScrollAndReselectsWhenChanged()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        for (int i = 0; i < 40; ++i) {
            QFile file(dir.filePath(QStringLiteral("file%1.txt").arg(i)));
            QVERIFY(file.open(QIODevice::WriteOnly));
            QVERIFY(file.write("content\n") > 0);
        }

        SelectionSummaryPane pane;
        FileSelectionModel model;
        model.setAutoPersist(false);
        model.setRoot(dir.path());
        for (int i = 0; i < 40; ++i) {
            model.setFileChecked(QStringLiteral("file%1.txt").arg(i), true);
        }

        pane.setSelectionModel(&model);
        pane.setStats(model.stats());

        pane.show();
        QApplication::processEvents();

        pane.m_list->item(0)->setSelected(true);
        QScrollBar *scroll = pane.m_list->verticalScrollBar();
        QVERIFY(scroll->maximum() > 0);
        scroll->setValue(7);
        QCOMPARE(scroll->value(), 7);

        // Remove the first file: the list is rebuilt but scroll/selection of
        // remaining items must be preserved.
        model.setFileChecked(QStringLiteral("file0.txt"), false);
        pane.setStats(model.stats());

        QCOMPARE(scroll->value(), 7);
        QVERIFY(!pane.m_list->item(0)->isSelected());
        QCOMPARE(pane.m_displayedFiles, model.selectedFiles());
    }

    void setSelectionModelClearsStaleItems()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        {
            QFile file(dir.filePath(QStringLiteral("a.txt")));
            QVERIFY(file.open(QIODevice::WriteOnly));
            QVERIFY(file.write("x\n") > 0);
        }

        SelectionSummaryPane pane;
        FileSelectionModel model;
        model.setAutoPersist(false);
        model.setRoot(dir.path());
        model.setFileChecked(QStringLiteral("a.txt"), true);

        pane.setSelectionModel(&model);
        pane.show();
        QApplication::processEvents();
        pane.setStats(model.stats());
        QCOMPARE(pane.m_list->count(), 1);

        // Switching to a new empty model must clear stale rows: a later
        // setStats() must not early-return and leave them displayed.
        FileSelectionModel emptyModel;
        emptyModel.setAutoPersist(false);
        pane.setSelectionModel(&emptyModel);
        pane.setStats(FileSelectionModel::Stats{0, 0, 0});

        QCOMPARE(pane.m_list->count(), 0);
        QVERIFY(pane.m_displayedFiles.isEmpty());
    }

    void setStatsAlwaysUpdatesTotals()
    {
        SelectionSummaryPane pane;
        FileSelectionModel::Stats stats{7, 1234, 56};
        pane.setStats(stats);
        QVERIFY(pane.m_totals->text().contains(QStringLiteral("7 files")));
        QVERIFY(pane.m_totals->text().contains(QStringLiteral("1234 bytes")));
        QVERIFY(pane.m_totals->text().contains(QStringLiteral("56 lines")));
    }
};

int runSelectionSummaryPaneTests(int argc, char *argv[])
{
    TestSelectionSummaryPane test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_selectionsummarypane.moc"
