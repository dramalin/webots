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

#include "WbNodeInspector.hpp"

#include "WbAction.hpp"
#include "WbActionManager.hpp"
#include "WbApplication.hpp"
#include "WbBaseNode.hpp"
#include "WbBoolEditor.hpp"
#include "WbColorEditor.hpp"
#include "WbDoubleEditor.hpp"
#include "WbExtendedStringEditor.hpp"
#include "WbExternProtoEditor.hpp"
#include "WbField.hpp"
#include "WbGuiRefreshOracle.hpp"
#include "WbIntEditor.hpp"
#include "WbMultipleValue.hpp"
#include "WbNode.hpp"
#include "WbNodeEditor.hpp"
#include "WbNodeUtilities.hpp"
#include "WbPhysicsViewer.hpp"
#include "WbPose.hpp"
#include "WbPositionViewer.hpp"
#include "WbPreferences.hpp"
#include "WbProtoModel.hpp"
#include "WbRotationEditor.hpp"
#include "WbSFNode.hpp"
#include "WbSolid.hpp"
#include "WbStandardPaths.hpp"
#include "WbTemplateManager.hpp"
#include "WbTreeItem.hpp"
#include "WbUndoStack.hpp"
#include "WbValue.hpp"
#include "WbVector2Editor.hpp"
#include "WbVector3Editor.hpp"
#include "WbVelocityViewer.hpp"

#include <QtCore/QEvent>
#include <QtGui/QAction>
#include <QtGui/QKeyEvent>
#include <QtWidgets/QAbstractSpinBox>
#include <QtWidgets/QApplication>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLayout>
#include <QtWidgets/QMenu>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QStyle>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <cassert>

namespace {
  enum Page { EMPTY_PAGE = 0, NODE_PAGE, EXTERN_PROTO_PAGE };

  // width of the field name column: as in the mockup, narrower in a narrow inspector
  const int cMaximumLabelWidth = 96;
  const int cMinimumLabelWidth = 56;

  // items of an MF* field given an editor at once: large fields such as coordIndex show more on request
  const int cItemPageSize = 50;

  // label that elides its text to its width instead of widening its parent: long PROTO paths and field names must not
  // widen the inspector dock
  class WbInspectorElidedLabel : public QLabel {
  public:
    WbInspectorElidedLabel(Qt::TextElideMode mode, QWidget *parent) : QLabel(parent), mMode(mode) {
      setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }

    void setFullText(const QString &text) {
      mFullText = text;
      updateElidedText();
    }

    QSize minimumSizeHint() const override { return QSize(0, QLabel::minimumSizeHint().height()); }

  protected:
    void resizeEvent(QResizeEvent *event) override {
      QLabel::resizeEvent(event);
      updateElidedText();
    }

    void changeEvent(QEvent *event) override {
      QLabel::changeEvent(event);
      if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
        updateElidedText();
    }

  private:
    void updateElidedText() {
      const int availableWidth = contentsRect().width();
      setText(availableWidth > 0 ? fontMetrics().elidedText(mFullText, mMode, availableWidth) : mFullText);
    }

    Qt::TextElideMode mMode;
    QString mFullText;
  };

  WbInspectorElidedLabel *createElidedLabel(const QString &objectName, Qt::TextElideMode mode, QWidget *parent) {
    WbInspectorElidedLabel *const label = new WbInspectorElidedLabel(mode, parent);
    label->setObjectName(objectName);
    return label;
  }

  void setElidedText(QLabel *label, const QString &text) {
    static_cast<WbInspectorElidedLabel *>(label)->setFullText(text);
  }

  // "webots://projects/robots/gctronic/e-puck/protos/E-puck.proto" -> "projects/robots/gctronic/e-puck", and the same for the
  // local copy of that file in the Webots installation
  QString protoLocation(const QString &url) {
    QString location = url;
    const QString &webotsHomePath = WbStandardPaths::webotsHomePath();
    if (location.startsWith("webots://"))
      location.remove(0, 9);
    else if (location.startsWith(webotsHomePath))
      location.remove(0, webotsHomePath.size());
    const int lastSlash = location.lastIndexOf('/');
    if (lastSlash >= 0)
      location.truncate(lastSlash);
    if (location.endsWith("/protos"))
      location.chop(7);
    return location;
  }

  // "camera_fieldOfView" -> "camera_|field|Of|View" with zero-width spaces: a long field name wraps onto the next line at
  // its word boundaries instead of being elided
  QString breakableFieldName(const QString &name) {
    static const QChar zeroWidthSpace(0x200B);
    QString text;
    for (int i = 0; i < name.size(); ++i) {
      const QChar character = name.at(i);
      if (i > 0 && ((character.isUpper() && name.at(i - 1).isLower()) || (character.isDigit() && name.at(i - 1).isLetter())))
        text += zeroWidthSpace;
      text += character;
      if (character == '_' && i + 1 < name.size())
        text += zeroWidthSpace;
    }
    return text;
  }

  // the MF* fields whose items are values, edited in the inspector; the items of the MFNode fields stay in the scene tree
  bool isItemList(const WbField *field) {
    return field->isMultiple() && field->type() != WB_MF_NODE;
  }

  // free text, vectors and rotations fill the value column and shrink with it, the other controls keep their size on its
  // left, like a property grid
  bool isFillingEditor(const WbField *field) {
    const WbFieldType type = field->singleType();
    return !field->hasRestrictedValues() &&
           (type == WB_SF_STRING || type == WB_SF_VEC2F || type == WB_SF_VEC3F || type == WB_SF_ROTATION);
  }

  bool isPositionField(const WbField *field) {
    const QString &name = field->name();
    const WbFieldType type = field->type();
    return (type == WB_SF_VEC3F && (name == "translation" || name == "scale")) ||
           (type == WB_SF_ROTATION && name == "rotation");
  }
}  // namespace

