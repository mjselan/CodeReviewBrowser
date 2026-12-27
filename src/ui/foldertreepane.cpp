#include "foldertreepane.h"

#include "core/fileselectionmodel.h"
#include "ui/selectionproxymodel.h"

#include <QDir>
#include <QFileSystemModel>

FolderTreePane::FolderTreePane(QWidget *parent)
    : QTreeView(parent),
      m_model(new QFileSystemModel(this)),
      m_proxy(new SelectionProxyModel(this))
{
    // Empty rootPath shows "My Computer" (all drives) on Windows and the
    // filesystem root on Unix; the opened project root is expanded/selected
    // inside that tree instead of replacing its top level.
    m_model->setFilter(QDir::Dirs | QDir::Drives | QDir::NoDotAndDotDot | QDir::Hidden);
    m_model->setRootPath(QString());
    m_proxy->setSourceModel(m_model);
    setModel(m_proxy);
    setHeaderHidden(true);
    setAnimated(false);
    setIndentation(18);
    setUniformRowHeights(true);
    for (int col = 1; col < m_proxy->columnCount(); ++col) {
        hideColumn(col);
    }

    connect(m_model, &QFileSystemModel::directoryLoaded,
            this, [this](const QString &dir) {
                if (m_root.isEmpty() || m_expanding) {
                    return;
                }
                const auto caseSensitivity =
#ifdef Q_OS_WIN
                    Qt::CaseInsensitive;
#else
                    Qt::CaseSensitive;
#endif
                QString loaded = QDir::fromNativeSeparators(QDir::cleanPath(dir));
                const QString target = QDir::fromNativeSeparators(
                    QDir::cleanPath(m_root));
                if (!loaded.endsWith(u'/')) {
                    loaded += u'/';
                }
                if (target.compare(loaded, caseSensitivity) == 0
                    || target.startsWith(loaded, caseSensitivity)) {
                    expandToRoot();
                }
            });
    connect(this, &QTreeView::clicked, this, [this](const QModelIndex &index) {
        if (index.isValid()) {
            emit folderActivated(m_model->filePath(m_proxy->mapToSource(index)));
        }
    });
}

void FolderTreePane::setRoot(const QString &root)
{
    m_root = root;
    m_proxy->setRoot(root);
    if (root.isEmpty()) {
        setRootIndex(QModelIndex());
        return;
    }
    expandToRoot();
}

void FolderTreePane::expandToRoot()
{
    if (m_expanding || m_root.isEmpty()) {
        return;
    }
    m_expanding = true;
    const QModelIndex target = m_model->index(m_root);
    if (target.isValid()) {
        QVector<QModelIndex> chain;
        for (QModelIndex current = target; current.isValid();
             current = current.parent()) {
            chain.prepend(current);
        }
        for (const QModelIndex &src : chain) {
            expand(m_proxy->mapFromSource(src));
        }
        const QModelIndex proxyTarget = m_proxy->mapFromSource(target);
        if (currentIndex() != proxyTarget) {
            setCurrentIndex(proxyTarget);
            scrollTo(proxyTarget);
        }
    }
    m_expanding = false;
}

void FolderTreePane::setSelectionModel(FileSelectionModel *selection)
{
    m_selection = selection;
    m_proxy->setSelection(selection);
}

void FolderTreePane::clearProbeCache()
{
    m_proxy->clearProbeCache();
}

QString FolderTreePane::currentFolder() const
{
    return m_model->filePath(m_proxy->mapToSource(currentIndex()));
}
