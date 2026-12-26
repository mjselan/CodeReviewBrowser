#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QList>

#include <cstdint>
#include <cstdio>

#include "appicons.h"

namespace {

#pragma pack(push, 1)
struct IcoHeader {
    uint16_t reserved;
    uint16_t type;
    uint16_t count;
};
struct IcoEntry {
    uint8_t width;
    uint8_t height;
    uint8_t colorCount;
    uint8_t reserved;
    uint16_t planes;
    uint16_t bitCount;
    uint32_t bytesInRes;
    uint32_t imageOffset;
};
struct BitmapInfoHeader {
    uint32_t size;
    int32_t width;
    int32_t height;
    uint16_t planes;
    uint16_t bitCount;
    uint32_t compression;
    uint32_t sizeImage;
    int32_t xPelsPerMeter;
    int32_t yPelsPerMeter;
    uint32_t clrUsed;
    uint32_t clrImportant;
};
#pragma pack(pop)

bool writeIco(const QString &path)
{
    const QList<int> sizes{16, 24, 32, 48, 64, 128, 256};
    QList<QByteArray> blobs;

    for (int size : sizes) {
        const QImage src = makeAppIcon(size).convertToFormat(QImage::Format_ARGB32);
        if (src.isNull()) {
            return false;
        }

        const int maskRowBytes = ((size + 31) / 32) * 4;
        const uint32_t andBytes = static_cast<uint32_t>(maskRowBytes * size);

        BitmapInfoHeader info{};
        info.size = sizeof(info);
        info.width = size;
        info.height = size * 2; // XOR + AND masks
        info.planes = 1;
        info.bitCount = 32;
        info.compression = 0;
        info.sizeImage = static_cast<uint32_t>(size * size * 4 + andBytes);

        QByteArray blob;
        blob.append(reinterpret_cast<const char *>(&info), sizeof(info));

        // BMP DIB stores rows bottom-up in BGRA order.
        for (int y = size - 1; y >= 0; --y) {
            const uchar *row = src.constScanLine(y);
            for (int x = 0; x < size; ++x) {
                const uchar b = row[x * 4 + 0];
                const uchar g = row[x * 4 + 1];
                const uchar r = row[x * 4 + 2];
                const uchar a = row[x * 4 + 3];
                blob.append(static_cast<char>(b));
                blob.append(static_cast<char>(g));
                blob.append(static_cast<char>(r));
                blob.append(static_cast<char>(a));
            }
        }
        // AND mask: all zero (opaque via the alpha channel).
        blob.append(QByteArray(andBytes, '\0'));
        blobs.append(blob);
    }

    IcoHeader header{0, 1, static_cast<uint16_t>(sizes.size())};
    uint32_t offset = static_cast<uint32_t>(
        sizeof(header) + sizeof(IcoEntry) * sizes.size());

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    if (file.write(reinterpret_cast<const char *>(&header), sizeof(header)) !=
        sizeof(header)) {
        return false;
    }
    for (int i = 0; i < sizes.size(); ++i) {
        IcoEntry entry{};
        entry.width = sizes[i] == 256 ? 0 : static_cast<uint8_t>(sizes[i]);
        entry.height = sizes[i] == 256 ? 0 : static_cast<uint8_t>(sizes[i]);
        entry.planes = 1;
        entry.bitCount = 32;
        entry.bytesInRes = static_cast<uint32_t>(blobs[i].size());
        entry.imageOffset = offset;
        if (file.write(reinterpret_cast<const char *>(&entry), sizeof(entry)) !=
            sizeof(entry)) {
            return false;
        }
        offset += entry.bytesInRes;
    }
    for (const QByteArray &blob : blobs) {
        if (file.write(blob) != blob.size()) {
            return false;
        }
    }
    file.close();
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (app.arguments().size() != 2) {
        fprintf(stderr, "usage: makeico <output.ico>\n");
        return 2;
    }
    if (!writeIco(app.arguments().at(1))) {
        fprintf(stderr, "makeico: failed to write %s\n",
                qPrintable(app.arguments().at(1)));
        return 1;
    }
    return 0;
}