WbNodeInspector::WbNodeInspector(QWidget *parent) :
  QWidget(parent),
  mNode(NULL),
  mHighlightedRow(-1),
  mLabelWidth(cMaximumLabelWidth),
  mRowsGeneration(0),
  mIsAwaitingRegeneration(false),
  mScrollValueBeforeRegeneration(0),
  mFocusedItemBeforeRegeneration(-1),
  mExternProtoEditor(NULL) {
  setObjectName("nodeInspector");

  mRefreshTimer.setSingleShot(true);
  mRefreshTimer.setInterval(0);
  connect(&mRefreshTimer, &QTimer::timeout, this, &WbNodeInspector::flushDirtyRows);
  connect(WbGuiRefreshOracle::instance(), &WbGuiRefreshOracle::canRefreshActivated, this, &WbNodeInspector::flushDirtyRows);

  WbTemplateManager *const templateManager = WbTemplateManager::instance();
  connect(templateManager, &WbTemplateManager::preNodeRegeneration, this, &WbNodeInspector::handlePreNodeRegeneration);
  connect(templateManager, &WbTemplateManager::postNodeRegeneration, this, &WbNodeInspector::handlePostNodeRegeneration);
  connect(templateManager, &WbTemplateManager::abortNodeRegeneration, this, &WbNodeInspector::handleAbortNodeRegeneration);

  QVBoxLayout *const mainLayout = new QVBoxLayout(this);
  mainLayout->setContentsMargins(0, 0, 0, 0);
  mainLayout->setSpacing(0);
  QWidget *const card = new QWidget(this);
  mainLayout->addWidget(card);
  card->setObjectName("fluentCard");
  card->setAttribute(Qt::WA_StyledBackground);
  QVBoxLayout *const cardLayout = new QVBoxLayout(card);
  cardLayout->setContentsMargins(0, 0, 0, 0);
  mPages = new QStackedWidget(card);
  cardLayout->addWidget(mPages);

  // empty state
  QLabel *const emptyLabel = new QLabel(tr("Select a node in the scene tree or the 3D view to see its fields."), mPages);
  emptyLabel->setObjectName("inspectorEmptyLabel");
  emptyLabel->setWordWrap(true);
  emptyLabel->setAlignment(Qt::AlignCenter);
  emptyLabel->setMargin(16);
  mPages->insertWidget(EMPTY_PAGE, emptyLabel);

  // node page: header, scrolled sections, footer
  QWidget *const nodePage = new QWidget(mPages);
  QVBoxLayout *const nodeLayout = new QVBoxLayout(nodePage);
  nodeLayout->setContentsMargins(0, 0, 0, 0);
  nodeLayout->setSpacing(0);
  mPages->insertWidget(NODE_PAGE, nodePage);

  QWidget *const header = new QWidget(nodePage);
  header->setObjectName("inspectorHeader");
  QVBoxLayout *const headerLayout = new QVBoxLayout(header);
  headerLayout->setContentsMargins(12, 10, 12, 8);
  headerLayout->setSpacing(2);
  mTitleLabel = createElidedLabel("inspectorTitle", Qt::ElideRight, header);
  mSubtitleLabel = createElidedLabel("inspectorSubtitle", Qt::ElideMiddle, header);
  headerLayout->addWidget(mTitleLabel);
  headerLayout->addWidget(mSubtitleLabel);
  nodeLayout->addWidget(header);

  mScrollArea = new QScrollArea(nodePage);
  mScrollArea->setObjectName("inspectorScrollArea");
  mScrollArea->setWidgetResizable(true);
  mScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  mScrollArea->setFrameShape(QFrame::NoFrame);
  nodeLayout->addWidget(mScrollArea, 1);

  QWidget *const body = new QWidget();
  body->setObjectName("inspectorBody");
  QVBoxLayout *const bodyLayout = new QVBoxLayout(body);
  bodyLayout->setContentsMargins(8, 0, 8, 8);
  bodyLayout->setSpacing(0);

  // DEF name, USE count, Print EXTERNPROTO, triangle count and resize handles
  mNodeEditor = new WbNodeEditor(body);
  mNodeEditor->layout()->setContentsMargins(0, 0, 0, 0);
  mNodeEditor->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
  connect(mNodeEditor, &WbNodeEditor::dictionaryUpdateRequested, this, &WbNodeInspector::dictionaryUpdateRequested);
  connect(mNodeEditor, &WbValueEditor::valueChanged, this, &WbNodeInspector::valueChanged);
  bodyLayout->addWidget(mNodeEditor);

  mUseNodeLabel = new QLabel(tr("This is a USE node: select its DEF node to edit its fields."), body);
  mUseNodeLabel->setObjectName("inspectorSummary");
  mUseNodeLabel->setWordWrap(true);
  mUseNodeLabel->setMargin(4);
  bodyLayout->addWidget(mUseNodeLabel);

  mPositionSection = createSection(tr("Position"), "Inspector/positionCollapsed");
  mFieldsSection = createSection(tr("Fields"), "Inspector/fieldsCollapsed");
  mLiveValuesSection = createSection(tr("Live values"), "Inspector/liveValuesCollapsed");

  // live values: position, velocity and mass viewers
  mPositionViewerLabel = new QLabel(tr("Position"), mLiveValuesSection.body);
  mPositionViewer = new WbPositionViewer(mLiveValuesSection.body);
  mVelocityViewerLabel = new QLabel(tr("Velocity"), mLiveValuesSection.body);
  mVelocityViewer = new WbVelocityViewer(mLiveValuesSection.body);
  mPhysicsViewerLabel = new QLabel(tr("Mass"), mLiveValuesSection.body);
  mPhysicsViewer = new WbPhysicsViewer(mLiveValuesSection.body);
  QLabel *const viewerLabels[] = {mPositionViewerLabel, mVelocityViewerLabel, mPhysicsViewerLabel};
  QWidget *const viewers[] = {mPositionViewer, mVelocityViewer, mPhysicsViewer};
  for (int i = 0; i < 3; ++i) {
    viewerLabels[i]->setObjectName("inspectorFieldLabel");
    // flat inside the inspector card rather than a card in a card, which also saves their margins in a narrow dock
    viewers[i]->setObjectName("inspectorViewer");
    viewers[i]->layout()->setContentsMargins(0, 0, 0, 0);
    // the values change while the simulation runs: long ones are clipped rather than widening the inspector
    viewers[i]->setSizePolicy(QSizePolicy::Ignored, viewers[i]->sizePolicy().verticalPolicy());
    mLiveValuesSection.bodyLayout->addWidget(viewerLabels[i]);
    mLiveValuesSection.bodyLayout->addWidget(viewers[i]);
  }

  for (Section *section : {&mPositionSection, &mFieldsSection, &mLiveValuesSection}) {
    bodyLayout->addWidget(section->widget);
    connect(section->header, &QToolButton::toggled, this, [this, section](bool checked) {
      setSectionExpanded(*section, checked);
      WbPreferences::instance()->setValue(section->preferenceKey, !checked);
    });
    setSectionExpanded(*section, !WbPreferences::instance()->value(section->preferenceKey, false).toBool());
  }

  bodyLayout->addStretch(1);
  mScrollArea->setWidget(body);
  mScrollArea->viewport()->installEventFilter(this);

  // footer: robot actions
  mFooter = new QWidget(nodePage);
  mFooter->setObjectName("inspectorFooter");
  QHBoxLayout *const footerLayout = new QHBoxLayout(mFooter);
  footerLayout->setContentsMargins(12, 8, 12, 10);
  footerLayout->setSpacing(6);
  mRobotWindowButton = new QPushButton(tr("Robot window"), mFooter);
  mControllerButton = new QPushButton(tr("Open controller"), mFooter);
  const WbAction::WbActionKind footerActions[] = {WbAction::SHOW_ROBOT_WINDOW, WbAction::EDIT_CONTROLLER};
  QPushButton *const footerButtons[] = {mRobotWindowButton, mControllerButton};
  for (int i = 0; i < 2; ++i) {
    QAction *const action = WbActionManager::instance()->action(footerActions[i]);
    QPushButton *const button = footerButtons[i];
    button->setToolTip(action->toolTip());
    button->setEnabled(action->isEnabled());
    connect(action, &QAction::enabledChanged, button, &QWidget::setEnabled);
    connect(button, &QPushButton::clicked, action, &QAction::trigger);
    footerLayout->addWidget(button);
  }
  footerLayout->addStretch(1);
  nodeLayout->addWidget(mFooter);

  // IMPORTABLE EXTERNPROTO page
  QWidget *const externProtoPage = new QWidget(mPages);
  QVBoxLayout *const externProtoLayout = new QVBoxLayout(externProtoPage);
  externProtoLayout->setContentsMargins(0, 0, 0, 0);
  externProtoLayout->setSpacing(0);
  QLabel *const externProtoTitle = new QLabel("IMPORTABLE EXTERNPROTO", externProtoPage);
  externProtoTitle->setObjectName("inspectorTitle");
  externProtoTitle->setContentsMargins(12, 10, 12, 8);
  externProtoLayout->addWidget(externProtoTitle);
  QScrollArea *const externProtoScrollArea = new QScrollArea(externProtoPage);
  externProtoScrollArea->setObjectName("inspectorScrollArea");
  externProtoScrollArea->setWidgetResizable(true);
  externProtoScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  externProtoScrollArea->setFrameShape(QFrame::NoFrame);
  mExternProtoEditor = new WbExternProtoEditor();
  mExternProtoEditor->setObjectName("inspectorBody");
  mExternProtoEditor->layout()->setContentsMargins(12, 0, 12, 8);
  externProtoScrollArea->setWidget(mExternProtoEditor);
  externProtoLayout->addWidget(externProtoScrollArea, 1);
  mPages->insertWidget(EXTERN_PROTO_PAGE, externProtoPage);
  connect(WbApplication::instance(), &WbApplication::worldLoadCompleted, this, [this]() {
    if (mPages->currentIndex() == EXTERN_PROTO_PAGE)
      mExternProtoEditor->updateContents();
  });

  mPages->setCurrentIndex(EMPTY_PAGE);
}

