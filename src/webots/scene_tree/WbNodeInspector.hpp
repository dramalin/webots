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

#ifndef WB_NODE_INSPECTOR_HPP
#define WB_NODE_INSPECTOR_HPP

//
// Description: inspector showing every field of one node at once
//
// Each single-value field gets its own instance of the WbValueEditor subclass of its type, bound with
// edit(node, field, -1), so applying a value goes through WbValueEditor::apply() and the undo stack. The items of the MF*
// fields but MFNode are listed under their row, one editor per item bound with edit(node, field, item), with buttons
// asking the scene tree to insert and remove items through its undo commands.
// SFNode and MFNode fields show a summary and a button that asks the scene tree to select them. The context menu of the
// other rows resets their field.
//

#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QTimer>
#include <QtWidgets/QWidget>

#include <vector>

class WbExternProtoEditor;
class WbField;
class WbNode;
class WbNodeEditor;
class WbPhysicsViewer;
class WbPositionViewer;
class WbValue;
class WbValueEditor;
class WbVelocityViewer;

class QHBoxLayout;
class QLabel;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;

class WbNodeInspector : public QWidget {
  Q_OBJECT

public:
  explicit WbNodeInspector(QWidget *parent = NULL);
  virtual ~WbNodeInspector() override;

  // show every field of this node; NULL shows the empty state
  void showNode(WbNode *node);

  // scroll to the row of this field of the shown node and highlight it, and to this item of an MF* field
  void focusField(WbField *field, int item = -1);

  // show the list of the IMPORTABLE EXTERNPROTO declarations of the world
  void showExternProto();

  // copy the field values of the shown node into the rows
  void updateValues();

  // apply the pending edits of every row, e.g. before saving the world
  void applyChanges();

  // copy the value of this field, if it is shown, into its editors, dropping the changes they have not applied yet
  void discardPendingEdits(const WbField *field);

signals:
  // a field value was changed from the inspector
  void valueChanged();
  // the file has to be opened in the text editor
  void editRequested(const QString &fileName);
  // the dictionary needs to be updated, e.g. a DEF name was changed
  void dictionaryUpdateRequested();
  // an SFNode or MFNode field is edited in the scene tree: select it there
  void selectFieldInTreeRequested(WbField *field);
  // insert a default item at this index of an MF* field, or remove this item, with the undo commands of the scene tree
  void itemInsertionRequested(WbField *field, int index);
  void itemRemovalRequested(WbField *field, int index);
  // reset this field but SFNode and MFNode to its default value, as the scene tree does
  void fieldResetRequested(WbField *field);

protected:
  bool event(QEvent *event) override;
  bool eventFilter(QObject *watched, QEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;
  void showEvent(QShowEvent *event) override;
  void hideEvent(QHideEvent *event) override;

private:
  // a collapsible section: a header button and a body holding the rows
  struct Section {
    QWidget *widget;
    QToolButton *header;
    QWidget *body;
    QVBoxLayout *bodyLayout;
    QString preferenceKey;
  };

  // one field of the shown node
  struct Row {
    WbField *field;
    QWidget *widget;
    QLabel *nameLabel;
    WbValueEditor *editor;  // single-value fields
    QLabel *summary;        // SFNode and MFNode fields
    bool isDirty;
    // MF* fields but MFNode: one editor per item, built while the list is expanded
    QToolButton *itemsToggle;
    QToolButton *addItemButton;
    QWidget *itemsWidget;
    QPushButton *moreItemsButton;
    QList<QWidget *> itemWidgets;
    QList<WbValueEditor *> itemEditors;
    int itemCount;         // size of the field when the item editors were built, -1 once they are stopped
    int shownItemCount;    // items given an editor: the first ones, page by page
    bool isFixedRowCount;  // inertiaMatrix and centerOfMass: items can't be inserted or removed once set
  };

  WbNode *mNode;
  std::vector<Row> mRows;
  QHash<const WbField *, int> mRowIndices;
  QList<int> mDirtyRows;
  QList<QMetaObject::Connection> mConnections;
  int mHighlightedRow;
  QPointer<QWidget> mHighlightedItem;
  int mLabelWidth;
  // incremented each time the rows are cleared, so that loops calling into editors stop if the rows were rebuilt meanwhile
  int mRowsGeneration;
  // the state of the inspector before the shown PROTO instance is regenerated, restored on the regenerated one: rows are
  // identified by field name, the expanded item lists map to the number of items they show
  bool mIsAwaitingRegeneration;
  int mScrollValueBeforeRegeneration;
  QHash<QString, int> mExpandedItemListsBeforeRegeneration;
  QString mFocusedFieldBeforeRegeneration;
  int mFocusedItemBeforeRegeneration;
  QTimer mRefreshTimer;

  QStackedWidget *mPages;
  QLabel *mTitleLabel;
  QLabel *mSubtitleLabel;
  QScrollArea *mScrollArea;
  WbExternProtoEditor *mExternProtoEditor;
  WbNodeEditor *mNodeEditor;
  QPointer<WbValue> mNodeEditorValue;
  QLabel *mUseNodeLabel;
  Section mPositionSection;
  Section mFieldsSection;
  Section mLiveValuesSection;
  QLabel *mPositionViewerLabel;
  WbPositionViewer *mPositionViewer;
  QLabel *mVelocityViewerLabel;
  WbVelocityViewer *mVelocityViewer;
  QLabel *mPhysicsViewerLabel;
  WbPhysicsViewer *mPhysicsViewer;
  QWidget *mFooter;
  QPushButton *mRobotWindowButton;
  QPushButton *mControllerButton;

  Section createSection(const QString &title, const QString &preferenceKey);
  void setSectionExpanded(Section &section, bool isExpanded);
  void createRow(WbField *field, Section &section);
  void createItemList(Row &row, int index, QHBoxLayout *layout);
  void setItemsExpanded(int index, bool isExpanded);
  void rebuildItems(int index);
  void createItem(int index, int item);
  void stopEditingItems(Row &row);
  WbValueEditor *createEditor(const WbField *field, QWidget *parent);
  void prepareEditor(WbValueEditor *editor, int index, int generation);
  void clearRows(bool isNodeAlive);
  void refreshRow(int index);
  void markRowDirty(int index);
  void updateHeader();
  void bindNodeEditor();
  void unbindNodeEditor();
  void showLiveValues();
  void updateLiveValuesSelection(bool isShown);
  void clearLiveValues();
  void setHighlightedRow(int index, int item);
  void updateLabelWidth();
  void restoreStateAfterRegeneration();

private slots:
  void flushDirtyRows();
  void handleNodeBeingDestroyed();
  void handlePreNodeRegeneration(WbNode *node, bool nested);
  void handlePostNodeRegeneration(WbNode *node);
  void handleAbortNodeRegeneration();
};

#endif
