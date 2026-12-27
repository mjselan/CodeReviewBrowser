#include "filelistpane.h"

#include "core/fileselectionmodel.h"
#include "ui/selectionproxymodel.h"

#include <QFileInfo>
#include <QFileSystemModel>
#include <QHeaderView>
#include <QMouseEvent>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QTableView>
#include <QVBoxLayout>

namespace {

class FileTableView : public QTableView {
    Q_OBJECT

public:
    using QTableView::QTableView;

signals:
    void rowClicked(const QModelIndex &index);

protected:
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        const QModelIndex idx = indexAt(event->pos());
        bool onCheckbox = false;
        if (idx.isValid() && idx.column() == 0) {
            QStyleOptionViewItem opt;
            opt.initFrom(this);
            opt.rect = visualRect(idx);
            opt.features |= QStyleOptionViewItem::HasCheckIndicator;
            const QVariant state = idx.data(Qt::CheckStateRole);
            if (state.isValid()) {
                opt.state |= state.toInt() == Qt::Unchecked
                                 ? QStyle::State_Off
                                 : QStyle::State_On;
            }
            const QRect checkRect = style()->subElementRect(
                QStyle::SE_ItemViewItemCheckIndicator, &opt, this);
            onCheckbox = checkRect.contains(event->pos());
        }
        QTableView::mouseReleaseEvent(event);
        if (!onCheckbox && idx.isValid()) {
            emit rowClicked(idx);
        }
    }
};

} // namespace

FileListPane::FileListPane(QWidget *parent)
    : QWidget(parent),
      m_view(new FileTableView(this)),
      m_model(new QFileSystemModel(this)),
      m_proxy(new SelectionProxyModel(this))
{
    m_model->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
    m_proxy->setSourceModel(m_model);
    m_view->setModel(m_proxy);
    m_view->setSortingEnabled(true);
    m_view->sortByColumn(0, Qt::AscendingOrder);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_view->verticalHeader()->hide();
    m_view->horizontalHeader()->setStretchLastSection(true);

    for (int col = 4; col < m_proxy->columnCount(); ++col) {
        m_view->hideColumn(col);
    }

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_view);

    connect(static_cast<FileTableView *>(m_view), &FileTableView::rowClicked,
            this, [this](const QModelIndex &index) {
        if (!index.isValid()) {
            return;
        }
        const QString path = m_model->filePath(m_proxy->mapToSource(index));
        if (!QFileInfo(path).isDir()) {
            emit fileActivated(path);
        }
    });
    connect(m_view, &QTableView::doubleClicked, this, [this](const QModelIndex &index) {
        if (!index.isValid()) {
            return;
        }
        const QString path = m_model->filePath(m_proxy->mapToSource(index));
        if (QFileInfo(path).isDir()) {
            emit folderActivated(path);
        } else {
            emit fileActivated(path);
        }
    });
}

void FileListPane::setFolder(const QString &absolutePath)
{
    if (absolutePath.isEmpty()) {
        m_view->setRootIndex(QModelIndex());
        return;
    }
    m_model->setRootPath(absolutePath);
    m_view->setRootIndex(m_proxy->mapFromSource(m_model->index(absolutePath)));
}

void FileListPane::setRoot(const QString &root)
{
    m_root = root;
    m_proxy->setRoot(root);
}

void FileListPane::setSelectionModel(FileSelectionModel *selection)
{
    m_selection = selection;
    m_proxy->setSelection(selection);
}

void FileListPane::clearProbeCache()
{
    m_proxy->clearProbeCache();
}

#include "filelistpane.moc"
