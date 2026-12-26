#include "selectionsummarypane.h"

#include "core/fileselectionmodel.h"

#include <QAction>
#include <QContextMenuEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

class SummaryListWidget : public QListWidget {
    Q_OBJECT

public:
    explicit SummaryListWidget(QWidget *parent = nullptr) : QListWidget(parent) {}

signals:
    void removeCurrent();
    void contextRemove();

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
            emit removeCurrent();
            return;
        }
        QListWidget::keyPressEvent(event);
    }

    void contextMenuEvent(QContextMenuEvent *event) override
    {
        QMenu menu(this);
        QAction *remove = menu.addAction(QStringLiteral("Remove Selected"));
        remove->setEnabled(currentItem() != nullptr);
        QAction *choice = menu.exec(event->globalPos());
        if (choice == remove) {
            emit contextRemove();
        }
    }
};

} // namespace

SelectionSummaryPane::SelectionSummaryPane(QWidget *parent)
    : QWidget(parent),
      m_list(new SummaryListWidget(this)),
      m_totals(new QLabel(this))
{
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setToolTip(QStringLiteral("Delete to remove, right-click for actions"));
    m_totals->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto *buttons = new QHBoxLayout;
    auto *removeButton = new QPushButton(QStringLiteral("Remove"), this);
    auto *clearButton = new QPushButton(QStringLiteral("Clear"), this);
    auto *saveButton = new QPushButton(QStringLiteral("Save..."), this);
    auto *loadButton = new QPushButton(QStringLiteral("Load..."), this);
    buttons->addWidget(removeButton);
    buttons->addWidget(clearButton);
    buttons->addStretch();
    buttons->addWidget(saveButton);
    buttons->addWidget(loadButton);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_list);
    layout->addWidget(m_totals);
    layout->addLayout(buttons);

    connect(removeButton, &QPushButton::clicked, this, [this]() {
        if (m_list->currentItem()) {
            emit removeRequested(m_list->currentItem()->text());
        }
    });
    connect(clearButton, &QPushButton::clicked, this, &SelectionSummaryPane::clearRequested);
    connect(saveButton, &QPushButton::clicked, this, &SelectionSummaryPane::saveRequested);
    connect(loadButton, &QPushButton::clicked, this, &SelectionSummaryPane::loadRequested);
    connect(static_cast<SummaryListWidget *>(m_list), &SummaryListWidget::removeCurrent,
            this, [this]() {
                if (m_list->currentItem()) {
                    emit removeRequested(m_list->currentItem()->text());
                }
            });
    connect(static_cast<SummaryListWidget *>(m_list), &SummaryListWidget::contextRemove,
            this, [this]() {
                if (m_list->currentItem()) {
                    emit removeRequested(m_list->currentItem()->text());
                }
            });
}

void SelectionSummaryPane::setSelectionModel(FileSelectionModel *selection)
{
    m_selection = selection;
}

void SelectionSummaryPane::setStats(const FileSelectionModel::Stats &stats)
{
    m_list->clear();
    if (m_selection) {
        m_list->addItems(m_selection->selectedFiles());
    }
    m_totals->setText(QStringLiteral("%1 files | %2 bytes | %3 lines")
                          .arg(stats.fileCount)
                          .arg(stats.totalBytes)
                          .arg(stats.totalLines));
}

#include "selectionsummarypane.moc"
