// Copyright 1996-2024 Cyberbotics Ltd.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     https://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "WbTreeView.hpp"

#include "WbActionManager.hpp"
#include "WbContextMenuGenerator.hpp"
#include "WbField.hpp"
#include "WbNode.hpp"
#include "WbNodeOperations.hpp"
#include "WbSFString.hpp"
#include "WbSceneTreeModel.hpp"
#include "WbTreeItem.hpp"

#include <QtWidgets/QHeaderView>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QStyle>
#include <QtWidgets/QStyledItemDelegate>

class WbTreeItemDelegate : public QStyledItemDelegate {
public:
  void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
    QStyleOptionViewItem itemOption(option);

    const WbTreeItem *item = static_cast<WbTreeItem *>(index.internalPointer());
    if (item->isDefault())
      // paint unmodified tree items in black
      itemOption.palette.setColor(QPalette::Text, mDefaultColor);
    else
      // paint modified tree items in dark cyan
      itemOption.palette.setColor(QPalette::Text, mModifiedColor);

    // call the base class method for drawing the normal
    // parts of the item of the QTreeView.
    QStyledItemDelegate::paint(painter, itemOption, index);
  }

  void setDefaultColor(const QColor &color) { mDefaultColor = color; }

  void setModifiedColor(const QColor &color) { mModifiedColor = color; }

private:
  QColor mDefaultColor, mModifiedColor;
};

WbTreeView::WbTreeView(QWidget *parent) : QTreeView(parent) {
  setObjectName("TreeView");

  mIsScrollActive = false;
  mAreSingleValueFieldsShown = true;
  mIsUpdatingFilter = false;
  mTreeItemDelegate = new WbTreeItemDelegate();
  style()->polish(this);
  mTreeItemDelegate->setDefaultColor(defaultColor());
  mTreeItemDelegate->setModifiedColor(modifiedColor());
  setItemDelegate(mTreeItemDelegate);

  // display an horizontal scroll bar rather than
  // cutting strings with '...' characters
  header()->setSectionResizeMode(QHeaderView::ResizeToContents);
  header()->setStretchLastSection(false);
  header()->setDefaultSectionSize(10000);

  setContextMenuPolicy(Qt::CustomContextMenu);
  connect(this, &QTreeView::customContextMenuRequested, this, &WbTreeView::showMenu);
  // rows are updated lazily, when their parent is expanded: this also shows again the rows that were hidden under a
  // collapsed parent before all the fields were shown or the filter was cleared
  connect(this, &QTreeView::expanded, this, [this](const QModelIndex &index) {
    if (!mIsUpdatingFilter)
      updateChildRowsVisibility(index, true);
  });
}

WbTreeView::~WbTreeView() {
  delete mTreeItemDelegate;
}

void WbTreeView::focusInEvent(QFocusEvent *event) {
  QTreeView::focusInEvent(event);
  WbActionManager::instance()->enableTextEditActions(false, true);
  WbActionManager::instance()->setFocusObject(this);

  // when this widget gets keyboard focus the higlighted color of the current
  // item does not change unless we force Qt to redraw the tree view, so do
  // this by refreshing the item model
  emit refreshRequested();

  emit focusIn();
}

void WbTreeView::focusOutEvent(QFocusEvent *event) {
  if (WbActionManager::instance()->focusObject() == this)
    WbActionManager::instance()->setFocusObject(NULL);
  emit refreshRequested();
}

void WbTreeView::keyPressEvent(QKeyEvent *event) {
  if (event->key() == Qt::Key_Left) {
    if (currentIndex().parent() != rootIndex() && !isExpanded(currentIndex()))
      setCurrentIndex(currentIndex().parent());
    else if (isExpanded(currentIndex()))
      collapse(currentIndex());
  } else if (event->key() == Qt::Key_Right && isExpanded(currentIndex())) {
    // first visible child
    const QModelIndex parent = currentIndex();
    const int rowCount = model()->rowCount(parent);
    for (int row = 0; row < rowCount; ++row) {
      if (!isRowHidden(row, parent)) {
        setCurrentIndex(model()->index(row, 0, parent));
        break;
      }
    }
  } else if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
    emit doubleClickOrEnterPressed();
  else
    QTreeView::keyPressEvent(event);

  scrollToSelection();
}

void WbTreeView::currentChanged(const QModelIndex &current, const QModelIndex &previous) {
  emit selectionHasChanged();
}

void WbTreeView::itemInserted(const QModelIndex &index) {
  if (!WbNodeOperations::instance()->isFromSupervisor())
    // select new tree item
    setCurrentIndex(index);
}

void WbTreeView::showMenu(const QPoint &position) {
  emit beforeContextMenuShowed();
  const QModelIndexList indexes = selectionModel()->selectedIndexes();
  if (indexes.isEmpty())
    return;
  const WbTreeItem *item = static_cast<WbTreeItem *>(indexes.at(0).internalPointer());
  assert(item);
  WbContextMenuGenerator::generateContextMenu(mapToGlobal(position), item->node(), NULL, mExtraContextMenuActions);
}