WbNodeInspector::~WbNodeInspector() {
}

WbNodeInspector::Section WbNodeInspector::createSection(const QString &title, const QString &preferenceKey) {
  Section section;
  section.preferenceKey = preferenceKey;
  section.widget = new QWidget();
  section.widget->setObjectName("inspectorSection");
  section.widget->setAttribute(Qt::WA_StyledBackground);
  QVBoxLayout *const layout = new QVBoxLayout(section.widget);
  layout->setContentsMargins(0, 6, 0, 6);
  layout->setSpacing(4);

  section.header = new QToolButton(section.widget);
  section.header->setObjectName("inspectorSectionHeader");
  section.header->setText(title);
  section.header->setCheckable(true);
  section.header->setAutoRaise(true);
  section.header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  section.header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  layout->addWidget(section.header);

  section.body = new QWidget(section.widget);
  section.bodyLayout = new QVBoxLayout(section.body);
  section.bodyLayout->setContentsMargins(0, 0, 0, 0);
  section.bodyLayout->setSpacing(2);
  layout->addWidget(section.body);
  return section;
}

void WbNodeInspector::setSectionExpanded(Section &section, bool isExpanded) {
  section.header->blockSignals(true);
  section.header->setChecked(isExpanded);
  section.header->blockSignals(false);
  section.header->setArrowType(isExpanded ? Qt::DownArrow : Qt::RightArrow);
  section.body->setVisible(isExpanded);
  if (&section == &mLiveValuesSection)
    updateLiveValuesSelection(isVisible());
}

WbValueEditor *WbNodeInspector::createEditor(const WbField *field, QWidget *parent) {
  // one per single type, also for the items of the MF* fields
  switch (field->singleType()) {
    case WB_SF_BOOL:
      return new WbBoolEditor(parent);
    case WB_SF_STRING: {
      WbExtendedStringEditor *const editor = new WbExtendedStringEditor(parent);
      connect(editor, &WbExtendedStringEditor::editRequested, this, &WbNodeInspector::editRequested);
      return editor;
    }
    case WB_SF_INT32:
      return new WbIntEditor(parent);
    case WB_SF_FLOAT:
      return new WbDoubleEditor(parent);
    case WB_SF_VEC2F: {
      WbVector2Editor *const editor = new WbVector2Editor(parent);
      editor->setCompactLayout();
      return editor;
    }
    case WB_SF_VEC3F: {
      WbVector3Editor *const editor = new WbVector3Editor(parent);
      editor->setCompactLayout();
      return editor;
    }
    case WB_SF_ROTATION: {
      WbRotationEditor *const editor = new WbRotationEditor(parent);
      editor->setCompactLayout();
      return editor;
    }
    case WB_SF_COLOR:
      return new WbColorEditor(parent);
    default:
      assert(false);
      return NULL;
  }
}

