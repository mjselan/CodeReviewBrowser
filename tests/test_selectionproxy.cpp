#include "core/fileselectionmodel.h"
#include "ui/selectionproxymodel.h"

#include <QDir>
#include <QFile>
#include <QFileSystemModel>
#include <QObject>
#include <QTemporaryDir>
#include <QtTest>

class TestSelectionProxy : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        QVERIFY(m_dir.isValid());
        QVERIFY(QDir().mkpath(m_dir.filePath(QStringLiteral("src"))));
        write(QStringLiteral("a.txt"), "hello\n");
        write(QStringLiteral("src/b.cpp"), "int main() {}\n");
        write(QStringLiteral("src/c.h"), "#pragma once\n");
        write(QStringLiteral("src/image.bin"), QByteArray("\0\0\1", 3));

        m_selection.setAutoPersist(false);
        m_selection.setRoot(m_dir.path());
        m_fs.setRootPath(m_dir.path());
        m_proxy.setSourceModel(&m_fs);
        m_proxy.setSelection(&m_selection);
        m_proxy.setRoot(m_dir.path());
    }

    void checkboxesFollowSelection()
    {
        const QModelIndex a = m_proxy.mapFromSource(
            m_fs.index(m_dir.filePath(QStringLiteral("a.txt"))));
        QVERIFY(a.isValid());
        QCOMPARE(m_proxy.data(a, Qt::CheckStateRole).toInt(), int(Qt::Unchecked));
        QVERIFY(m_proxy.setData(a, Qt::Checked, Qt::CheckStateRole));
        QCOMPARE(m_proxy.data(a, Qt::CheckStateRole).toInt(), int(Qt::Checked));
        QVERIFY(m_selection.isFileChecked(QStringLiteral("a.txt")));
    }

    void triStateFolderAndBinaryExclusion()
    {
        const QModelIndex src = m_proxy.mapFromSource(
            m_fs.index(m_dir.filePath(QStringLiteral("src"))));
        const QModelIndex cpp = m_proxy.mapFromSource(
            m_fs.index(m_dir.filePath(QStringLiteral("src/b.cpp"))));
        const QModelIndex bin = m_proxy.mapFromSource(
            m_fs.index(m_dir.filePath(QStringLiteral("src/image.bin"))));
        QVERIFY(src.isValid() && cpp.isValid() && bin.isValid());

        QCOMPARE(m_proxy.data(src, Qt::CheckStateRole).toInt(),
                 int(Qt::Unchecked));
        QVERIFY(m_proxy.flags(src) & Qt::ItemIsUserCheckable);
        QVERIFY(!(m_proxy.flags(src) & Qt::ItemIsUserTristate));

        QSignalSpy layoutSpy(&m_proxy, &QAbstractItemModel::layoutChanged);
        QSignalSpy dataSpy(&m_proxy, &QAbstractItemModel::dataChanged);
        m_proxy.refresh();
        QCOMPARE(layoutSpy.count(), 0);
        QVERIFY(dataSpy.count() > 0);

        // A partially checked folder (from a single checked text file) still
        // checks all eligible files when clicked (no ItemIsUserTristate).
        QVERIFY(m_proxy.setData(cpp, Qt::Checked, Qt::CheckStateRole));
        QTRY_COMPARE(m_proxy.data(src, Qt::CheckStateRole).toInt(),
                     int(Qt::PartiallyChecked));
        QVERIFY(m_proxy.setData(src, Qt::PartiallyChecked, Qt::CheckStateRole));

        QVERIFY(m_proxy.setData(src, Qt::Checked, Qt::CheckStateRole));
        QTRY_COMPARE(m_proxy.data(src, Qt::CheckStateRole).toInt(),
                     int(Qt::Checked));
        QVERIFY(m_selection.isFileChecked(QStringLiteral("src/b.cpp")));
        QVERIFY(m_selection.isFileChecked(QStringLiteral("src/c.h")));
        QVERIFY(!m_selection.isFileChecked(QStringLiteral("src/image.bin")));

        QVERIFY(m_proxy.setData(src, Qt::Unchecked, Qt::CheckStateRole));
        QCOMPARE(m_proxy.data(src, Qt::CheckStateRole).toInt(),
                 int(Qt::Unchecked));
        QVERIFY(!m_selection.isFileChecked(QStringLiteral("src/b.cpp")));

        QVERIFY(!(m_proxy.flags(bin) & Qt::ItemIsUserCheckable));
        QCOMPARE(m_proxy.data(bin.siblingAtColumn(2), Qt::DisplayRole).toString(),
                 QStringLiteral("Binary (excluded)"));
    }

    void lazyFetchMoreIsForwarded()
    {
        QFileSystemModel fs;
        fs.setFilter(QDir::AllEntries | QDir::NoDotAndDotDot);
        fs.setRootPath(m_dir.path());
        SelectionProxyModel proxy;
        proxy.setSourceModel(&fs);
        proxy.setSelection(&m_selection);
        proxy.setRoot(m_dir.path());

        const QModelIndex root = proxy.mapFromSource(fs.index(m_dir.path()));
        QVERIFY(root.isValid());
        QTRY_VERIFY(proxy.rowCount(root) >= 2);
        QStringList names;
        for (int row = 0; row < proxy.rowCount(root); ++row) {
            names.append(proxy.data(proxy.index(row, 0, root)).toString());
        }
        QVERIFY(names.contains(QStringLiteral("a.txt")));
        QVERIFY(names.contains(QStringLiteral("src")));
    }

private:
    void write(const QString &relativePath, const QByteArray &content)
    {
        QFile file(m_dir.filePath(relativePath));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }

    QTemporaryDir m_dir;
    FileSelectionModel m_selection;
    QFileSystemModel m_fs;
    SelectionProxyModel m_proxy;
};

int runSelectionProxyTests(int argc, char *argv[])
{
    TestSelectionProxy test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_selectionproxy.moc"
