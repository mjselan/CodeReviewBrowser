#include "core/fileselectionmodel.h"
#include "core/codetreeexporter.h"
#include "core/fileopsworker.h"
#include "core/folderscanworker.h"
#include "core/pathutil.h"

#include <QDir>
#include <QFile>
#include <QMetaObject>
#include <QObject>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <memory>

class TestFileSelectionModel : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
        QVERIFY(QDir().mkpath(m_dir->filePath(QStringLiteral("src/api"))));
        write(QStringLiteral("a.txt"), "hello\nworld\n");
        write(QStringLiteral("src/b.cpp"), "int main() {}\n");
        write(QStringLiteral("src/c.h"), "#pragma once\n");
        write(QStringLiteral("src/image.bin"), QByteArray("\0\0\1\2", 4));
        m_model.setAutoPersist(false);
        m_model.setRoot(m_dir->path());
    }

    void cleanup() { m_model.clear(); }

    void pathNormalizationAndBinarySkip()
    {
        m_model.setFileChecked(
            QDir::toNativeSeparators(QStringLiteral("./a.txt")), true);
        QVERIFY(m_model.isFileChecked(QStringLiteral("a.txt")));
        QVERIFY(m_model.isFileChecked(m_dir->filePath(QStringLiteral("a.txt"))));
        QVERIFY(!m_model.isFileChecked(QStringLiteral("src/b.cpp")));

        m_model.setFileChecked(
            QDir::toNativeSeparators(QStringLiteral("src/image.bin")), true);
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
        QTRY_COMPARE(m_model.stats().totalBytes, qint64(12 + 14 + 13));
        QCOMPARE(m_model.stats().fileCount, 3);
        QCOMPARE(m_model.stats().totalLines, 4);
    }

    void multiFolderQueueAndInteractivePriority()
    {
        // Several uncached folders with enough files to keep the worker busy.
        int expectedSelected = 0;
        for (int d = 0; d < 5; ++d) {
            const QString dir = QStringLiteral("batch%1").arg(d);
            QVERIFY(QDir().mkpath(m_dir->filePath(dir)));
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
        QVERIFY(QDir().mkpath(m_dir->filePath(QStringLiteral("cachejob"))));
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
        const QString manifest = m_dir->filePath(QStringLiteral("selection.json"));
        QString error;
        QVERIFY(m_model.saveManifest(manifest, &error));
        QVERIFY(error.isEmpty());

        m_model.clear();
        QVERIFY(error.isEmpty());
        m_model.requestLoadManifest(manifest);
        QTRY_COMPARE(m_model.selectedFiles(),
                     (QStringList{QStringLiteral("src/b.cpp"),
                                  QStringLiteral("src/c.h")}));
    }

    void persistedSelectionRestoresWithStats()
    {
        m_model.setAutoPersist(true);
        m_model.setFileChecked(QStringLiteral("a.txt"), true);
        m_model.setFileChecked(QStringLiteral("src/b.cpp"), true);
        QTRY_COMPARE(m_model.selectedFiles().size(), 2);
        QSettings().sync();

        // A fresh model at the same root must restore the persisted selection
        // and compute non-zero stats (m_restoring must not stay stuck true).
        FileSelectionModel restored;
        restored.setAutoPersist(true);
        FileSelectionModel::Stats capturedStats;
        bool statsReady = false;
        QObject::connect(&restored, &FileSelectionModel::statsReady,
                         [&](const FileSelectionModel::Stats &s) {
                             capturedStats = s;
                             statsReady = true;
                         });
        restored.setRoot(m_dir->path());

        QTRY_COMPARE(restored.selectedFiles(),
                     (QStringList{QStringLiteral("a.txt"),
                                  QStringLiteral("src/b.cpp")}));
        QTRY_VERIFY(statsReady);
        QVERIFY(capturedStats.totalBytes != 0);
        QVERIFY(capturedStats.totalLines != 0);
        QCOMPARE(restored.stats().totalBytes, capturedStats.totalBytes);
        QCOMPARE(restored.stats().totalLines, capturedStats.totalLines);
    }

    void allowsDotDotPrefixedNames()
    {
        write(QStringLiteral("..notes"), "draft\n");
        m_model.setFileChecked(QStringLiteral("..notes"), true);
        QVERIFY(m_model.isFileChecked(QStringLiteral("..notes")));
        QVERIFY(m_model.selectedFiles().contains(QStringLiteral("..notes")));
    }

    void respectsSharedExclusionsAndGitignore()
    {
        write(QStringLiteral(".gitignore"), "*.log\n");
        write(QStringLiteral("keep.txt"), "ok\n");
        write(QStringLiteral("ignored.log"), "skip\n");
        QVERIFY(QDir().mkpath(m_dir->filePath(QStringLiteral("build"))));
        QVERIFY(QDir().mkpath(m_dir->filePath(QStringLiteral("node_modules"))));
        write(QStringLiteral("build/generated.txt"), "skip\n");
        write(QStringLiteral("node_modules/pkg.txt"), "skip\n");

        m_model.setFolderChecked(QString(), true);
        QTRY_COMPARE(m_model.selectedFiles(),
                     (QStringList{QStringLiteral(".gitignore"),
                                  QStringLiteral("a.txt"),
                                  QStringLiteral("keep.txt"),
                                  QStringLiteral("src/b.cpp"),
                                  QStringLiteral("src/c.h")}));
    }

    void rejectsSymlinkEscapingRoot()
    {
        QTemporaryDir outside;
        QVERIFY(outside.isValid());
        const QString external = outside.filePath(QStringLiteral("secret.txt"));
        QFile target(external);
        QVERIFY(target.open(QIODevice::WriteOnly));
        target.write("secret\n");
        target.close();

        const QString link = m_dir->filePath(QStringLiteral("escape.txt"));
        if (!QFile::link(external, link)) {
            QSKIP("Symlink creation is not permitted on this filesystem");
        }
        m_model.setFileChecked(QStringLiteral("escape.txt"), true);
        QVERIFY(!m_model.isFileChecked(QStringLiteral("escape.txt")));
    }

    void requestStatsDoesNotCancelExport()
    {
        m_model.setFolderChecked(QStringLiteral("src"), true);
        QTRY_COMPARE(m_model.selectedFiles().size(), 2);

        const QString exportPath = m_dir->filePath(QStringLiteral("codetree.txt"));
        bool exportReady = false;
        QString exportError;
        QObject::connect(&m_model, &FileSelectionModel::exportReady,
                         [&](const CodeTreeExporter::Result &, bool,
                             const QString &error) {
                             exportReady = true;
                             exportError = error;
                         });
        m_model.requestExport(exportPath, false);

        // Requesting stats immediately must use a separate channel and not
        // cancel the in-flight export.
        m_model.requestStats();

        QTRY_VERIFY(exportReady);
        QVERIFY(exportError.isEmpty());
        QFile file(exportPath);
        QVERIFY(file.exists());
    }

    void selectedFilesAreSortedByPathLess()
    {
        m_model.setFileChecked(QStringLiteral("src/b.cpp"), true);
        m_model.setFileChecked(QStringLiteral("a.txt"), true);
        m_model.setFileChecked(QStringLiteral("src/c.h"), true);
        const QStringList selected = m_model.selectedFiles();
        QVERIFY(std::is_sorted(selected.begin(), selected.end(),
                               PathUtil::pathLess));
        QCOMPARE(selected,
                 (QStringList{QStringLiteral("a.txt"),
                              QStringLiteral("src/b.cpp"),
                              QStringLiteral("src/c.h")}));
    }

    void filterSelectionSortedByPathLess()
    {
        write(QStringLiteral("a.txt"), "a\n");
        write(QStringLiteral("src/b.cpp"), "b\n");
        write(QStringLiteral("src/c.h"), "c\n");

        FileOpsWorker worker;
        QSignalSpy spy(&worker, &FileOpsWorker::manifestLoaded);
        worker.setWantedOps(1);
        QMetaObject::invokeMethod(
            &worker, "filterSelection",
            Q_ARG(QString, m_dir->path()),
            Q_ARG(QStringList,
                  (QStringList{QStringLiteral("src/c.h"),
                               QStringLiteral("a.txt"),
                               QStringLiteral("src/b.cpp")})),
            Q_ARG(quint64, 1));
        QTRY_COMPARE(spy.count(), 1);
        const QStringList loaded = spy.takeFirst().at(0).toStringList();
        QVERIFY(std::is_sorted(loaded.begin(), loaded.end(),
                               PathUtil::pathLess));
        QCOMPARE(loaded,
                 (QStringList{QStringLiteral("a.txt"),
                              QStringLiteral("src/b.cpp"),
                              QStringLiteral("src/c.h")}));
    }

    void nestedScanHonorsAncestorGitignore()
    {
        QVERIFY(QDir().mkpath(m_dir->filePath(QStringLiteral("a/b"))));
        write(QStringLiteral("a/.gitignore"), "ignored.txt\n");
        write(QStringLiteral("a/kept.txt"), "keep\n");
        write(QStringLiteral("a/b/ignored.txt"), "skip\n");
        write(QStringLiteral("a/b/kept2.txt"), "keep2\n");

        FolderScanWorker worker;
        QSignalSpy spy(&worker, &FolderScanWorker::finished);
        worker.setWanted(42);
        QMetaObject::invokeMethod(
            &worker, "scan",
            Q_ARG(QString, m_dir->path()),
            Q_ARG(QString, m_dir->filePath(QStringLiteral("a/b"))),
            Q_ARG(QString, QStringLiteral("a/b")),
            Q_ARG(bool, false), Q_ARG(bool, false),
            Q_ARG(quint64, 42));
        QTRY_COMPARE(spy.count(), 1);
        const QStringList files = spy.takeFirst().at(2).toStringList();
        QVERIFY(files.contains(QStringLiteral("a/b/kept2.txt")));
        QVERIFY(!files.contains(QStringLiteral("a/b/ignored.txt")));
        QVERIFY(!files.contains(QStringLiteral("a/kept.txt")));
    }

    void scanRootDoesNotDoubleLoadGitignore()
    {
        write(QStringLiteral(".gitignore"), "*.tmp\n");
        write(QStringLiteral("keep.txt"), "keep\n");
        write(QStringLiteral("junk.tmp"), "skip\n");

        FolderScanWorker worker;
        QSignalSpy spy(&worker, &FolderScanWorker::finished);
        worker.setWanted(7);
        QMetaObject::invokeMethod(
            &worker, "scan",
            Q_ARG(QString, m_dir->path()),
            Q_ARG(QString, m_dir->path()),
            Q_ARG(QString, QStringLiteral(".")),
            Q_ARG(bool, false), Q_ARG(bool, false),
            Q_ARG(quint64, 7));
        QTRY_COMPARE(spy.count(), 1);
        const QStringList files = spy.takeFirst().at(2).toStringList();
        QVERIFY(files.contains(QStringLiteral(".gitignore")));
        QVERIFY(files.contains(QStringLiteral("keep.txt")));
        QVERIFY(!files.contains(QStringLiteral("junk.tmp")));
    }

private:
    void write(const QString &relativePath, const QByteArray &content)
    {
        QFile file(m_dir->filePath(relativePath));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }

    std::unique_ptr<QTemporaryDir> m_dir;
    FileSelectionModel m_model;
};

int runFileSelectionModelTests(int argc, char *argv[])
{
    TestFileSelectionModel test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_fileselectionmodel.moc"