void WbNodeInspector::createRow(WbField *field, Section &section) {
  const int index = static_cast<int>(mRows.size());
  const int generation = mRowsGeneration;

  Row row;
  row.field = field;
  row.nameLabel = NULL;
  row.editor = NULL;
  row.summary = NULL;
  row.isDirty = false;
  row.itemsToggle = NULL;
  row.addItemButton = NULL;
  row.itemsWidget = NULL;
  row.moreItemsButton = NULL;
  row.itemCount = 0;
  row.shownItemCount = cItemPageSize;
  row.isFixedRowCount = WbTreeItem::isFixedRowsField(field);
  row.widget = new QWidget(section.body);
  row.widget->setObjectName("inspectorRow");
  row.widget->setAttribute(Qt::WA_StyledBackground);
  QHBoxLayout *const layout = new QHBoxLayout(row.widget);
  layout->setContentsMargins(4, 2, 4, 2);
  layout->setSpacing(8);

  // a long name wraps onto a second line rather than being elided
  QLabel *const nameLabel = new QLabel(breakableFieldName(field->name()), row.widget);
  nameLabel->setObjectName("inspectorFieldLabel");
  nameLabel->setTextFormat(Qt::PlainText);
  nameLabel->setWordWrap(true);
  nameLabel->setFixedWidth(mLabelWidth);
  nameLabel->setMinimumHeight(24);
  nameLabel->setToolTip(QString("%1 (%2)").arg(field->name(), field->value()->shortTypeName()));
  layout->addWidget(nameLabel, 0, Qt::AlignTop);
  row.nameLabel = nameLabel;

  if (field->isSingle() && field->type() != WB_SF_NODE) {
    // edited in place
    row.editor = createEditor(field, row.widget);
    if (isFillingEditor(field))
      layout->addWidget(row.editor, 1);
    else {
      layout->addWidget(row.editor);
      layout->addStretch(1);
    }
    row.editor->edit(mNode, field, -1);
    prepareEditor(row.editor, index, generation);
  } else if (isItemList(field))
    createItemList(row, index, layout);
  else {
    // SFNode and MFNode fields keep being edited in the scene tree
    row.summary = createElidedLabel("inspectorSummary", Qt::ElideRight, row.widget);
    layout->addWidget(row.summary, 1);
    QPushButton *const selectButton = new QPushButton(tr("Show in tree"), row.widget);
    selectButton->setObjectName("inspectorSelectButton");
    selectButton->setToolTip(tr("Select this field in the scene tree to edit it."));
    connect(selectButton, &QPushButton::clicked, this, [this, index, generation]() {
      if (generation == mRowsGeneration && index < static_cast<int>(mRows.size()) && mRows[index].field)
        emit selectFieldInTreeRequested(mRows[index].field);
    });
    layout->addWidget(selectButton, 0, Qt::AlignTop);
  }

  if (!row.summary) {
    // right-clicking the name or around the editor offers to reset the field, whose row is hidden in the scene tree
    row.widget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(row.widget, &QWidget::customContextMenuRequested, this, [this, index, generation](const QPoint &position) {
      if (generation != mRowsGeneration || index >= static_cast<int>(mRows.size()) || !mRows[index].field)
        return;
      WbField *const field = mRows[index].field;
      const QAction *const resetValueAction = WbActionManager::instance()->action(WbAction::RESET_VALUE);
      QMenu menu(this);
      QAction *const resetAction = menu.addAction(resetValueAction->icon(), resetValueAction->text());
      resetAction->setEnabled(!field->isDefault());
      // the menu runs an event loop in which the rows can be rebuilt
      if (menu.exec(mRows[index].widget->mapToGlobal(position)) == resetAction && generation == mRowsGeneration &&
          mRows[index].field == field)
        emit fieldResetRequested(field);
    });
  }

  section.bodyLayout->addWidget(row.widget);
  row.widget->show();  // now rather than on the next event loop pass, so that the first layout includes it
  mRows.push_back(row);
  mRowIndices.insert(field, index);
  if (!row.editor)
    refreshRow(index);

  // refresh the row when the value changes from the simulation, a supervisor, undo or another editor
  const auto markDirty = [this, index]() { markRowDirty(index); };
  mConnections << connect(field, &WbField::valueChanged, this, markDirty);
  mConnections << connect(field, &WbField::valueChangedByOde, this, markDirty);
  mConnections << connect(field, &WbField::valueChangedByWebots, this, markDirty);
}

void WbNodeInspector::prepareEditor(WbValueEditor *editor, int index, int generation) {
  editor->layout()->setContentsMargins(0, 0, 0, 0);
  connect(editor, &WbValueEditor::valueChanged, this, &WbNodeInspector::valueChanged);
  connect(editor, &WbValueEditor::valueInvalidated, this, [this, index, generation]() {
    // the value was deleted: the row can no longer be refreshed
    if (generation == mRowsGeneration && index < static_cast<int>(mRows.size()))
      mRows[index].field = NULL;
  });
  // the wheel scrolls the inspector unless the spin box or combo box has the focus
  for (QWidget *widget : editor->findChildren<QWidget *>()) {
    if (qobject_cast<QAbstractSpinBox *>(widget) || qobject_cast<QComboBox *>(widget)) {
      widget->setFocusPolicy(Qt::StrongFocus);
      widget->installEventFilter(this);
    }
  }
}

// value column of an MF* field: "3 items" toggling the list of its items, and a button adding an item at the end
void WbNodeInspector::createItemList(Row &row, int index, QHBoxLayout *layout) {
  const int generation = mRowsGeneration;
  QWidget *const column = new QWidget(row.widget);
  QVBoxLayout *const columnLayout = new QVBoxLayout(column);
  columnLayout->setContentsMargins(0, 0, 0, 0);
  columnLayout->setSpacing(2);

  QHBoxLayout *const headerLayout = new QHBoxLayout();
  headerLayout->setContentsMargins(0, 0, 0, 0);
  headerLayout->setSpacing(4);
  row.itemsToggle = new QToolButton(column);
  row.itemsToggle->setObjectName("inspectorItemsToggle");
  row.itemsToggle->setCheckable(true);
  row.itemsToggle->setAutoRaise(true);
  row.itemsToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  row.itemsToggle->setArrowType(Qt::RightArrow);
  row.itemsToggle->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  row.itemsToggle->setToolTip(tr("Show or hide the items of this field."));
  connect(row.itemsToggle, &QToolButton::toggled, this, [this, index, generation](bool checked) {
    if (generation == mRowsGeneration && index < static_cast<int>(mRows.size()))
      setItemsExpanded(index, checked);
  });
  headerLayout->addWidget(row.itemsToggle, 1);
  row.addItemButton = new QToolButton(column);
  row.addItemButton->setObjectName("inspectorItemButton");
  row.addItemButton->setText("+");
  row.addItemButton->setToolTip(tr("Add an item at the end of this field."));
  connect(row.addItemButton, &QToolButton::clicked, this, [this, index, generation]() {
    if (generation != mRowsGeneration || index >= static_cast<int>(mRows.size()) || !mRows[index].field)
      return;
    // the button doesn't take the focus: apply what is typed in the other rows before they are refreshed
    applyChanges();
    // cppcheck-suppress knownConditionTrueFalse ; applyChanges() can regenerate the node, which increments mRowsGeneration
    if (generation != mRowsGeneration || !mRows[index].field)
      return;
    WbField *const field = mRows[index].field;
    setItemsExpanded(index, true);
    // the new item gets an editor: show the page holding it
    const int size = static_cast<WbMultipleValue *>(field->value())->size();
    mRows[index].shownItemCount = qMax(mRows[index].shownItemCount, size + 1);
    emit itemInsertionRequested(field, size);
  });
  headerLayout->addWidget(row.addItemButton);
  columnLayout->addLayout(headerLayout);

  row.itemsWidget = new QWidget(column);
  QVBoxLayout *const itemsLayout = new QVBoxLayout(row.itemsWidget);
  itemsLayout->setContentsMargins(0, 0, 0, 0);
  itemsLayout->setSpacing(2);
  row.itemsWidget->hide();
  columnLayout->addWidget(row.itemsWidget);

  row.moreItemsButton = new QPushButton(column);
  row.moreItemsButton->setObjectName("inspectorSelectButton");
  row.moreItemsButton->hide();
  connect(row.moreItemsButton, &QPushButton::clicked, this, [this, index, generation]() {
    if (generation != mRowsGeneration || index >= static_cast<int>(mRows.size()))
      return;
    mRows[index].shownItemCount += cItemPageSize;
    rebuildItems(index);
  });
  columnLayout->addWidget(row.moreItemsButton, 0, Qt::AlignLeft);

  layout->addWidget(column, 1);
}

