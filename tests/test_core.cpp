#include <QApplication>

int runTextFileIOTests(int argc, char *argv[]);
int runFileSelectionModelTests(int argc, char *argv[]);
int runCodeTreeExporterTests(int argc, char *argv[]);
int runSelectionProxyTests(int argc, char *argv[]);
int runCodeHighlighterTests(int argc, char *argv[]);
int runMarkdownPreviewTests(int argc, char *argv[]);
int runPathUtilTests(int argc, char *argv[]);
int runFileWatchServiceTests(int argc, char *argv[]);
int runSelectionSummaryPaneTests(int argc, char *argv[]);
int runMainWindowTests(int argc, char *argv[]);

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    // Give QSettings a deterministic scope across platforms (needed for the
    // auto-persist round-trip test; Windows uses the registry by default).
    QCoreApplication::setOrganizationName(QStringLiteral("CodeReviewBrowserTests"));
    QCoreApplication::setApplicationName(QStringLiteral("test_core"));
    int failures = 0;
    failures |= runTextFileIOTests(argc, argv);
    failures |= runFileSelectionModelTests(argc, argv);
    failures |= runCodeTreeExporterTests(argc, argv);
    failures |= runSelectionProxyTests(argc, argv);
    failures |= runCodeHighlighterTests(argc, argv);
    failures |= runMarkdownPreviewTests(argc, argv);
    failures |= runPathUtilTests(argc, argv);
    failures |= runFileWatchServiceTests(argc, argv);
    failures |= runSelectionSummaryPaneTests(argc, argv);
    failures |= runMainWindowTests(argc, argv);
    return failures;
}
