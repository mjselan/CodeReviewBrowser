#include "selectionproxymodel.h"

#include "core/fileselectionmodel.h"
#include "core/pathutil.h"
#include "core/textfileio.h"

#include <QDir>
#include <QFileInfo>
#include <QFileSystemModel>

SelectionProxyModel::SelectionProxyModel(QObject *parent)
    : QIdentityProxyModel(parent)
{
}

void SelectionProxyModel::setRoot(const QString &root)
{
    m_root = root;
    clearProbeCache();
    refresh();
}

void SelectionProxyModel::setSelection(FileSelectionModel *selection)
{
    if (m_selection) {
        disconnect(m_selection, &FileSelectionModel::changed,
                   this, &SelectionProxyModel::refresh);
        disconnect(m_selection, &FileSelectionModel::folderStatesChanged,
                   this, &SelectionProxyModel::refresh);
    }
    m_selection = selection;
    if (m_selection) {
        connect(m_selection, &FileSelectionModel::changed,
                this, &SelectionProxyModel::refresh);
        connect(m_selection, &FileSelectionModel::folderStatesChanged,
                this, &SelectionProxyModel::refresh);
    }
    refresh();
}

void SelectionProxyModel::clearProbeCache()
{
    m_probeCache.clear();
}

void SelectionProxyModel::emitCheckStateChanged(const QModelIndex &parent)
{
    const int rows = rowCount(parent);
    const int cols = columnCount(parent);
    if (rows <= 0 || cols <= 0) {
        return;
    }
    emit dataChanged(index(0, 0, parent), index(rows - 1, cols - 1, parent),
                     {Qt::CheckStateRole});
    for (int row = 0; row < rows; ++row) {
        const QModelIndex child = index(row, 0, parent);
        if (hasChildren(child)) {
            emitCheckStateChanged(child);
        }
    }
}

void SelectionProxyModel::refresh()
{
    if (m_selection) {
        emitCheckStateChanged(QModelIndex());
    }
}

QString SelectionProxyModel::absolutePath(const QModelIndex &index) const
{
    auto *fsModel = qobject_cast<QFileSystemModel *>(sourceModel());
    return fsModel ? fsModel->filePath(mapToSource(index)) : QString();
}

QString SelectionProxyModel::relativePath(const QModelIndex &index) const
{
    const QString absolute = absolutePath(index);
    if (absolute.isEmpty() || m_root.isEmpty()) {
        return {};
    }
    return QDir(m_root).relativeFilePath(QDir::cleanPath(absolute));
}

SelectionProxyModel::ProbeKind SelectionProxyModel::probe(
    const QModelIndex &index, const QString &rel) const
{
    if (rel.isEmpty() || rel == QStringLiteral(".")) {
        return ProbeKind::Unreadable;
    }
    const QString absolute = absolutePath(index);
    if (!PathUtil::isWithinRoot(m_root, absolute)) {
        return ProbeKind::Unreadable;
    }
    auto it = m_probeCache.constFind(absolute);
    if (it != m_probeCache.constEnd()) {
        return it.value();
    }
    const auto kind = TextFileIO::probeFile(absolute).kind;
    const ProbeKind probeKind =
        kind == TextFileIO::FileKind::Text     ? ProbeKind::Text
        : kind == TextFileIO::FileKind::Binary ? ProbeKind::Binary
                                               : ProbeKind::Unreadable;
    m_probeCache.insert(absolute, probeKind);
    return probeKind;
}

QVariant SelectionProxyModel::data(const QModelIndex &index, int role) const
{
    if (!m_selection || !index.isValid()) {
        return QIdentityProxyModel::data(index, role);
    }
    const QString rel = relativePath(index);
    if (rel.isEmpty() || (rel != QStringLiteral(".")
                          && !PathUtil::isSafeRelative(rel))) {
        return QIdentityProxyModel::data(index, role);
    }

    if (role == Qt::CheckStateRole && index.column() == 0) {
        const QFileInfo info(absolutePath(index));
        if (info.isDir()) {
            return static_cast<int>(m_selection->folderCheckState(rel));
        }
        if (probe(index, rel) != ProbeKind::Text) {
            return QVariant();
        }
        return m_selection->isFileChecked(rel) ? Qt::Checked : Qt::Unchecked;
    }

    if (role == Qt::DisplayRole && index.column() == 2) {
        const QFileInfo info(absolutePath(index));
        if (info.isFile()) {
            const ProbeKind kind = probe(index, rel);
            if (kind == ProbeKind::Binary) {
                return QStringLiteral("Binary (excluded)");
            }
            if (kind == ProbeKind::Unreadable) {
                return QStringLiteral("Unreadable (excluded)");
            }
        }
    }
    return QIdentityProxyModel::data(index, role);
}

bool SelectionProxyModel::setData(const QModelIndex &index, const QVariant &value,
                                  int role)
{
    if (role != Qt::CheckStateRole || !m_selection || !index.isValid()) {
        return QIdentityProxyModel::setData(index, value, role);
    }
    const QString rel = relativePath(index);
    if (rel.isEmpty() || (rel != QStringLiteral(".")
                          && !PathUtil::isSafeRelative(rel))
        || !PathUtil::isWithinRoot(m_root, absolutePath(index))) {
        return false;
    }
    const bool checked = value.toInt() != Qt::Unchecked;
    const QFileInfo info(absolutePath(index));
    if (info.isDir()) {
        m_selection->setFolderChecked(rel, checked);
    } else if (probe(index, rel) == ProbeKind::Text) {
        m_selection->setFileChecked(rel, checked);
    } else {
        return false;
    }
    return true;
}

Qt::ItemFlags SelectionProxyModel::flags(const QModelIndex &index) const
{
    Qt::ItemFlags base = QIdentityProxyModel::flags(index);
    if (!m_selection || !index.isValid() || index.column() != 0) {
        return base;
    }
    const QString rel = relativePath(index);
    if (rel.isEmpty() || (rel != QStringLiteral(".")
                          && !PathUtil::isSafeRelative(rel))
        || !PathUtil::isWithinRoot(m_root, absolutePath(index))) {
        return base;
    }
    const QFileInfo info(absolutePath(index));
    if (info.isDir()) {
        // Do not set ItemIsUserTristate: PartiallyChecked is a computed
        // display state; clicks toggle Unchecked/Partial -> Checked -> Unchecked.
        return base | Qt::ItemIsUserCheckable;
    }
    if (probe(index, rel) == ProbeKind::Text) {
        return base | Qt::ItemIsUserCheckable;
    }
    return base & ~Qt::ItemIsUserCheckable;
}

bool SelectionProxyModel::hasChildren(const QModelIndex &parent) const
{
    return sourceModel() && sourceModel()->hasChildren(mapToSource(parent));
}

bool SelectionProxyModel::canFetchMore(const QModelIndex &parent) const
{
    return sourceModel() && sourceModel()->canFetchMore(mapToSource(parent));
}

void SelectionProxyModel::fetchMore(const QModelIndex &parent)
{
    if (sourceModel()) {
        sourceModel()->fetchMore(mapToSource(parent));
    }
}
