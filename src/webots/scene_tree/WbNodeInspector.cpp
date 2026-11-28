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
#include "WbBaseNode.hpp"
#include "WbBoolEditor.hpp"
#include "WbColorEditor.hpp"
#include "WbDoubleEditor.hpp"
#include "WbExtendedStringEditor.hpp"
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
#include "WbValue.hpp"
#include "WbVector2Editor.hpp"
#include "WbVector3Editor.hpp"
#include "WbVelocityViewer.hpp"

#include <QtCore/QEvent>
#include <QtGui/QAction>
#include <QtWidgets/QAbstractSpinBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLayout>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QStyle>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <cassert>

namespace {
  enum Page { EMPTY_PAGE = 0, NODE_PAGE };

  // width of the field name column: as in the mockup, narrower in a narrow inspector
  const int cMaximumLabelWidth = 96;
  const int cMinimumLabelWidth = 56;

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
  mScrollValueBeforeRegeneration(0) {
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

  // DEF name, USE count, Print EXTERNPROTO, triangle count and resize handles, as in the "Node" tab of WbNodePane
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

  // live values: the viewers of the WbNodePane tabs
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

void WbNodeInspector::setSectionExpanded(Section &section, bool expanded) {
  section.header->blockSignals(true);
  section.header->setChecked(expanded);
  section.header->blockSignals(false);
  section.header->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
  section.body->setVisible(expanded);
  if (&section == &mLiveValuesSection)
    updateLiveValuesSelection(isVisible());
}

WbValueEditor *WbNodeInspector::createEditor(const WbField *field, QWidget *parent) {
  // the same editor classes as WbFieldEditor
  switch (field->type()) {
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
    // edited in place, bound and applied as in WbFieldEditor::editField()
    row.editor = createEditor(field, row.widget);
    row.editor->layout()->setContentsMargins(0, 0, 0, 0);
    // free text, vectors and rotations fill the value column and shrink with it, the other controls keep their size on
    // its left, like a property grid
    const WbFieldType type = field->type();
    const bool isFillingRow = !field->hasRestrictedValues() &&
                              (type == WB_SF_STRING || type == WB_SF_VEC2F || type == WB_SF_VEC3F || type == WB_SF_ROTATION);
    if (isFillingRow)
      layout->addWidget(row.editor, 1);
    else {
      layout->addWidget(row.editor);
      layout->addStretch(1);
    }
    row.editor->edit(mNode, field, -1);
    connect(row.editor, &WbValueEditor::valueChanged, this, &WbNodeInspector::valueChanged);
    connect(row.editor, &WbValueEditor::valueInvalidated, this, [this, index, generation]() {
      // the value was deleted: the row can no longer be refreshed
      if (generation == mRowsGeneration && index < static_cast<int>(mRows.size()))
        mRows[index].field = NULL;
    });
    // the wheel scrolls the inspector unless the spin box or combo box has the focus
    for (QWidget *widget : row.editor->findChildren<QWidget *>()) {
      if (qobject_cast<QAbstractSpinBox *>(widget) || qobject_cast<QComboBox *>(widget)) {
        widget->setFocusPolicy(Qt::StrongFocus);
        widget->installEventFilter(this);
      }
    }
  } else {
    // SFNode and MF* fields keep being edited in the scene tree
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

  section.bodyLayout->addWidget(row.widget);
  row.widget->show();  // now rather than on the next event loop pass, so that the first layout includes it
  mRows.push_back(row);
  mRowIndices.insert(field, index);
  if (row.summary)
    refreshRow(index);

  // refresh the row when the value changes from the simulation, a supervisor, undo or another editor
  const auto markDirty = [this, index]() { markRowDirty(index); };
  mConnections << connect(field, &WbField::valueChanged, this, markDirty);
  mConnections << connect(field, &WbField::valueChangedByOde, this, markDirty);
  mConnections << connect(field, &WbField::valueChangedByWebots, this, markDirty);
}

void WbNodeInspector::showNode(WbNode *node) {
  if (node == mNode) {
    if (mNode)
      updateValues();
    return;
  }

  // as WbFieldEditor::editField(): apply the pending edit before switching, which can regenerate or delete nodes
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

void WbNodeInspector::focusField(WbField *field) {
  const auto it = mRowIndices.constFind(field);
  if (it == mRowIndices.constEnd())
    return;

  const int index = it.value();
  QWidget *const rowWidget = mRows[index].widget;
  Section &section = rowWidget->parentWidget() == mPositionSection.body ? mPositionSection : mFieldsSection;
  if (section.body->isHidden())
    section.header->setChecked(true);  // expands and remembers it
  setHighlightedRow(index);

  // the rows may have just been created: scroll once their geometry is known
  const int generation = mRowsGeneration;
  QTimer::singleShot(0, this, [this, index, generation]() {
    if (generation != mRowsGeneration || index >= static_cast<int>(mRows.size()))
      return;
    // vertically only: rows can be wider than a narrow inspector, keep the field names in view
    const QWidget *const rowWidget = mRows[index].widget;
    const int rowCenter = rowWidget->mapTo(mScrollArea->widget(), QPoint(0, rowWidget->height() / 2)).y();
    mScrollArea->ensureVisible(0, rowCenter, 0, rowWidget->height() / 2 + 24);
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
    // an editor can be in the middle of its apply() when the node is regenerated: delete it later
    row.widget->hide();
    row.widget->deleteLater();
  }
  mRows.clear();
  mRowIndices.clear();
  mDirtyRows.clear();
  mHighlightedRow = -1;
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

  QString summary;
  const WbValue *const value = row.field->value();
  if (row.field->type() == WB_SF_NODE) {
    const WbNode *const node = static_cast<const WbSFNode *>(value)->value();
    summary = node ? node->fullName() : tr("empty");
  } else {
    const int size = static_cast<const WbMultipleValue *>(value)->size();
    summary = size == 0 ? tr("empty") : tr("%n item(s)", "", size);
  }
  setElidedText(row.summary, summary);
}

void WbNodeInspector::markRowDirty(int index) {
  if (index >= static_cast<int>(mRows.size()) || !mRows[index].field || mRows[index].isDirty)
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

  // as WbNodePane::stopEditing()
  disconnect(mNodeEditorValue, &WbValue::destroyed, mNodeEditor, &WbValueEditor::cleanValue);
  mNodeEditorValue = NULL;
  mNodeEditor->stopEditing();
  mNodeEditor->cleanValue();
}

void WbNodeInspector::showLiveValues() {
  // the same nodes as the WbNodePane tabs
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
  // as WbNodePane::stopEditing()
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

void WbNodeInspector::setHighlightedRow(int index) {
  QWidget *widgets[2] = {NULL, NULL};
  if (mHighlightedRow >= 0 && mHighlightedRow < static_cast<int>(mRows.size())) {
    widgets[0] = mRows[mHighlightedRow].widget;
    widgets[0]->setProperty("highlighted", false);
  }
  mHighlightedRow = index;
  widgets[1] = mRows[index].widget;
  widgets[1]->setProperty("highlighted", true);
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

  // the shown PROTO instance is about to be replaced by a regenerated one: show the new one at the same place
  mIsAwaitingRegeneration = true;
  mScrollValueBeforeRegeneration = mScrollArea->verticalScrollBar()->value();
}

void WbNodeInspector::handlePostNodeRegeneration(WbNode *node) {
  if (!mIsAwaitingRegeneration)
    return;

  mIsAwaitingRegeneration = false;
  if (mNode)
    return;

  showNode(node);
  const int scrollValue = mScrollValueBeforeRegeneration;
  const int generation = mRowsGeneration;
  QTimer::singleShot(0, this, [this, scrollValue, generation]() {
    if (generation == mRowsGeneration)
      mScrollArea->verticalScrollBar()->setValue(scrollValue);
  });
}

void WbNodeInspector::handleAbortNodeRegeneration() {
  if (!mIsAwaitingRegeneration)
    return;

  mIsAwaitingRegeneration = false;
  if (!mNode)
    mPages->setCurrentIndex(EMPTY_PAGE);
}