void WbNodeInspector::setItemsExpanded(int index, bool isExpanded) {
  Row &row = mRows[index];
  row.itemsToggle->blockSignals(true);
  row.itemsToggle->setChecked(isExpanded);
  row.itemsToggle->blockSignals(false);
  row.itemsToggle->setArrowType(isExpanded ? Qt::DownArrow : Qt::RightArrow);
  if (isExpanded == row.itemsWidget->isVisibleTo(row.widget))
    return;

  row.itemsWidget->setVisible(isExpanded);
  rebuildItems(index);
}

// the items are bound by index: their editors are rebuilt each time the size of the field changes
void WbNodeInspector::rebuildItems(int index) {
  Row &row = mRows[index];
  // the item being edited keeps the keyboard focus through the rebuild, so that Ctrl+Z keeps working after a removal
  int focusedItem = -1;
  const QWidget *const focusWidget = QApplication::focusWidget();
  for (int item = 0; focusWidget && focusedItem < 0 && item < row.itemWidgets.size(); ++item) {
    if (row.itemWidgets[item]->isAncestorOf(focusWidget))
      focusedItem = item;
  }
  stopEditingItems(row);
  for (QWidget *widget : row.itemWidgets) {
    // an editor can be in the middle of its apply(), or the button of the item emitting its signal: delete it later
    widget->hide();
    widget->deleteLater();
  }
  row.itemWidgets.clear();
  row.itemEditors.clear();
  if (mHighlightedItem && mHighlightedItem->isHidden())
    mHighlightedItem = NULL;

  const bool isExpanded = row.itemsWidget->isVisibleTo(row.widget);
  row.itemCount = row.field ? static_cast<WbMultipleValue *>(row.field->value())->size() : 0;
  const int shownItemCount = isExpanded ? qMin(row.itemCount, row.shownItemCount) : 0;
  for (int item = 0; item < shownItemCount; ++item)
    createItem(index, item);

  const int hiddenItemCount = isExpanded ? row.itemCount - shownItemCount : 0;
  if (hiddenItemCount > 0)
    row.moreItemsButton->setText(tr("Show %n more item(s)", "", qMin(hiddenItemCount, cItemPageSize)));
  row.moreItemsButton->setVisible(hiddenItemCount > 0);

  if (focusedItem >= 0) {
    if (row.itemEditors.isEmpty())
      row.itemsToggle->setFocus();
    else
      row.itemEditors[qMin(focusedItem, row.itemEditors.size() - 1)]->takeKeyboardFocus();
  }
}

void WbNodeInspector::createItem(int index, int item) {
  Row &row = mRows[index];
  WbField *const field = row.field;
  QWidget *const itemWidget = new QWidget(row.itemsWidget);
  itemWidget->setObjectName("inspectorItem");
  itemWidget->setAttribute(Qt::WA_StyledBackground);
  QHBoxLayout *const layout = new QHBoxLayout(itemWidget);
  layout->setContentsMargins(2, 1, 0, 1);
  layout->setSpacing(4);

  // the item number, as the field editor numbered them, in a column wide enough for the largest one
  QLabel *const numberLabel = new QLabel(QString::number(item + 1), itemWidget);
  numberLabel->setObjectName("inspectorItemNumber");
  numberLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
  numberLabel->setFixedWidth(numberLabel->fontMetrics().horizontalAdvance(QString::number(row.itemCount)) + 2);
  layout->addWidget(numberLabel);

  WbValueEditor *const editor = createEditor(field, itemWidget);
  if (isFillingEditor(field))
    layout->addWidget(editor, 1);
  else {
    layout->addWidget(editor);
    layout->addStretch(1);
  }
  editor->edit(mNode, field, item);
  prepareEditor(editor, index, mRowsGeneration);

  if (!row.isFixedRowCount) {
    QToolButton *const removeButton = new QToolButton(itemWidget);
    removeButton->setObjectName("inspectorItemButton");
    removeButton->setText(QString(QChar(0x2212)));  // minus sign
    removeButton->setToolTip(tr("Remove this item."));
    const int generation = mRowsGeneration;
    connect(removeButton, &QToolButton::clicked, this, [this, index, item, generation]() {
      if (generation != mRowsGeneration || index >= static_cast<int>(mRows.size()) || !mRows[index].field)
        return;
      // the button doesn't take the focus: apply what is typed in the other rows before they are refreshed
      applyChanges();
      // cppcheck-suppress knownConditionTrueFalse ; applyChanges() can regenerate the node, which increments mRowsGeneration
      if (generation != mRowsGeneration || !mRows[index].field)
        return;
      // the editors of the following items would read past the end of the field before being rebuilt
      stopEditingItems(mRows[index]);
      emit itemRemovalRequested(mRows[index].field, item);
      // rebuild them now if the removal was refused or the refresh of the row is postponed
      if (generation == mRowsGeneration && mRows[index].itemCount < 0)
        rebuildItems(index);
    });
    layout->addWidget(removeButton, 0, Qt::AlignTop);
  }

  row.itemsWidget->layout()->addWidget(itemWidget);
  itemWidget->show();
  row.itemWidgets.append(itemWidget);
  row.itemEditors.append(editor);
}

void WbNodeInspector::stopEditingItems(Row &row) {
  for (WbValueEditor *editor : row.itemEditors)
    editor->stopEditing();
  // the stopped editors no longer match the field: the next refresh of the row rebuilds them
  row.itemCount = -1;
}

void WbNodeInspector::showExternProto() {
  showNode(NULL);
  mExternProtoEditor->updateContents();
  mPages->setCurrentIndex(EXTERN_PROTO_PAGE);
}

