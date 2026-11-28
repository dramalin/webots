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

#ifndef WB_TREE_VIEW_HPP
#define WB_TREE_VIEW_HPP

//
// Description: A regular QTreeView, just specialized for displaying non-default tree items in a different color
//

#include <QtCore/QList>
#include <QtCore/QPersistentModelIndex>
#include <QtCore/QSet>
#include <QtGui/QKeyEvent>
#include <QtWidgets/QTreeView>

class WbTreeItem;
class WbTreeItemDelegate;

class QAction;

// cppcheck-suppress noConstructor
class WbTreeView : public QTreeView {
  Q_OBJECT
  Q_PROPERTY(QColor defaultColor MEMBER mDefaultColor READ defaultColor WRITE setDefaultColor)
  Q_PROPERTY(QColor modifiedColor MEMBER mModifiedColor READ modifiedColor WRITE setModifiedColor)

public:
  explicit WbTreeView(QWidget *parent = NULL);
  virtual ~WbTreeView();

  void scrollToSelection() { scrollToModelIndex(currentIndex()); }
  void scrollToModelIndex(const QModelIndex &index);
  void scrollTo(const QModelIndex &index, QTreeView::ScrollHint hint = QTreeView::EnsureVisible) override;

  const QColor &defaultColor() const { return mDefaultColor; }
  const QColor &modifiedColor() const { return mModifiedColor; }

  void setDefaultColor(const QColor &color) { mDefaultColor = color; }
  void setModifiedColor(const QColor &color) { mModifiedColor = color; }

  // actions appended to the context menu
  void setExtraContextMenuActions(const QList<QAction *> &actions) { mExtraContextMenuActions = actions; }

  // single-value field rows (all fields but SFNode and MF*) are shown by default
  void setSingleValueFieldsShown(bool isShown);
  // keep only the nodes whose model name, DEF name or name field contains the text, their ancestors and their descendants;
  // an empty text clears the filter and restores the expansion from before filtering
  void setFilterText(const QString &text);
  const QString &filterText() const { return mFilterText; }
  // whether the row of this item is hidden by the filter or by the hidden single-value fields
  bool isItemHidden(const WbTreeItem *item) const;

public slots:
  void itemInserted(const QModelIndex &index);
  void showMenu(const QPoint &position);

signals:
  void doubleClickOrEnterPressed();
  void selectionHasChanged();
  void focusIn();
  void refreshRequested();
  void beforeContextMenuShowed();
  // an inserted row became the current index but the filter hides it
  void currentIndexFilteredOut();

protected:
  void currentChanged(const QModelIndex &current, const QModelIndex &previous) override;
  void focusInEvent(QFocusEvent *event) override;
  void focusOutEvent(QFocusEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;
  void rowsInserted(const QModelIndex &parent, int start, int end) override;
  void rowsAboutToBeRemoved(const QModelIndex &parent, int start, int end) override;

private:
  QColor mDefaultColor, mModifiedColor;
  WbTreeItemDelegate *mTreeItemDelegate;
  bool mIsScrollActive;
  QList<QAction *> mExtraContextMenuActions;
  bool mAreSingleValueFieldsShown;
  QString mFilterText;
  // matching items and their ancestors, the descendants of a match are kept too
  QSet<const WbTreeItem *> mFilterMatches;
  QSet<const WbTreeItem *> mFilterAncestors;
  QList<QPersistentModelIndex> mExpandedBeforeFilter;
  bool mIsUpdatingFilter;

  void applyFilter();
  bool collectFilterMatches(const QModelIndex &index, QList<QModelIndex> &ancestors);
  void forgetFilterItems(const QModelIndex &index);
  void updateChildRowsVisibility(const QModelIndex &parent, bool isRecursive);
  QList<QPersistentModelIndex> expandedIndexes() const;
  void collectExpandedIndexes(const QModelIndex &parent, QList<QPersistentModelIndex> &indexes) const;
  void mouseDoubleClickEvent(QMouseEvent *event) override;
};

#endif
