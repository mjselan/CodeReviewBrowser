#pragma once

#include <QIcon>
#include <QImage>

// Renders the CodeReviewBrowser icon at the requested size. Used at runtime
// for the window/taskbar icon and by the tools/makeico + tools/makeicns build
// tools to produce the platform icon resources.
QImage makeAppIcon(int size);

// Returns a fresh QIcon (no function-local static that could outlive
// QGuiApplication during shutdown).
QIcon appIcon();