void WbNodeInspector::showNode(WbNode *node) {
  if (node == mNode) {
    if (mNode)
      updateValues();
    else if (mPages->currentIndex() != EXTERN_PROTO_PAGE)
      // the IMPORTABLE EXTERNPROTO list is shown while nothing is selected: keep it
      mPages->setCurrentIndex(EMPTY_PAGE);
    return;
  }

  // apply the pending edit before switching, which can regenerate or delete nodes
  const QPointer<WbNode> nextNode(node);
  applyChanges();
  node = nextNode.data();

  clearRows(true);
  mNode = node;
  if (!mNode) {
    mPages->setCurrentIndex(EMPTY_PAGE);
    return;
  }

  setUpdatesEnabled(false);
  mConnections << connect(mNode, &WbNode::isBeingDestroyed, this, &WbNodeInspector::handleNodeBeingDestroyed);
  mConnections << connect(mNode, &WbNode::defUseNameChanged, this, &WbNodeInspector::updateHeader);
  updateHeader();

  const bool hasFields = !mNode->isUseNode() || !WbNodeUtilities::isAValidUseableNode(mNode);
  mUseNodeLabel->setVisible(!hasFields);
  if (hasFields) {
    const QList<WbField *> &fields = mNode->fieldsOrParameters();
    mRows.reserve(fields.size());
    for (WbField *field : fields) {
      // fields hidden from the scene tree stay hidden
      if (!field->isHidden())
        createRow(field, isPositionField(field) ? mPositionSection : mFieldsSection);
    }
  }
  bool hasPositionRows = false;
  bool hasOtherRows = false;
  for (const Row &row : mRows) {
    if (row.widget->parentWidget() == mPositionSection.body)
      hasPositionRows = true;
    else
      hasOtherRows = true;
  }
  mPositionSection.widget->setVisible(hasPositionRows);
  mFieldsSection.widget->setVisible(hasOtherRows);

  // the DEF editor edits the field holding the node: rebind it when the index of the node in that field changes
  bindNodeEditor();
  WbField *const parentField = mNode->parentField();
  if (parentField && parentField->type() == WB_MF_NODE)
    mConnections << connect(parentField, &WbField::valueChanged, this, [this]() {
      unbindNodeEditor();
      bindNodeEditor();
    });

  showLiveValues();

  mFooter->setVisible(WbNodeUtilities::isRobotTypeName(mNode->nodeModelName()));

  mScrollArea->verticalScrollBar()->setValue(0);
  mPages->setCurrentIndex(NODE_PAGE);
  setUpdatesEnabled(true);
}

void WbNodeInspector::discardPendingEdits(const WbField *field) {
  const auto it = mRowIndices.constFind(field);
  if (it == mRowIndices.constEnd())
    return;

  Row &row = mRows[it.value()];
  if (!row.field)
    return;
  if (row.editor)
    row.editor->edit(true);
  else if (row.itemCount >= 0) {
    // otherwise the item editors are stopped and ignore their input until they are rebuilt
    for (WbValueEditor *editor : row.itemEditors)
      editor->edit(true);
  }
}

void WbNodeInspector::focusField(WbField *field, int item) {
  const auto it = mRowIndices.constFind(field);
  if (it == mRowIndices.constEnd())
    return;

  const int index = it.value();
  Row &row = mRows[index];
  Section &section = row.widget->parentWidget() == mPositionSection.body ? mPositionSection : mFieldsSection;
  if (section.body->isHidden())
    section.header->setChecked(true);  // expands and remembers it
  if (row.itemsToggle) {
    // the field or one of its items is selected to be edited: list its items, up to that one
    if (item >= row.shownItemCount) {
      row.shownItemCount = (item / cItemPageSize + 1) * cItemPageSize;
      if (row.itemsWidget->isVisibleTo(row.widget))
        rebuildItems(index);
    }
    setItemsExpanded(index, true);
  }
  setHighlightedRow(index, item);

  // the rows may have just been created: scroll once their geometry is known
  const int generation = mRowsGeneration;
  QTimer::singleShot(0, this, [this, index, generation]() {
    if (generation != mRowsGeneration || index >= static_cast<int>(mRows.size()))
      return;
    // vertically only: rows can be wider than a narrow inspector, keep the field names in view
    const QWidget *const target = mHighlightedItem ? mHighlightedItem.data() : mRows[index].widget;
    const int center = target->mapTo(mScrollArea->widget(), QPoint(0, target->height() / 2)).y();
    mScrollArea->ensureVisible(0, center, 0, target->height() / 2 + 24);
  });
}

void WbNodeInspector::updateValues() {
  if (!mNode)
    return;

  const int generation = mRowsGeneration;
  for (int i = 0; i < static_cast<int>(mRows.size()) && generation == mRowsGeneration; ++i)
    refreshRow(i);
  if (generation != mRowsGeneration)
    return;
  mDirtyRows.clear();
  updateHeader();
  if (mNodeEditorValue)
    mNodeEditor->edit(false);
  const bool hasPhysics = mPhysicsViewer->update();
  mPhysicsViewerLabel->setVisible(hasPhysics);
  mPhysicsViewer->setVisible(hasPhysics);
}

void WbNodeInspector::applyChanges() {
  if (!mNode)
    return;

  // an applied value can regenerate the node and clear the rows: stop as soon as they change
  const int generation = mRowsGeneration;
  // cppcheck-suppress knownConditionTrueFalse ; applyIfNeeded() can clear the rows, which increments mRowsGeneration
  for (int i = 0; i < static_cast<int>(mRows.size()) && generation == mRowsGeneration; ++i) {
    if (mRows[i].editor && mRows[i].field)
      mRows[i].editor->applyIfNeeded();
    // applying an item can rebuild the item editors: those it replaces are stopped and apply nothing
    const QList<WbValueEditor *> itemEditors = mRows[i].itemEditors;
    // cppcheck-suppress knownConditionTrueFalse
    for (int j = 0; j < itemEditors.size() && generation == mRowsGeneration && mRows[i].field; ++j)
      itemEditors[j]->applyIfNeeded();
  }
  // cppcheck-suppress knownConditionTrueFalse
  if (generation == mRowsGeneration && mNodeEditorValue)
    mNodeEditor->apply();
}

void WbNodeInspector::clearRows(bool isNodeAlive) {
  ++mRowsGeneration;
  for (const QMetaObject::Connection &connection : mConnections)
    disconnect(connection);
  mConnections.clear();

  unbindNodeEditor();
  if (isNodeAlive)
    clearLiveValues();
  // otherwise the derived parts of the node are already destroyed: the viewers clean themselves on its destroyed() signal

  for (Row &row : mRows) {
    if (row.editor)
      row.editor->stopEditing();
    stopEditingItems(row);
    // an editor can be in the middle of its apply() when the node is regenerated: delete it later
    row.widget->hide();
    row.widget->deleteLater();
  }
  mRows.clear();
  mRowIndices.clear();
  mDirtyRows.clear();
  mHighlightedRow = -1;
  mHighlightedItem = NULL;
}

