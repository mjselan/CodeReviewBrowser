#include "textfileio.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>
#include <QStringConverter>
#include <QStringDecoder>
#include <QStringEncoder>

#include <algorithm>
#include <array>

namespace TextFileIO {
namespace {

constexpr char kUtf8Bom[] = "\xEF\xBB\xBF";
constexpr char kUtf16LeBom[] = "\xFF\xFE";
constexpr char kUtf16BeBom[] = "\xFE\xFF";
constexpr qint64 kProbeBytes = 64 * 1024;

bool startsWith(const QByteArray &data, const char *magic, qsizetype length)
{
    return data.size() >= length && data.startsWith(QByteArrayView(magic, length));
}

bool isUtf8Valid(const QByteArray &data)
{
    // Strict RFC 3629 validation: QStringDecoder's Utf8 replacement behaviour
    // can accept 8-bit text, so explicit validation keeps Latin-1 fallback
    // reliable.
    const auto *bytes = reinterpret_cast<const unsigned char *>(data.constData());
    const qsizetype size = data.size();
    for (qsizetype i = 0; i < size;) {
        const unsigned char lead = bytes[i];
        if (lead < 0x80) {
            ++i;
            continue;
        }
        qsizetype extra = 0;
        quint32 cp = 0;
        quint32 minimum = 0;
        if (lead >= 0xc2 && lead <= 0xdf) {
            extra = 1;
            cp = lead & 0x1f;
            minimum = 0x80;
        } else if (lead >= 0xe0 && lead <= 0xef) {
            extra = 2;
            cp = lead & 0x0f;
            minimum = 0x800;
        } else if (lead >= 0xf0 && lead <= 0xf4) {
            extra = 3;
            cp = lead & 0x07;
            minimum = 0x10000;
        } else {
            return false;
        }
        if (i + extra >= size) {
            return false;
        }
        for (qsizetype j = 1; j <= extra; ++j) {
            const unsigned char next = bytes[i + j];
            if ((next & 0xc0) != 0x80) {
                return false;
            }
            cp = (cp << 6) | (next & 0x3f);
        }
        if (cp < minimum || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) {
            return false;
        }
        i += extra + 1;
    }
    return true;
}

// Windows-1252 replacements for C1 control bytes 0x80..0x9F (undefined slots
// map to their identical Unicode code point so they round-trip).
constexpr char16_t kCp1252High[32]{
    0x20ac, 0x0081, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
    0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008d, 0x017d, 0x008f,
    0x0090, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
    0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x009d, 0x017e, 0x0178,
};

QString decodeWindows1252(const QByteArray &data)
{
    // Qt's ICU-backed codec handles Windows-1252 when available.
    QStringDecoder icu(QStringLiteral("windows-1252"));
    if (icu.isValid()) {
        const QString text = icu.decode(data);
        if (!icu.hasError()) {
            return text;
        }
    }
    QString text;
    text.reserve(data.size());
    for (unsigned char b : data) {
        text += b < 0x80 || b >= 0xa0 ? QChar(b)
                                      : QChar(kCp1252High[b - 0x80]);
    }
    return text;
}

bool encodeWindows1252(const QString &text, QByteArray *out)
{
    QStringEncoder icu(QStringLiteral("windows-1252"));
    if (icu.isValid()) {
        *out = icu.encode(text);
        if (!icu.hasError()) {
            return true;
        }
    }
    QByteArray encoded;
    encoded.reserve(text.size());
    for (QChar ch : text) {
        const ushort cp = ch.unicode();
        if (cp < 0x80 || (cp >= 0xa0 && cp <= 0xff)) {
            encoded.append(static_cast<char>(cp));
            continue;
        }
        int found = -1;
        for (int i = 0; i < 32; ++i) {
            if (kCp1252High[i] == cp) {
                found = 0x80 + i;
                break;
            }
        }
        if (found < 0) {
            return false;
        }
        encoded.append(static_cast<char>(found));
    }
    *out = encoded;
    return true;
}

bool encodeText(const QString &text, Encoding encoding, QByteArray *out)
{
    switch (encoding) {
    case Encoding::Utf8Bom: {
        QStringEncoder encoder(QStringConverter::Utf8);
        *out = QByteArray(kUtf8Bom, 3) + encoder.encode(text);
        return !encoder.hasError();
    }
    case Encoding::Utf16LeBom: {
        QStringEncoder encoder(QStringConverter::Utf16LE);
        *out = QByteArray(kUtf16LeBom, 2) + encoder.encode(text);
        return !encoder.hasError();
    }
    case Encoding::Utf16BeBom: {
        QStringEncoder encoder(QStringConverter::Utf16BE);
        *out = QByteArray(kUtf16BeBom, 2) + encoder.encode(text);
        return !encoder.hasError();
    }
    case Encoding::Latin1:
        return encodeWindows1252(text, out);
    case Encoding::Utf8:
        break;
    }
    QStringEncoder encoder(QStringConverter::Utf8);
    *out = encoder.encode(text);
    return !encoder.hasError();
}

QVector<LineEnding> splitLineEndings(const QString &text)
{
    QVector<LineEnding> endings;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text[i] == u'\r') {
            if (i + 1 < text.size() && text[i + 1] == u'\n') {
                endings.append(LineEnding::Crlf);
                ++i;
            } else {
                endings.append(LineEnding::Cr);
            }
        } else if (text[i] == u'\n') {
            endings.append(LineEnding::Lf);
        }
    }
    return endings;
}

