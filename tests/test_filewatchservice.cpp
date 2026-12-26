#include "core/filewatchservice.h"

#include <QFile>
#include <QObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TestFileWatchService : public QObject {
    Q_OBJECT

private slots:
    void setRootClearsPendingDebouncedNotifications()
    {
        QTemporaryDir rootA;
        QVERIFY(rootA.isValid());
        QTemporaryDir rootB;
        QVERIFY(rootB.isValid());

        const QString fileA = rootA.filePath(QStringLiteral("a.txt"));
        {
            QFile file(fileA);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QVERIFY(file.write("a\n") > 0);
        }

        FileWatchService service;
        service.setRoot(rootA.path());
        service.watchFile(fileA);

        // Simulate a pending external change for the old root and an armed
        // debounce timer.
        service.m_pendingFiles.insert(fileA);
        service.m_fileDebounce->start();

        QSignalSpy spy(&service, &FileWatchService::fileChangedExternally);

        // Switching roots must clear the pending debounced notification.
        service.setRoot(rootB.path());

        QVERIFY(service.m_pendingFiles.isEmpty());
        QVERIFY(service.m_suppressed.isEmpty());
        QVERIFY(!service.m_fileDebounce->isActive());
        QVERIFY(!service.m_dirDebounce->isActive());

        // Wait past the old debounce interval: no stale signal for root A.
        QTest::qWait(300);
        QVERIFY(spy.isEmpty());
    }
};

int runFileWatchServiceTests(int argc, char *argv[])
{
    TestFileWatchService test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_filewatchservice.moc"
