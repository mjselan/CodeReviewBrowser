#include "ui/mainwindow.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFileOpenEvent>

namespace {

class BrowserApplication : public QApplication {
public:
    using QApplication::QApplication;

    MainWindow *window = nullptr;
    QString pendingFile;

    static void openPath(MainWindow *mainWindow, const QString &path)
    {
        const QFileInfo info(path);
        if (!info.exists() || !mainWindow) {
            return;
        }
        if (info.isDir()) {
            mainWindow->openRoot(info.canonicalFilePath());
        } else {
            mainWindow->openRoot(info.absoluteDir().canonicalPath());
            mainWindow->openFile(info.canonicalFilePath());
        }
    }

protected:
    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::FileOpen) {
            const QString path = static_cast<QFileOpenEvent *>(event)->file();
            if (window) {
                openPath(window, path);
            } else {
                // macOS can deliver FileOpen before the main window exists.
                pendingFile = path;
            }
            return true;
        }
        return QApplication::event(event);
    }
};

} // namespace

int main(int argc, char *argv[])
{
    BrowserApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Martin Selan"));
    QCoreApplication::setApplicationName(QStringLiteral("CodeReviewBrowser"));
    QCoreApplication::setApplicationVersion(QStringLiteral(CODEREVIEWBROWSER_VERSION));

    MainWindow window;
    app.window = &window;
    if (!app.pendingFile.isEmpty()) {
        BrowserApplication::openPath(&window, app.pendingFile);
    } else if (app.arguments().size() > 1) {
        BrowserApplication::openPath(&window, app.arguments().at(1));
    }
    window.show();
    return app.exec();
}
