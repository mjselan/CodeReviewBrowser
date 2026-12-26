#include <QBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QImageWriter>

#include <cstdint>
#include <cstdio>

#include "appicons.h"

namespace {

struct Entry {
    const char *type;
    int size;
};

void writeBE32(QByteArray &out, uint32_t value)
{
    out.append(static_cast<char>((value >> 24) & 0xff));
    out.append(static_cast<char>((value >> 16) & 0xff));
    out.append(static_cast<char>((value >> 8) & 0xff));
    out.append(static_cast<char>(value & 0xff));
}

bool writeIcns(const QString &path)
{
    const Entry entries[] = {
        {"ic07", 128}, {"ic08", 256}, {"ic09", 512}, {"ic10", 1024},
    };
    QByteArray body;
    for (const Entry &entry : entries) {
        QByteArray png;
        QBuffer buffer(&png);
        if (!buffer.open(QIODevice::WriteOnly)) {
            return false;
        }
        QImageWriter writer(&buffer, "png");
        if (!writer.write(makeAppIcon(entry.size))) {
            return false;
        }
        buffer.close();
        body.append(entry.type, 4);
        writeBE32(body, static_cast<uint32_t>(8 + png.size()));
        body.append(png);
    }

    QByteArray out;
    out.append("icns", 4);
    writeBE32(out, static_cast<uint32_t>(8 + body.size()));
    out.append(body);

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    return file.write(out) == out.size();
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (app.arguments().size() != 2) {
        fprintf(stderr, "usage: makeicns <output.icns>\n");
        return 2;
    }
    if (!writeIcns(app.arguments().at(1))) {
        fprintf(stderr, "makeicns: failed to write %s\n",
                qPrintable(app.arguments().at(1)));
        return 1;
    }
    return 0;
}