QString normalizeLineEndings(QString text)
{
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(u'\r', u'\n');
    return text;
}

QString applyLineEndings(QString text, LineEnding ending)
{
    if (ending == LineEnding::Crlf) {
        text.replace(u'\n', QStringLiteral("\r\n"));
    } else if (ending == LineEnding::Cr) {
        text.replace(u'\n', u'\r');
    }
    return text;
}

QString endingString(LineEnding ending)
{
    if (ending == LineEnding::Crlf) {
        return QStringLiteral("\r\n");
    }
    if (ending == LineEnding::Cr) {
        return QStringLiteral("\r");
    }
    return QStringLiteral("\n");
}

// Aligns original Mixed endings by the content of the line preceding each
// break, so inserting or deleting lines elsewhere does not shift endings to
// the wrong lines. New lines use the most frequent original ending.
QString applyLineEndings(const QString &text, const Document &doc)
{
    if (doc.lineEnding != LineEnding::Mixed) {
        return applyLineEndings(text, doc.lineEnding);
    }

    QHash<QString, LineEnding> endingAfterLine;
    QHash<LineEnding, int> counts;
    const QStringList originalLines = doc.text.split(u'\n');
    for (qsizetype i = 0;
         i < doc.lineEndings.size() && i < originalLines.size(); ++i) {
        endingAfterLine.insert(originalLines[i], doc.lineEndings[i]);
        ++counts[doc.lineEndings[i]];
    }
    LineEnding dominant = LineEnding::Lf;
    int best = -1;
    for (LineEnding ending : doc.lineEndings) {
        if (counts[ending] > best) {
            best = counts[ending];
            dominant = ending;
        }
    }

    const QStringList lines = text.split(u'\n');
    QString out;
    for (qsizetype i = 0; i + 1 < lines.size(); ++i) {
        out += lines[i];
        out += endingString(endingAfterLine.value(lines[i], dominant));
    }
    out += lines.last();
    return out;
}

bool writeEncoded(const QString &filePath, const QByteArray &encoded,
                  QString *error)
{
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    if (file.write(encoded) != encoded.size() || !file.commit()) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    return true;
}

} // namespace

bool isLikelyBinary(const QByteArray &chunk)
{
    if (chunk.isEmpty()) {
        return false;
    }
    // UTF-16 text legitimately contains NUL bytes, but always carries a BOM.
    if (startsWith(chunk, kUtf16LeBom, 2) || startsWith(chunk, kUtf16BeBom, 2)) {
        return false;
    }
    if (chunk.contains('\0')) {
        return true;
    }

    qsizetype suspicious = 0;
    for (unsigned char c : chunk) {
        if (c == 0x7f || (c < 0x20 && c != '\t' && c != '\n' && c != '\r'
                          && c != '\f' && c != '\v')) {
            ++suspicious;
        }
    }
    // A single control byte can occur in exotic text; a dense cluster is
    // characteristic of compressed/compiled binary content.
    return suspicious > 0 && (suspicious * 100 / chunk.size()) >= 2;
}

ProbeResult probeFile(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return {FileKind::Unreadable, QFileInfo(filePath).size()};
    }
    const QByteArray chunk = file.read(kProbeBytes);
    return {isLikelyBinary(chunk) ? FileKind::Binary : FileKind::Text,
            file.size()};
}

bool isLikelyBinaryFile(const QString &filePath)
{
    return probeFile(filePath).kind == FileKind::Binary;
}

Encoding detectEncoding(const QByteArray &data)
{
    if (startsWith(data, kUtf8Bom, 3)) {
        return Encoding::Utf8Bom;
    }
    if (startsWith(data, kUtf16LeBom, 2)) {
        return Encoding::Utf16LeBom;
    }
    if (startsWith(data, kUtf16BeBom, 2)) {
        return Encoding::Utf16BeBom;
    }
    return isUtf8Valid(data) ? Encoding::Utf8 : Encoding::Latin1;
}

