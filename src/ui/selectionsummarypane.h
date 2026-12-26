#pragma once

#include "core/fileselectionmodel.h"

#include <QSet>
#include <QStringList>
#include <QWidget>

class QLabel;
class QListWidget;

class TestSelectionSummaryPane;

class SelectionSummaryPane : public QWidget {
    Q_OBJECT

public:
    explicit SelectionSummaryPane(QWidget *parent = nullptr);

    void setSelectionModel(FileSelectionModel *selection);
    void setStats(const FileSelectionModel::Stats &stats);

signals:
    void removeRequested(const QString &relativePath);
    void clearRequested();
    void saveRequested();
    void loadRequested();

private:
    friend class TestSelectionSummaryPane;
    FileSelectionModel *m_selection = nullptr;
    QListWidget *m_list = nullptr;
    QLabel *m_totals = nullptr;
    QStringList m_displayedFiles;
};
