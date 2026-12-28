#include "ui/mainwindow.h"
#include "ui/filelistpane.h"

#include <QDir>
#include <QFileInfo>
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
        const QString root = QFileInfo(dir.path()).canonicalFilePath();
        QVERIFY(!root.isEmpty());

        MainWindow window;
        window.openRoot(root);
        QCOMPARE(window.rootPath(), root);
        QCOMPARE(window.m_currentFolder, root);

        // At the root already: going up must be blocked.
        window.navigateUp();
        QCOMPARE(window.m_currentFolder, root);

        // Descend into a subfolder, then go up: must return to the root.
        window.m_currentFolder = QDir(root).filePath(QStringLiteral("sub"));
        window.m_listPane->setFolder(window.m_currentFolder);
        window.navigateUp();
        QCOMPARE(window.m_currentFolder, root);

        // Going up from the root again must be blocked.
        window.navigateUp();
        QCOMPARE(window.m_currentFolder, root);
    }
};

int runMainWindowTests(int argc, char *argv[])
{
    TestMainWindow test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_mainwindow.moc"