void WbTreeView::scrollToModelIndex(const QModelIndex &index) {
  mIsScrollActive = true;
  scrollTo(index);
  mIsScrollActive = false;
}

void WbTreeView::scrollTo(const QModelIndex &index, QTreeView::ScrollHint hint) {
  if (!mIsScrollActive)
    return;

  QTreeView::scrollTo(index, hint);

  if (!index.isValid())
    return;

  // compute improved horizontal scroll position
  int level = -1;
  QModelIndex parentIndex = index.parent();
  while (parentIndex.isValid()) {
    ++level;
    parentIndex = parentIndex.parent();
  }
  horizontalScrollBar()->setValue(indentation() * level);
}

void WbTreeView::mouseDoubleClickEvent(QMouseEvent *event) {
  emit doubleClickOrEnterPressed();
}

void WbTreeView::rowsInserted(const QModelIndex &parent, int start, int end) {
  QTreeView::rowsInserted(parent, start, end);
  if (mAreSingleValueFieldsShown && mFilterText.isEmpty())
    return;

  // inserted nodes are kept only if they match the filter, as after a new filtering, but only they are matched: the other
  // branches keep their expansion; the inserted items of an MF* field only follow their field
  const WbSceneTreeModel *const treeModel = static_cast<WbSceneTreeModel *>(model());
  const WbTreeItem *const parentItem = treeModel->indexToItem(parent);
  const bool isItemList =
    parentItem->isField() && parentItem->field()->isMultiple() && parentItem->field()->type() != WB_MF_NODE;
  if (!mFilterText.isEmpty() && !isItemList) {
    QList<QModelIndex> ancestors;
    bool hasMatch = false;
    QModelIndex unmatchedAncestor = parent;
    if (parentItem->isSFNode()) {
      // a node was set in an SFNode field: its rows are the fields of that node
      hasMatch = collectFilterMatches(parent, ancestors);
      unmatchedAncestor = parent.parent();
    } else {
      for (int row = start; row <= end; ++row) {
        if (collectFilterMatches(treeModel->index(row, 0, parent), ancestors))
          hasMatch = true;
      }
    }
    if (hasMatch) {
      for (QModelIndex ancestor = unmatchedAncestor; ancestor.isValid(); ancestor = ancestor.parent()) {
        mFilterAncestors.insert(treeModel->indexToItem(ancestor));
        ancestors.append(ancestor);
      }
      mIsUpdatingFilter = true;
      for (const QModelIndex &index : ancestors)
        expand(index);
      mIsUpdatingFilter = false;
      // the parent and its ancestors may have been hidden before they held a match
      for (QModelIndex ancestor = parent; ancestor.isValid(); ancestor = ancestor.parent())
        updateChildRowsVisibility(ancestor.parent(), false);
      for (int row = start; row <= end; ++row)
        updateChildRowsVisibility(treeModel->index(row, 0, parent), true);
    }
  }
  updateChildRowsVisibility(parent, false);

  // a node inserted from the GUI is selected: it must not be hidden by the filter
  const QModelIndex current = currentIndex();
  if (mFilterText.isEmpty() || !current.isValid() ||
      (current != parent && (current.parent() != parent || current.row() < start || current.row() > end)))
    return;
  const WbTreeItem *const currentItem = treeModel->indexToItem(current);
  if ((currentItem->isNode() || currentItem->isSFNode()) && isItemHidden(currentItem))
    emit currentIndexFilteredOut();
}

void WbTreeView::rowsAboutToBeRemoved(const QModelIndex &parent, int start, int end) {
  // the removed items can't stay in the filter: a new item allocated at the same address would match
  if (!mFilterText.isEmpty()) {
    for (int row = start; row <= end; ++row)
      forgetFilterItems(model()->index(row, 0, parent));
  }
  QTreeView::rowsAboutToBeRemoved(parent, start, end);
}

void WbTreeView::forgetFilterItems(const QModelIndex &index) {
  const WbTreeItem *const item = static_cast<WbTreeItem *>(index.internalPointer());
  mFilterMatches.remove(item);
  mFilterAncestors.remove(item);
  const int rowCount = model()->rowCount(index);
  for (int row = 0; row < rowCount; ++row)
    forgetFilterItems(model()->index(row, 0, index));
}

void WbTreeView::setSingleValueFieldsShown(bool isShown) {
  if (isShown == mAreSingleValueFieldsShown)
    return;
  mAreSingleValueFieldsShown = isShown;
  updateChildRowsVisibility(rootIndex(), true);
  scrollToSelection();
}

bool WbTreeView::isItemHidden(const WbTreeItem *item) const {
  if (!mAreSingleValueFieldsShown && item->isField()) {
    const WbField *const field = item->field();
    // SFNode and MF* fields stay: they carry the children of the tree or are edited in the tree
    if (field->isSingle() && field->type() != WB_SF_NODE)
      return true;
  }

  if (mFilterText.isEmpty() || mFilterMatches.contains(item) || mFilterAncestors.contains(item))
    return false;
  for (const WbTreeItem *ancestor = item->parent(); ancestor; ancestor = ancestor->parent()) {
    if (mFilterMatches.contains(ancestor))
      return false;
  }
  return true;
}

