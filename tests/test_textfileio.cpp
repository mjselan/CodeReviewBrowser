#include "core/textfileio.h"

#include <QFile>
#include <QObject>
#include <QTemporaryDir>
#include <QtTest>

using namespace TextFileIO;

class TestTextFileIO : public QObject {
    Q_OBJECT

private slots:
    void binaryDetection()
    {
        QVERIFY(!isLikelyBinary(QByteArray()));
        QVERIFY(!isLikelyBinary("Hello, world!\nLine 2\r\n"));
        QVERIFY(!isLikelyBinary(QByteArray("\xFF\xFEH\0e\0", 6))); // UTF-16 LE BOM
        QVERIFY(isLikelyBinary(QByteArray("abc\0def", 7)));
        QVERIFY(isLikelyBinary(QByteArray(8, '\x01') + "text"));
        QVERIFY(!isLikelyBinary(QByteArray("caf\xE9\n", 5))); // Latin-1 text
    }

    void lineEndingRoundTrips()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("sample.txt"));

        const QVector<QPair<LineEnding, QByteArray>> cases{
            {LineEnding::Lf, "one\ntwo\nthree\n"},
            {LineEnding::Crlf, "one\r\ntwo\r\nthree\r\n"},
            {LineEnding::Cr, "one\rtwo\rthree\r"},
        };
        for (const auto &[ending, bytes] : cases) {
            QFile raw(path);
            QVERIFY(raw.open(QIODevice::WriteOnly));
            QCOMPARE(raw.write(bytes), bytes.size());
            raw.close();

            const Document doc = load(path);
            QVERIFY(doc.error.isEmpty());
            QVERIFY(!doc.binary);
            QCOMPARE(doc.encoding, Encoding::Utf8);
            QCOMPARE(doc.lineEnding, ending);
            QCOMPARE(doc.text, QStringLiteral("one\ntwo\nthree\n"));
            QCOMPARE(doc.lineCount, 3);
            QCOMPARE(doc.byteSize, bytes.size());

            QString error;
            QVERIFY(save(path, doc.text, doc.encoding, doc.lineEnding, &error));
            QVERIFY(error.isEmpty());
            QFile check(path);
            QVERIFY(check.open(QIODevice::ReadOnly));
            QCOMPARE(check.readAll(), bytes);
        }

        QFile mixed(path);
        QVERIFY(mixed.open(QIODevice::WriteOnly));
        mixed.write("a\nb\r\nc\r");
        mixed.close();
        QCOMPARE(detectLineEnding(QStringLiteral("a\nb\r\nc\r")), LineEnding::Mixed);
        QCOMPARE(load(path).lineEnding, LineEnding::Mixed);
    }

    void bomRoundTrips()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("bom.txt"));
        const QString text = QStringLiteral("alpha\nβeta\n");

        const QVector<QPair<Encoding, QByteArray>> cases{
            {Encoding::Utf8Bom, "\xEF\xBB\xBF"},
            {Encoding::Utf16LeBom, "\xFF\xFE"},
            {Encoding::Utf16BeBom, "\xFE\xFF"},
        };
        for (const auto &[encoding, bom] : cases) {
            QVERIFY(save(path, text, encoding, LineEnding::Crlf));
            const Document doc = load(path);
            QVERIFY(doc.error.isEmpty());
            QCOMPARE(doc.encoding, encoding);
            QCOMPARE(doc.lineEnding, LineEnding::Crlf);
            QCOMPARE(doc.text, text);
            QCOMPARE(doc.lineCount, 2);
            QFile raw(path);
            QVERIFY(raw.open(QIODevice::ReadOnly));
            QVERIFY(raw.readAll().startsWith(bom));
        }
    }

    void latin1Fallback()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("latin1.txt"));
        const QByteArray bytes = "caf\xE9\nna\xEFve\n";
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();

        const Document doc = load(path);
        QVERIFY(doc.error.isEmpty());
        QCOMPARE(doc.encoding, Encoding::Latin1);
        QVERIFY(doc.text.contains(u'é'));
        QVERIFY(save(path, doc.text, doc.encoding, doc.lineEnding));
        QFile check(path);
        QVERIFY(check.open(QIODevice::ReadOnly));
        QCOMPARE(check.readAll(), bytes);
    }

    void binaryAndLargeFileGuards()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString binaryPath = dir.filePath(QStringLiteral("image.bin"));
        QFile binary(binaryPath);
        QVERIFY(binary.open(QIODevice::WriteOnly));
        binary.write(QByteArray("\x89PNG\r\n\x1A\n\0\0", 10));
        binary.close();
        QVERIFY(load(binaryPath).binary);

        const QString textPath = dir.filePath(QStringLiteral("large.txt"));
        QFile text(textPath);
        QVERIFY(text.open(QIODevice::WriteOnly));
        text.write("0123456789");
        text.close();
        const Document smallLimit = load(textPath, 4);
        QVERIFY(smallLimit.tooLarge);
        QVERIFY(!smallLimit.error.isEmpty());
    }

    void preservesMixedLineEndings()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("mixed.txt"));
        const QByteArray bytes = "one\r\ntwo\nthree\r";
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();

        const Document doc = load(path);
        QCOMPARE(doc.lineEnding, LineEnding::Mixed);
        QCOMPARE(doc.lineEndings.size(), 3);
        QVERIFY(save(doc, doc.text + QStringLiteral("four\n")));

        QFile check(path);
        QVERIFY(check.open(QIODevice::ReadOnly));
        QCOMPARE(check.readAll(), QByteArray("one\r\ntwo\nthree\rfour\r\n"));
    }

    void refusesUnencodableCharacters()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("latin.txt"));
        const QByteArray bytes = "caf\xE9\n";
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();

        const Document doc = load(path);
        QCOMPARE(doc.encoding, Encoding::Latin1);
        QString error;
        const QString badText = QStringLiteral("caf") + QChar(0x03B1)
                                + QStringLiteral("\n");
        QVERIFY(!save(doc, badText, &error));
        QVERIFY(!error.isEmpty());
        QFile check(path);
        QVERIFY(check.open(QIODevice::ReadOnly));
        QCOMPARE(check.readAll(), bytes);
    }

    void windows1252SmartQuotesAndEuro()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("cp1252.txt"));
        // 0x80 = €, 0x93/0x94 = “/”, 0x91/0x92 = ‘/’
        const QByteArray bytes = QByteArray::fromHex("8093919492930a63afE9");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();

        const Document doc = load(path);
        QCOMPARE(doc.encoding, Encoding::Latin1);
        QVERIFY(doc.text.contains(QChar(0x20ac)));
        QVERIFY(doc.text.contains(QChar(0x201c)));
        QVERIFY(doc.text.contains(QChar(0x2019)));
        QVERIFY(save(doc, doc.text));
        QFile check(path);
        QVERIFY(check.open(QIODevice::ReadOnly));
        QCOMPARE(check.readAll(), bytes);
    }

    void mixedEndingsFollowContentAfterInsertion()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("mixed.txt"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("one\r\ntwo\nthree\r");
        file.close();

        const Document doc = load(path);
        // Insert a line at the top: existing endings must stay with their lines.
        QVERIFY(save(doc, QStringLiteral("zero\none\ntwo\nthree\n")));
        QFile check(path);
        QVERIFY(check.open(QIODevice::ReadOnly));
        QCOMPARE(check.readAll(), QByteArray("zero\r\none\r\ntwo\nthree\r"));
    }

    void probeDistinguishesUnreadable()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QCOMPARE(probeFile(dir.filePath(QStringLiteral("missing.txt"))).kind,
                 FileKind::Unreadable);
        const QString path = dir.filePath(QStringLiteral("ok.txt"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("ok");
        file.close();
        QCOMPARE(probeFile(path).kind, FileKind::Text);
    }

    void rejectsDamagedBomSequences()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("damaged.txt"));
        // UTF-16 LE BOM followed by an odd number of bytes.
        const QByteArray bytes = QByteArray::fromHex("fffe610062");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();

        const Document doc = load(path);
        QVERIFY(!doc.error.isEmpty());
        QVERIFY(doc.text.isEmpty());
    }

    void labelsAndCounts()
    {
        QCOMPARE(encodingLabel(Encoding::Utf8Bom), QStringLiteral("UTF-8 BOM"));
        QCOMPARE(lineEndingLabel(LineEnding::Crlf), QStringLiteral("CRLF"));
        QCOMPARE(countLines(QString()), 0);
        QCOMPARE(countLines(QStringLiteral("a\nb")), 2);
        QCOMPARE(countLines(QStringLiteral("a\nb\n")), 2);
    }
};

int runTextFileIOTests(int argc, char *argv[])
{
    TestTextFileIO test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_textfileio.moc"