LineEnding detectLineEnding(const QString &text)
{
    qsizetype crlf = 0;
    qsizetype lf = 0;
    qsizetype cr = 0;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text[i] == u'\r') {
            if (i + 1 < text.size() && text[i + 1] == u'\n') {
                ++crlf;
                ++i;
            } else {
                ++cr;
            }
        } else if (text[i] == u'\n') {
            ++lf;
        }
    }
    int styles = (crlf > 0) + (lf > 0) + (cr > 0);
    if (styles > 1) {
        return LineEnding::Mixed;
    }
    if (crlf > 0) {
        return LineEnding::Crlf;
    }
    if (cr > 0) {
        return LineEnding::Cr;
    }
    return LineEnding::Lf;
}

int countLines(const QString &text)
{
    if (text.isEmpty()) {
        return 0;
    }
    const qsizetype newlines = text.count(u'\n');
    return static_cast<int>(newlines + (text.endsWith(u'\n') ? 0 : 1));
}

Document load(const QString &filePath, qint64 maxTextBytes)
{
    Document doc;
    doc.filePath = filePath;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        doc.error = file.errorString();
        return doc;
    }
    doc.byteSize = file.size();
    if (maxTextBytes > 0 && doc.byteSize > maxTextBytes) {
        doc.tooLarge = true;
        doc.error = QStringLiteral("File exceeds the %1 MB preview limit")
                        .arg(maxTextBytes / (1024 * 1024));
        return doc;
    }

    const QByteArray data = file.read(maxTextBytes > 0 ? maxTextBytes : file.size());
    if (isLikelyBinary(data)) {
        doc.binary = true;
        return doc;
    }

    doc.encoding = detectEncoding(data);
    bool damaged = false;
    switch (doc.encoding) {
    case Encoding::Utf8Bom: {
        QStringDecoder decoder(QStringConverter::Utf8);
        doc.text = decoder.decode(data.sliced(3));
        damaged = decoder.hasError();
        break;
    }
    case Encoding::Utf16LeBom: {
        QStringDecoder decoder(QStringConverter::Utf16LE);
        doc.text = decoder.decode(data.sliced(2));
        damaged = decoder.hasError() || data.size() % 2 != 0;
        break;
    }
    case Encoding::Utf16BeBom: {
        QStringDecoder decoder(QStringConverter::Utf16BE);
        doc.text = decoder.decode(data.sliced(2));
        damaged = decoder.hasError() || data.size() % 2 != 0;
        break;
    }
    case Encoding::Latin1:
        doc.text = decodeWindows1252(data);
        break;
    case Encoding::Utf8: {
        QStringDecoder decoder(QStringConverter::Utf8);
        doc.text = decoder.decode(data);
        break;
    }
    }

    if (damaged) {
        // Saving replacement characters would destroy the original bytes.
        doc.text.clear();
        doc.error = QStringLiteral("Invalid byte sequence for the file's BOM");
        return doc;
    }

    doc.lineEnding = detectLineEnding(doc.text);
    if (doc.lineEnding == LineEnding::Mixed) {
        doc.lineEndings = splitLineEndings(doc.text);
    }
    doc.text = normalizeLineEndings(std::move(doc.text));
    doc.lineCount = countLines(doc.text);
    return doc;
}

bool save(const QString &filePath, const QString &text, Encoding encoding,
          LineEnding lineEnding, QString *error)
{
    QByteArray encoded;
    if (!encodeText(applyLineEndings(text, lineEnding), encoding, &encoded)) {
        if (error) {
            *error = QStringLiteral("Text contains characters that cannot be "
                                    "represented in %1")
                         .arg(encodingLabel(encoding));
        }
        return false;
    }
    return writeEncoded(filePath, encoded, error);
}

bool save(const Document &doc, const QString &text, QString *error)
{
    const QString converted = applyLineEndings(text, doc);
    QByteArray encoded;
    if (!encodeText(converted, doc.encoding, &encoded)) {
        if (error) {
            *error = QStringLiteral("Text contains characters that cannot be "
                                    "represented in %1")
                         .arg(encodingLabel(doc.encoding));
        }
        return false;
    }
    return writeEncoded(doc.filePath, encoded, error);
}

QString encodingLabel(Encoding encoding)
{
    switch (encoding) {
    case Encoding::Utf8:
        return QStringLiteral("UTF-8");
    case Encoding::Utf8Bom:
        return QStringLiteral("UTF-8 BOM");
    case Encoding::Utf16LeBom:
        return QStringLiteral("UTF-16 LE BOM");
    case Encoding::Utf16BeBom:
        return QStringLiteral("UTF-16 BE BOM");
    case Encoding::Latin1:
        return QStringLiteral("Latin-1");
    }
    return {};
}

QString lineEndingLabel(LineEnding ending)
{
    switch (ending) {
    case LineEnding::Lf:
        return QStringLiteral("LF");
    case LineEnding::Crlf:
        return QStringLiteral("CRLF");
    case LineEnding::Cr:
        return QStringLiteral("CR");
    case LineEnding::Mixed:
        return QStringLiteral("Mixed");
    }
    return {};
}

} // namespace TextFileIO
