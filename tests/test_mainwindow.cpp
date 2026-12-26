#include "ui/mainwindow.h"
#include "ui/filelistpane.h"

#include <QObject>
#include <QTemporaryDir>
#include <QtTest>

class TestMainWindow : public QObject {
    Q_OBJECT

private slots:
    void navigateUpStaysWithinRoot()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("sub"))));

        MainWindow window;
        window.openRoot(dir.path());
        QCOMPARE(window.rootPath(), dir.path());
        QCOMPARE(window.m_currentFolder, dir.path());

        // At the root already: going up must be blocked.
        window.navigateUp();
        QCOMPARE(window.m_currentFolder, dir.path());

        // Descend into a subfolder, then go up: must return to the root.
        window.m_currentFolder = dir.filePath(QStringLiteral("sub"));
        window.m_listPane->setFolder(window.m_currentFolder);
        window.navigateUp();
        QCOMPARE(window.m_currentFolder, dir.path());

        // Going up from the root again must be blocked.
        window.navigateUp();
        QCOMPARE(window.m_currentFolder, dir.path());
    }
};

int runMainWindowTests(int argc, char *argv[])
{
    TestMainWindow test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_mainwindow.moc"
