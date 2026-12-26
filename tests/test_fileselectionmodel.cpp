#include "core/fileselectionmodel.h"

#include <QDir>
#include <QFile>
#include <QObject>
#include <QTemporaryDir>
#include <QtTest>

class TestFileSelectionModel : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        QVERIFY(m_dir.isValid());
        QVERIFY(QDir().mkpath(m_dir.filePath(QStringLiteral("src/api"))));
        write(QStringLiteral("a.txt"), "hello\nworld\n");
        write(QStringLiteral("src/b.cpp"), "int main() {}\n");
        write(QStringLiteral("src/c.h"), "#pragma once\n");
        write(QStringLiteral("src/image.bin"), QByteArray("\0\0\1\2", 4));
        m_model.setAutoPersist(false);
        m_model.setRoot(m_dir.path());
    }

    void cleanup() { m_model.clear(); }

    void pathNormalizationAndBinarySkip()
    {
        m_model.setFileChecked(QStringLiteral(".\\a.txt"), true);
        QVERIFY(m_model.isFileChecked(QStringLiteral("a.txt")));
        QVERIFY(m_model.isFileChecked(m_dir.filePath(QStringLiteral("a.txt"))));
        QVERIFY(!m_model.isFileChecked(QStringLiteral("src/b.cpp")));

        m_model.setFileChecked(QStringLiteral("src\\image.bin"), true);
        QVERIFY(!m_model.isFileChecked(QStringLiteral("src/image.bin")));
        m_model.setFileChecked(QStringLiteral("../outside.txt"), true);
        QCOMPARE(m_model.selectedFiles().size(), 1);
    }

    void recursiveFolderAndTriState()
    {
        m_model.setFolderChecked(QStringLiteral("src"), true);
        QTRY_COMPARE(m_model.selectedFiles(),
                     (QStringList{QStringLiteral("src/b.cpp"), QStringLiteral("src/c.h")}));
        QCOMPARE(m_model.folderCheckState(QStringLiteral("src")), Qt::Checked);
        QTRY_COMPARE(m_model.folderCheckState(QString()), Qt::PartiallyChecked);

        m_model.setFileChecked(QStringLiteral("a.txt"), true);
        QCOMPARE(m_model.folderCheckState(QString()), Qt::Checked);

        m_model.setFolderChecked(QStringLiteral("src"), false);
        QCOMPARE(m_model.selectedFiles(), QStringList{QStringLiteral("a.txt")});
        QCOMPARE(m_model.folderCheckState(QStringLiteral("src")), Qt::Unchecked);
    }

    void stats()
    {
        m_model.setFolderChecked(QString(), true);
        QTRY_COMPARE(m_model.selectedFiles().size(), 3);
        const auto totals = m_model.stats();
        QCOMPARE(totals.fileCount, 3);
        QCOMPARE(totals.totalBytes, qint64(12 + 14 + 13));
        QCOMPARE(totals.totalLines, 4);
    }

    void multiFolderQueueAndInteractivePriority()
    {
        // Several uncached folders with enough files to keep the worker busy.
        int expectedSelected = 0;
        for (int d = 0; d < 5; ++d) {
            const QString dir = QStringLiteral("batch%1").arg(d);
            QVERIFY(QDir().mkpath(m_dir.filePath(dir)));
            for (int f = 0; f < 120; ++f) {
                write(QStringLiteral("%1/file%2.txt").arg(dir).arg(f),
                      "line\n");
            }
        }
        expectedSelected = 120; // batch2 only

        // Passive paint-style state requests for five folders.
        for (int d = 0; d < 5; ++d) {
            QCOMPARE(m_model.folderCheckState(QStringLiteral("batch%1").arg(d)),
                     Qt::Unchecked);
        }
        // Interactive folder check during active background scans must win.
        m_model.setFolderChecked(QStringLiteral("batch2"), true);

        QTRY_COMPARE(m_model.selectedFiles().size(), expectedSelected);
        QCOMPARE(m_model.folderCheckState(QStringLiteral("batch2")), Qt::Checked);
        QCOMPARE(m_model.folderCheckState(QStringLiteral("batch1")), Qt::Unchecked);
        QVERIFY(m_model.isFileChecked(QStringLiteral("batch2/file0.txt")));
        QVERIFY(!m_model.isFileChecked(QStringLiteral("batch1/file0.txt")));
    }

    void invalidateCacheKeepsInteractiveCheck()
    {
        QVERIFY(QDir().mkpath(m_dir.filePath(QStringLiteral("cachejob"))));
        for (int f = 0; f < 200; ++f) {
            write(QStringLiteral("cachejob/file%1.txt").arg(f), "text\n");
        }
        m_model.setFolderChecked(QStringLiteral("cachejob"), true);
        m_model.invalidateCache();
        QTRY_COMPARE(m_model.selectedFiles().size(), 200);
        QCOMPARE(m_model.folderCheckState(QStringLiteral("cachejob")), Qt::Checked);
    }

    void manifestRoundTrip()
    {
        m_model.setFolderChecked(QStringLiteral("src"), true);
        QTRY_COMPARE(m_model.selectedFiles().size(), 2);
        const QString manifest = m_dir.filePath(QStringLiteral("selection.json"));
        QString error;
        QVERIFY(m_model.saveManifest(manifest, &error));
        QVERIFY(error.isEmpty());

        m_model.clear();
        QVERIFY(m_model.loadManifest(manifest, &error));
        QCOMPARE(m_model.selectedFiles(),
                 (QStringList{QStringLiteral("src/b.cpp"), QStringLiteral("src/c.h")}));
    }

private:
    void write(const QString &relativePath, const QByteArray &content)
    {
        QFile file(m_dir.filePath(relativePath));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }

    QTemporaryDir m_dir;
    FileSelectionModel m_model;
};

int runFileSelectionModelTests(int argc, char *argv[])
{
    TestFileSelectionModel test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_fileselectionmodel.moc"