void WbNodeInspector::refreshRow(int index) {
  Row &row = mRows[index];
  row.isDirty = false;
  if (!row.field)
    return;

  if (row.editor) {
    row.editor->edit(true);
    return;
  }

  const WbValue *const value = row.field->value();
  if (row.field->type() == WB_SF_NODE) {
    const WbNode *const node = static_cast<const WbSFNode *>(value)->value();
    setElidedText(row.summary, node ? node->fullName() : tr("empty"));
    return;
  }

  const int size = static_cast<const WbMultipleValue *>(value)->size();
  const QString summary = size == 0 ? tr("empty") : tr("%n item(s)", "", size);
  if (row.summary) {
    setElidedText(row.summary, summary);
    return;
  }

  row.itemsToggle->setText(summary);
  // fixed rows: an inertiaMatrix or centerOfMass can only be inserted when it is empty, as in the scene tree
  row.addItemButton->setVisible(!row.isFixedRowCount || size == 0);
  if (size != row.itemCount)
    rebuildItems(index);
  else {
    for (WbValueEditor *editor : row.itemEditors)
      editor->edit(true);
  }
}

void WbNodeInspector::markRowDirty(int index) {
  if (index >= static_cast<int>(mRows.size()) || !mRows[index].field)
    return;

  // an item was inserted or removed: the item editors are bound by index and would edit a wrong item, rebuild them now; while
  // the simulation runs they are stopped instead, ignoring their input until the throttled refresh of the row rebuilds them
  Row &row = mRows[index];
  if (!row.itemEditors.isEmpty() && static_cast<WbMultipleValue *>(row.field->value())->size() != row.itemCount) {
    if (WbGuiRefreshOracle::instance()->canRefreshNow())
      rebuildItems(index);
    else
      stopEditingItems(row);
  }
  if (row.isDirty)
    return;

  mRows[index].isDirty = true;
  mDirtyRows.append(index);
  if (!mRefreshTimer.isActive())
    mRefreshTimer.start();
}

void WbNodeInspector::flushDirtyRows() {
  // while the simulation runs, rows refresh at the rate of WbGuiRefreshOracle, like the scene tree
  if (mDirtyRows.isEmpty() || !isVisible() || !WbGuiRefreshOracle::instance()->canRefreshNow())
    return;

  const QList<int> dirtyRows = mDirtyRows;
  mDirtyRows.clear();
  const int generation = mRowsGeneration;
  for (int i = 0; i < dirtyRows.size() && generation == mRowsGeneration; ++i) {
    const int index = dirtyRows[i];
    if (index < static_cast<int>(mRows.size()) && mRows[index].isDirty)
      refreshRow(index);
  }
  if (generation == mRowsGeneration)
    updateHeader();  // the name field may have changed
}

void WbNodeInspector::updateHeader() {
  if (!mNode)
    return;

  setElidedText(mTitleLabel, mNode->usefulName());
  if (mNode->isProtoInstance()) {
    const QString &url = mNode->proto()->url();
    setElidedText(mSubtitleLabel, tr("%1 · PROTO from %2").arg(mNode->nodeModelName(), protoLocation(url)));
    mSubtitleLabel->setToolTip(url);
  } else {
    setElidedText(mSubtitleLabel, mNode->nodeModelName());
    mSubtitleLabel->setToolTip(QString());
  }
}

void WbNodeInspector::bindNodeEditor() {
  int index = -1;
  WbField *const parentField = mNode->parentFieldAndIndex(index);
  if (!parentField) {
    mNodeEditor->hide();
    return;
  }

  // as the scene tree: an SFNode is edited through its field item, an MFNode item through its row
  if (parentField->type() == WB_SF_NODE)
    index = -1;
  mNodeEditorValue = parentField->value();
  mNodeEditor->WbValueEditor::edit(mNode->parentNode(), parentField, index);
  mNodeEditor->show();
}

void WbNodeInspector::unbindNodeEditor() {
  if (!mNodeEditorValue)
    return;

  disconnect(mNodeEditorValue, &WbValue::destroyed, mNodeEditor, &WbValueEditor::cleanValue);
  mNodeEditorValue = NULL;
  mNodeEditor->stopEditing();
  mNodeEditor->cleanValue();
}

void WbNodeInspector::showLiveValues() {
  // a pose shows its position, a solid its velocity and mass
  const WbBaseNode *const baseNode = dynamic_cast<WbBaseNode *>(mNode);
  WbBaseNode *const node = baseNode ? baseNode->getFirstFinalizedProtoInstance() : NULL;
  WbPose *const pose = dynamic_cast<WbPose *>(node);
  WbSolid *const solid = dynamic_cast<WbSolid *>(node);

  mPositionViewer->show(pose);
  mVelocityViewer->show(solid);
  mPhysicsViewer->show(solid);
  updateLiveValuesSelection(isVisible());

  mPositionViewerLabel->setVisible(pose);
  mPositionViewer->setVisible(pose);
  mVelocityViewerLabel->setVisible(solid);
  mVelocityViewer->setVisible(solid);
  const bool hasPhysics = mPhysicsViewer->update();
  mPhysicsViewerLabel->setVisible(hasPhysics);
  mPhysicsViewer->setVisible(hasPhysics);
  mLiveValuesSection.widget->setVisible(pose || solid);
}

void WbNodeInspector::updateLiveValuesSelection(bool isShown) {
  // the viewers only compute their values while they are seen
  const bool isActive = mNode && isShown && !mLiveValuesSection.body->isHidden();
  mPositionViewer->setSelected(isActive);
  mVelocityViewer->setSelected(isActive);
  mPhysicsViewer->setSelected(isActive);
}

void WbNodeInspector::clearLiveValues() {
  mPositionViewer->setSelected(false);
  mVelocityViewer->setSelected(false);
  mPhysicsViewer->setSelected(false);
  mPositionViewer->stopUpdating();
  mVelocityViewer->stopUpdating();
  mPhysicsViewer->stopUpdating();
  mPositionViewer->clean();
  mVelocityViewer->clean();
  mPhysicsViewer->clean();
}