static bool isNodeMatching(const WbNode *node, const QString &text) {
  if (!node)
    return false;
  if (node->modelName().contains(text, Qt::CaseInsensitive) || node->defName().contains(text, Qt::CaseInsensitive))
    return true;
  const WbField *const nameField = node->findField("name");
  const WbSFString *const name = nameField ? dynamic_cast<const WbSFString *>(nameField->value()) : NULL;
  return name && name->value().contains(text, Qt::CaseInsensitive);
}

bool WbTreeView::collectFilterMatches(const QModelIndex &index, QList<QModelIndex> &ancestors) {
  const WbTreeItem *const item = static_cast<WbSceneTreeModel *>(model())->indexToItem(index);
  bool hasMatch = false;
  if (index.isValid() && (item->isNode() || item->isSFNode()) && isNodeMatching(item->node(), mFilterText)) {
    mFilterMatches.insert(item);
    hasMatch = true;
  }

  bool hasMatchingDescendant = false;
  const int rowCount = model()->rowCount(index);
  for (int row = 0; row < rowCount; ++row) {
    if (collectFilterMatches(model()->index(row, 0, index), ancestors))
      hasMatchingDescendant = true;
  }
  if (hasMatchingDescendant && index.isValid()) {
    mFilterAncestors.insert(item);
    ancestors.append(index);
  }
  return hasMatch || hasMatchingDescendant;
}

void WbTreeView::applyFilter() {
  mFilterMatches.clear();
  mFilterAncestors.clear();
  QList<QModelIndex> ancestors;
  collectFilterMatches(rootIndex(), ancestors);

  // expand the ancestors of the matches so that every match is visible; the rows are updated once at the end
  mIsUpdatingFilter = true;
  for (const QModelIndex &index : ancestors)
    expand(index);
  mIsUpdatingFilter = false;

  updateChildRowsVisibility(rootIndex(), true);
}

void WbTreeView::setFilterText(const QString &text) {
  const QString trimmedText = text.trimmed();
  if (trimmedText == mFilterText)
    return;

  setUpdatesEnabled(false);
  if (mFilterText.isEmpty())
    mExpandedBeforeFilter = expandedIndexes();
  mFilterText = trimmedText;

  if (mFilterText.isEmpty()) {
    mFilterMatches.clear();
    mFilterAncestors.clear();
    // restore the expansion from before filtering, one index at a time to keep the expanded/collapsed signals balanced
    const QSet<QPersistentModelIndex> expandedBeforeFilter(mExpandedBeforeFilter.cbegin(), mExpandedBeforeFilter.cend());
    mIsUpdatingFilter = true;
    for (const QPersistentModelIndex &index : expandedIndexes()) {
      if (!expandedBeforeFilter.contains(index))
        collapse(index);
    }
    for (const QPersistentModelIndex &index : mExpandedBeforeFilter) {
      if (index.isValid())
        expand(index);
    }
    mIsUpdatingFilter = false;
    mExpandedBeforeFilter.clear();
    updateChildRowsVisibility(rootIndex(), true);
  } else
    applyFilter();
  setUpdatesEnabled(true);

  if (currentIndex().isValid() && !isItemHidden(static_cast<WbTreeItem *>(currentIndex().internalPointer())))
    scrollToSelection();
  else
    scrollToTop();
}

void WbTreeView::updateChildRowsVisibility(const QModelIndex &parent, bool isRecursive) {
  const WbSceneTreeModel *const treeModel = static_cast<WbSceneTreeModel *>(model());
  if (!treeModel)
    return;
  const int rowCount = treeModel->rowCount(parent);
  for (int row = 0; row < rowCount; ++row) {
    const QModelIndex index = treeModel->index(row, 0, parent);
    const bool isHidden = isItemHidden(treeModel->indexToItem(index));
    if (isRowHidden(row, parent) != isHidden)
      setRowHidden(row, parent, isHidden);
    // rows under collapsed parents are updated when they get expanded
    if (isRecursive && isExpanded(index))
      updateChildRowsVisibility(index, true);
  }
}

QList<QPersistentModelIndex> WbTreeView::expandedIndexes() const {
  QList<QPersistentModelIndex> indexes;
  collectExpandedIndexes(rootIndex(), indexes);
  return indexes;
}

void WbTreeView::collectExpandedIndexes(const QModelIndex &parent, QList<QPersistentModelIndex> &indexes) const {
  const int rowCount = model()->rowCount(parent);
  for (int row = 0; row < rowCount; ++row) {
    const QModelIndex index = model()->index(row, 0, parent);
    if (isExpanded(index)) {
      indexes.append(index);
      collectExpandedIndexes(index, indexes);
    }
  }
}
