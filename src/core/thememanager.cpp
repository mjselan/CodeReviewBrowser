#include "thememanager.h"

#include <QApplication>
#include <QColor>
#include <QGuiApplication>
#include <QPalette>
#include <QStyle>
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
#include <QStyleHints>
#endif

ThemeManager::ThemeManager(QObject *parent) : QObject(parent) {}

void ThemeManager::setMode(Mode mode)
{
    if (m_mode == mode) {
        return;
    }
    m_mode = mode;
    apply();
    emit modeChanged(mode);
}

void ThemeManager::apply() const
{
    QPalette palette = qApp->style()->standardPalette();

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    auto *hints = QGuiApplication::styleHints();
    switch (m_mode) {
    case Mode::System:
        hints->setColorScheme(Qt::ColorScheme::Unknown);
        break;
    case Mode::Light:
        hints->setColorScheme(Qt::ColorScheme::Light);
        break;
    case Mode::Dark:
        hints->setColorScheme(Qt::ColorScheme::Dark);
        break;
    }
#else
    // Qt < 6.8 has no styleHints()->setColorScheme(); apply a palette-based
    // fallback for explicit Dark/Light while System keeps the OS palette.
    if (m_mode == Mode::Dark) {
        palette.setColor(QPalette::Window, QColor(35, 38, 41));
        palette.setColor(QPalette::WindowText, QColor(235, 235, 235));
        palette.setColor(QPalette::Base, QColor(28, 30, 33));
        palette.setColor(QPalette::AlternateBase, QColor(42, 45, 49));
        palette.setColor(QPalette::Text, QColor(235, 235, 235));
        palette.setColor(QPalette::Button, QColor(48, 52, 56));
        palette.setColor(QPalette::ButtonText, QColor(235, 235, 235));
        palette.setColor(QPalette::Highlight, QColor(38, 96, 186));
        palette.setColor(QPalette::HighlightedText, Qt::white);
    } else if (m_mode == Mode::Light) {
        palette = QPalette(QColor(240, 240, 240));
        palette.setColor(QPalette::Window, QColor(245, 245, 245));
        palette.setColor(QPalette::Base, Qt::white);
        palette.setColor(QPalette::AlternateBase, QColor(235, 235, 235));
        palette.setColor(QPalette::WindowText, QColor(30, 30, 30));
        palette.setColor(QPalette::Text, QColor(30, 30, 30));
        palette.setColor(QPalette::Button, QColor(230, 230, 230));
        palette.setColor(QPalette::ButtonText, QColor(30, 30, 30));
        palette.setColor(QPalette::Highlight, QColor(38, 96, 186));
        palette.setColor(QPalette::HighlightedText, Qt::white);
    }
#endif
    qApp->setPalette(palette);
}
