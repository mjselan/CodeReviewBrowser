#include "core/pathutil.h"

#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QTemporaryDir>
#include <QtTest>

class TestPathUtil : public QObject {
    Q_OBJECT

private slots:
    void isWithinRootSamePath()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("sub"))));
        auto writeFile = [&](const QString &path) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QVERIFY(file.write("x") > 0);
        };
        writeFile(dir.filePath(QStringLiteral("a.txt")));
        writeFile(dir.filePath(QStringLiteral("sub/a.txt")));
        QVERIFY(PathUtil::isWithinRoot(dir.path(), dir.path()));
        QVERIFY(PathUtil::isWithinRoot(dir.path(), dir.filePath(QStringLiteral("a.txt"))));
        QVERIFY(PathUtil::isWithinRoot(dir.path(), dir.filePath(QStringLiteral("sub/a.txt"))));
    }

    void isWithinRootSiblingCollision()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("proj"))));
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("proj2"))));
        QVERIFY(!PathUtil::isWithinRoot(dir.filePath(QStringLiteral("proj")),
                                        dir.filePath(QStringLiteral("proj2/a.txt"))));
        QVERIFY(!PathUtil::isWithinRoot(dir.filePath(QStringLiteral("proj2")),
                                        dir.filePath(QStringLiteral("proj/a.txt"))));
    }

    void isWithinRootSymlinkedAncestor()
    {
        QTemporaryDir real;
        QVERIFY(real.isValid());
        QVERIFY(QDir().mkpath(real.filePath(QStringLiteral("repo/sub"))));
        {
            QFile file(real.filePath(QStringLiteral("repo/sub/file.txt")));
            QVERIFY(file.open(QIODevice::WriteOnly));
            QVERIFY(file.write("x") > 0);
        }

        QTemporaryDir linkDir;
        QVERIFY(linkDir.isValid());
        const QString parentLink = linkDir.filePath(QStringLiteral("parentlink"));
        // QFile::link may create a shortcut/hard link on platforms without
        // symlink privileges (e.g. Windows); only run this test for real
        // directory symlinks.
        if (!QFile::link(real.path(), parentLink)
            || !QFileInfo(parentLink).isSymLink()) {
            QSKIP("Symbolic link creation is not permitted on this filesystem");
        }
        // An ancestor of root (parentlink) is a symlink: canonicalizing root
        // must resolve it, otherwise every file inside root is rejected.
        const QString root = parentLink + QStringLiteral("/repo");
        if (!QFileInfo(root).isDir()) {
            QSKIP("Directory symbolic links are not supported on this filesystem");
        }
        const QString candidate = root + QStringLiteral("/sub/file.txt");
        QVERIFY(PathUtil::isWithinRoot(root, candidate));
        QVERIFY(PathUtil::isWithinRoot(root, root)); // candidate == root
    }

    void isWithinRootSymlinkEscape()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QTemporaryDir outside;
        QVERIFY(outside.isValid());
        const QString secret = outside.filePath(QStringLiteral("secret.txt"));
        {
            QFile file(secret);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QVERIFY(file.write("s\n") > 0);
        }
        const QString link = dir.filePath(QStringLiteral("escape.txt"));
        if (!QFile::link(secret, link) || !QFileInfo(link).isSymLink()) {
            QSKIP("Symbolic link creation is not permitted on this filesystem");
        }
        QVERIFY(!PathUtil::isWithinRoot(dir.path(), link));
        QVERIFY(!PathUtil::isWithinRoot(dir.path(), dir.path() + QStringLiteral("/..")));
    }

    void isWithinRootNonExistentCandidate()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(!PathUtil::isWithinRoot(dir.path(), dir.filePath(QStringLiteral("missing.txt"))));
    }

    void pathLessOrdering()
    {
        QVERIFY(PathUtil::pathLess(QStringLiteral("a.txt"), QStringLiteral("b.txt")));
        QVERIFY(!PathUtil::pathLess(QStringLiteral("b.txt"), QStringLiteral("a.txt")));
        QVERIFY(!PathUtil::pathLess(QStringLiteral("a.txt"), QStringLiteral("a.txt")));
        // Case-folding is primary.
        QVERIFY(PathUtil::pathLess(QStringLiteral("Abc"), QStringLiteral("abd")));
        QVERIFY(!PathUtil::pathLess(QStringLiteral("abd"), QStringLiteral("Abc")));
        // Exact-string tiebreak when case-folded equal ("ABC" < "abc").
        QVERIFY(PathUtil::pathLess(QStringLiteral("ABC"), QStringLiteral("abc")));
        QVERIFY(!PathUtil::pathLess(QStringLiteral("abc"), QStringLiteral("ABC")));
    }
};

int runPathUtilTests(int argc, char *argv[])
{
    TestPathUtil test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_pathutil.moc"
