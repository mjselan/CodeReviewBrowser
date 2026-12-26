#include "appicons.h"

#include <QPainter>
#include <QPen>

namespace {
constexpr qreal kScale = 1.0 / 256.0;
}

QImage makeAppIcon(int size)
{
    if (size <= 0) {
        return {};
    }

    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(size * kScale, size * kScale);

    // Rounded backing tile.
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#2563eb"));
    painter.drawRoundedRect(8, 8, 240, 240, 44, 44);

    // Folder tab + body.
    painter.setBrush(QColor("#f8fafc"));
    painter.drawRoundedRect(34, 62, 188, 146, 18, 18);
    painter.drawRoundedRect(34, 48, 92, 36, 14, 14);

    // A small tree inside the folder: spine and three files.
    painter.setBrush(QColor("#93c5fd"));
    painter.drawRoundedRect(62, 92, 8, 92, 3, 3);
    painter.setBrush(QColor("#1d4ed8"));
    painter.drawRoundedRect(80, 98, 96, 14, 4, 4);
    painter.setBrush(QColor("#3b82f6"));
    painter.drawRoundedRect(80, 126, 68, 14, 4, 4);
    painter.setBrush(QColor("#60a5fa"));
    painter.drawRoundedRect(80, 154, 82, 14, 4, 4);

    // Angle brackets to suggest source/code review.
    QPen pen(QColor("#0f172a"));
    pen.setWidth(10);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawLine(118, 174, 104, 188);
    painter.drawLine(104, 188, 118, 202);
    painter.drawLine(154, 174, 168, 188);
    painter.drawLine(168, 188, 154, 202);

    painter.end();
    return image;
}

QIcon appIcon()
{
    QIcon icon;
    for (int size : {16, 24, 32, 48, 64, 128, 256}) {
        icon.addPixmap(QPixmap::fromImage(makeAppIcon(size)));
    }
    return icon;
}
