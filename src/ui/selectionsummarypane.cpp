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
#include <QScrollBar>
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

    const auto removeSelected = [this]() {
        // Copy the paths first: each removal rebuilds the list.
        QStringList paths;
        for (const QListWidgetItem *item : m_list->selectedItems()) {
            paths.append(item->text());
        }
        for (const QString &path : paths) {
            emit removeRequested(path);
        }
    };
    connect(removeButton, &QPushButton::clicked, this, removeSelected);
    connect(clearButton, &QPushButton::clicked, this, &SelectionSummaryPane::clearRequested);
    connect(saveButton, &QPushButton::clicked, this, &SelectionSummaryPane::saveRequested);
    connect(loadButton, &QPushButton::clicked, this, &SelectionSummaryPane::loadRequested);
    connect(static_cast<SummaryListWidget *>(m_list), &SummaryListWidget::removeCurrent,
            this, removeSelected);
    connect(static_cast<SummaryListWidget *>(m_list), &SummaryListWidget::contextRemove,
            this, removeSelected);
}

void SelectionSummaryPane::setSelectionModel(FileSelectionModel *selection)
{
    m_selection = selection;
    m_displayedFiles.clear();
    m_list->clear();
}

void SelectionSummaryPane::setStats(const FileSelectionModel::Stats &stats)
{
    const QStringList files = m_selection ? m_selection->selectedFiles()
                                          : QStringList();
    if (files == m_displayedFiles) {
        m_totals->setText(QStringLiteral("%1 files | %2 bytes | %3 lines")
                              .arg(stats.fileCount)
                              .arg(stats.totalBytes)
                              .arg(stats.totalLines));
        return;
    }

    // Preserve scroll position and the current selection across rebuilds.
    const int scrollValue = m_list->verticalScrollBar()->value();
    QSet<QString> selectedTexts;
    for (const QListWidgetItem *item : m_list->selectedItems()) {
        selectedTexts.insert(item->text());
    }

    m_list->blockSignals(true);
    m_list->clear();
    m_list->addItems(files);
    for (int i = 0; i < m_list->count(); ++i) {
        QListWidgetItem *item = m_list->item(i);
        if (selectedTexts.contains(item->text())) {
            item->setSelected(true);
        }
    }
    m_list->blockSignals(false);
    m_list->verticalScrollBar()->setValue(scrollValue);

    m_displayedFiles = files;
    m_totals->setText(QStringLiteral("%1 files | %2 bytes | %3 lines")
                          .arg(stats.fileCount)
                          .arg(stats.totalBytes)
                          .arg(stats.totalLines));
}

#include "selectionsummarypane.moc"
