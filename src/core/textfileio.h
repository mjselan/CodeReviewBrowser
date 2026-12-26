#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

namespace TextFileIO {

enum class Encoding {
    Utf8,
    Utf8Bom,
    Utf16LeBom,
    Utf16BeBom,
    Latin1
};

enum class LineEnding {
    Lf,
    Crlf,
    Cr,
    Mixed
};

enum class FileKind {
    Text,
    Binary,
    Unreadable
};

struct ProbeResult {
    FileKind kind = FileKind::Unreadable;
    qint64 size = 0;
};

struct Document {
    QString filePath;
    QString text;
    Encoding encoding = Encoding::Utf8;
    LineEnding lineEnding = LineEnding::Lf;
    // Original per-break endings for Mixed files, in order, so saving can
    // reproduce them instead of flattening the whole file to LF.
    QVector<LineEnding> lineEndings;
    qint64 byteSize = 0;
    int lineCount = 0;
    bool binary = false;
    bool tooLarge = false;
    QString error;
};

// Content-based binary detection: NUL bytes, control-character density, and
// invalid UTF-8 heuristics on an initial chunk. Binary extensions are only a
// fast hint, never the sole criterion.
bool isLikelyBinary(const QByteArray &chunk);
bool isLikelyBinaryFile(const QString &filePath);
// Distinguishes text, binary, and unreadable/missing files in one probe.
ProbeResult probeFile(const QString &filePath);

Encoding detectEncoding(const QByteArray &data);
LineEnding detectLineEnding(const QString &text);

// Loads a text document losslessly (UTF-8/UTF-16 BOMs, Latin-1 fallback).
// Sets Document::binary instead of decoding when binary content is detected.
Document load(const QString &filePath, qint64 maxTextBytes = 32 * 1024 * 1024);

// Writes back using the original encoding, BOM, and line-ending style.
bool save(const QString &filePath, const QString &text,
          Encoding encoding, LineEnding lineEnding, QString *error = nullptr);
// Saves using all metadata from a loaded Document (including Mixed line endings).
bool save(const Document &doc, const QString &text, QString *error = nullptr);

QString encodingLabel(Encoding encoding);
QString lineEndingLabel(LineEnding ending);
int countLines(const QString &text);

} // namespace TextFileIO