void WbNodeInspector::setHighlightedRow(int index, int item) {
  QWidget *widgets[4] = {NULL, NULL, NULL, NULL};
  if (mHighlightedRow >= 0 && mHighlightedRow < static_cast<int>(mRows.size())) {
    widgets[0] = mRows[mHighlightedRow].widget;
    widgets[0]->setProperty("highlighted", false);
  }
  if (mHighlightedItem) {
    widgets[1] = mHighlightedItem;
    widgets[1]->setProperty("highlighted", false);
  }
  mHighlightedRow = index;
  widgets[2] = mRows[index].widget;
  widgets[2]->setProperty("highlighted", true);
  mHighlightedItem = item >= 0 && item < mRows[index].itemWidgets.size() ? mRows[index].itemWidgets[item] : NULL;
  if (mHighlightedItem) {
    widgets[3] = mHighlightedItem;
    widgets[3]->setProperty("highlighted", true);
  }
  for (QWidget *widget : widgets) {
    if (widget) {
      widget->style()->unpolish(widget);
      widget->style()->polish(widget);
    }
  }
}

void WbNodeInspector::updateLabelWidth() {
  const int labelWidth = qBound(cMinimumLabelWidth, mScrollArea->viewport()->width() * 28 / 100, cMaximumLabelWidth);
  if (labelWidth == mLabelWidth)
    return;

  mLabelWidth = labelWidth;
  for (const Row &row : mRows)
    row.nameLabel->setFixedWidth(mLabelWidth);
}

bool WbNodeInspector::eventFilter(QObject *watched, QEvent *event) {
  if (watched == mScrollArea->viewport()) {
    if (event->type() == QEvent::Resize)
      updateLabelWidth();
    return false;
  }

  if (event->type() == QEvent::Wheel) {
    const QWidget *const widget = qobject_cast<QWidget *>(watched);
    if (widget && !widget->hasFocus()) {
      // ignored wheel events propagate to the parents up to the scroll area
      event->ignore();
      return true;
    }
  }
  return QWidget::eventFilter(watched, event);
}

// the value editors undo and redo the world edits themselves; Ctrl+Z and Ctrl+Shift+Z pressed on the other widgets of the
// inspector, such as the item buttons, propagate up to here and do the same
bool WbNodeInspector::event(QEvent *event) {
  if (event->type() == QEvent::ShortcutOverride) {
    const QKeyEvent *const keyEvent = static_cast<QKeyEvent *>(event);
    if (keyEvent->matches(QKeySequence::Undo) || keyEvent->matches(QKeySequence::Redo)) {
      event->accept();
      return true;
    }
  }
  return QWidget::event(event);
}

void WbNodeInspector::keyPressEvent(QKeyEvent *event) {
  if (event->matches(QKeySequence::Undo))
    WbUndoStack::instance()->undo();
  else if (event->matches(QKeySequence::Redo))
    WbUndoStack::instance()->redo();
  else
    QWidget::keyPressEvent(event);
}

void WbNodeInspector::showEvent(QShowEvent *event) {
  QWidget::showEvent(event);
  updateLiveValuesSelection(true);
  flushDirtyRows();
}

void WbNodeInspector::hideEvent(QHideEvent *event) {
  QWidget::hideEvent(event);
  updateLiveValuesSelection(false);
}

void WbNodeInspector::handleNodeBeingDestroyed() {
  // emitted at the start of ~WbNode: the fields still exist but the derived parts of the node are gone
  clearRows(false);
  mNode = NULL;
  if (!mIsAwaitingRegeneration)
    mPages->setCurrentIndex(EMPTY_PAGE);
}

void WbNodeInspector::handlePreNodeRegeneration(WbNode *node, bool nested) {
  if (nested || !mNode || node != mNode)
    return;

  // the shown PROTO instance is about to be replaced by a regenerated one: show the new one in the same state
  mIsAwaitingRegeneration = true;
  mScrollValueBeforeRegeneration = mScrollArea->verticalScrollBar()->value();
  mExpandedItemListsBeforeRegeneration.clear();
  mFocusedFieldBeforeRegeneration.clear();
  mFocusedItemBeforeRegeneration = -1;
  const QWidget *const focusWidget = QApplication::focusWidget();
  for (const Row &row : mRows) {
    if (!row.field)
      continue;
    if (row.itemsWidget && row.itemsWidget->isVisibleTo(row.widget))
      mExpandedItemListsBeforeRegeneration.insert(row.field->name(), row.shownItemCount);
    if (focusWidget && row.widget->isAncestorOf(focusWidget)) {
      mFocusedFieldBeforeRegeneration = row.field->name();
      for (int item = 0; item < row.itemWidgets.size(); ++item) {
        if (row.itemWidgets[item]->isAncestorOf(focusWidget))
          mFocusedItemBeforeRegeneration = item;
      }
    }
  }
}

void WbNodeInspector::handlePostNodeRegeneration(WbNode *node) {
  if (!mIsAwaitingRegeneration)
    return;

  mIsAwaitingRegeneration = false;
  // the scene tree shows the regenerated node when it restores its selection, unless it skipped the update
  if (!mNode)
    showNode(node);
  if (mNode == node)
    restoreStateAfterRegeneration();
}

void WbNodeInspector::restoreStateAfterRegeneration() {
  // the regenerated node may have been shown while it was inserted, before it was finalized
  showLiveValues();

  for (int i = 0; i < static_cast<int>(mRows.size()); ++i) {
    Row &row = mRows[i];
    if (!row.itemsToggle || !row.field)
      continue;
    const auto expandedList = mExpandedItemListsBeforeRegeneration.constFind(row.field->name());
    if (expandedList != mExpandedItemListsBeforeRegeneration.constEnd()) {
      row.shownItemCount = expandedList.value();
      setItemsExpanded(i, true);
    }
  }

  // once the rows are laid out and after the scene tree gave the focus back to the editor it had, which is now deleted:
  // focus the editor of the same field, then scroll as before, as focusing can scroll
  const QString focusedField = mFocusedFieldBeforeRegeneration;
  const int focusedItem = mFocusedItemBeforeRegeneration;
  const int scrollValue = mScrollValueBeforeRegeneration;
  const int generation = mRowsGeneration;
  QTimer::singleShot(0, this, [this, focusedField, focusedItem, scrollValue, generation]() {
    if (generation != mRowsGeneration)
      return;
    for (const Row &row : mRows) {
      if (focusedField.isEmpty() || !row.field || row.field->name() != focusedField)
        continue;
      if (row.editor)
        row.editor->takeKeyboardFocus();
      else if (focusedItem >= 0 && !row.itemEditors.isEmpty())
        row.itemEditors[qMin(focusedItem, row.itemEditors.size() - 1)]->takeKeyboardFocus();
      else if (row.itemsToggle)
        row.itemsToggle->setFocus();
      break;
    }
    mScrollArea->verticalScrollBar()->setValue(scrollValue);
  });
}

void WbNodeInspector::handleAbortNodeRegeneration() {
  // the node stays as it is
  mIsAwaitingRegeneration = false;
}
