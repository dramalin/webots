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

#include "WbRotationEditor.hpp"

#include "WbField.hpp"
#include "WbFieldDoubleSpinBox.hpp"
#include "WbMFRotation.hpp"
#include "WbQuaternion.hpp"
#include "WbSFRotation.hpp"
#include "WbSimulationState.hpp"

#include <QtGui/QActionGroup>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMenu>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QToolButton>

static const QVector<QStringList> LABELS(QVector<QStringList>() << (QStringList() << "x:"
                                                                                  << "y:"
                                                                                  << "z:" << QObject::tr("angle:"))
                                                                << (QStringList() << "w:"
                                                                                  << "x:"
                                                                                  << "y:"
                                                                                  << "z:"));
static const QVector<QStringList> UNITS(QVector<QStringList>() << (QStringList() << "m"
                                                                                 << "m"
                                                                                 << "m"
                                                                                 << "rad")
                                                               << (QStringList() << " "
                                                                                 << " "
                                                                                 << " "
                                                                                 << " "));

WbRotationEditor::WbRotationEditor(QWidget *parent) :
  WbValueEditor(parent),
  mMoreButton(NULL),
  mIsCompact(false),
  mApplied(false) {
  mRotationTypeLabel = new QLabel(tr("Rotation type:"), this);
  mLayout->addWidget(mRotationTypeLabel, 1, 0, Qt::AlignRight);
  mRotationTypeComboBox = new QComboBox(this);
  mRotationTypeComboBox->addItem(tr("Axis-Angle"));
  mRotationTypeComboBox->addItem(tr("Quaternions"));
  connect(mRotationTypeComboBox, SIGNAL(currentIndexChanged(int)), this, SLOT(updateRotationType(int)));
  mLayout->addWidget(mRotationTypeComboBox, 1, 1);
  mCurrentRotationType = 0;
  for (int i = 0; i < 4; ++i) {
    mLabel[i] = new QLabel(LABELS[AXIS_ANGLE][i], this);
    mLayout->addWidget(mLabel[i], i + 2, 0, Qt::AlignRight);
    mSpinBoxes[i] = new WbFieldDoubleSpinBox(this, i == 3 ? WbFieldDoubleSpinBox::RADIANS : WbFieldDoubleSpinBox::AXIS);
    connect(mSpinBoxes[i], &WbFieldDoubleSpinBox::valueApplied, this, &WbRotationEditor::apply);
    connect(mSpinBoxes[i], &WbFieldDoubleSpinBox::focusLeft, this, &WbRotationEditor::applyIfNeeded);
    mLayout->addWidget(mSpinBoxes[i], i + 2, 1);
    mUnitLabel[i] = new QLabel(UNITS[AXIS_ANGLE][i], this);
    mLayout->addWidget(mUnitLabel[i], i + 2, 2);
  }
  mNormalizeButton = new QPushButton(tr("Normalize"), this);
  mLayout->addWidget(mNormalizeButton, 7, 1);
  connect(mNormalizeButton, &QPushButton::pressed, this, &WbRotationEditor::normalize);
}

WbRotationEditor::~WbRotationEditor() {
}

void WbRotationEditor::recursiveBlockSignals(bool block) {
  blockSignals(block);
  for (int i = 0; i < 4; ++i)
    mSpinBoxes[i]->blockSignals(block);
}

void WbRotationEditor::setCompactLayout() {
  mIsCompact = true;
  moveComboBoxToCompactRow(6);
  // replaced by the "..." menu
  for (QWidget *widget : {static_cast<QWidget *>(mRotationTypeLabel), static_cast<QWidget *>(mRotationTypeComboBox),
                          static_cast<QWidget *>(mNormalizeButton)}) {
    mLayout->removeWidget(widget);
    widget->hide();
  }
  for (int i = 0; i < 3; ++i) {
    mLayout->removeWidget(mUnitLabel[i]);
    moveAxisToCompactRow(mLabel[i], mSpinBoxes[i], 1, i);
  }

  // angle row: label, input, unit and the "..." menu
  mMoreButton = new QToolButton(this);
  mMoreButton->setObjectName("compactMoreButton");
  mMoreButton->setText(QString(QChar(0x2026)));
  mMoreButton->setToolTip(tr("Rotation type and normalization"));
  mMoreButton->setPopupMode(QToolButton::InstantPopup);
  QMenu *const menu = new QMenu(mMoreButton);
  QActionGroup *const typeGroup = new QActionGroup(menu);
  for (int type = 0; type < mRotationTypeComboBox->count(); ++type) {
    QAction *const action = menu->addAction(mRotationTypeComboBox->itemText(type));
    action->setCheckable(true);
    action->setChecked(type == mRotationTypeComboBox->currentIndex());
    typeGroup->addAction(action);
    connect(action, &QAction::triggered, mRotationTypeComboBox,
            [this, type]() { mRotationTypeComboBox->setCurrentIndex(type); });
  }
  menu->addSeparator();
  connect(menu->addAction(mNormalizeButton->text()), &QAction::triggered, this, &WbRotationEditor::normalize);
  mMoreButton->setMenu(menu);

  // a nested layout, so that the width of the angle label does not move the axis columns
  moveAxisToCompactRow(mLabel[3], mSpinBoxes[3], 2, 0);
  mLayout->removeWidget(mLabel[3]);
  mLayout->removeWidget(mSpinBoxes[3]);
  mLayout->removeWidget(mUnitLabel[3]);
  QHBoxLayout *const angleLayout = new QHBoxLayout();
  angleLayout->setSpacing(mLayout->horizontalSpacing());
  angleLayout->addWidget(mLabel[3]);
  angleLayout->addWidget(mSpinBoxes[3], 1);
  angleLayout->addWidget(mUnitLabel[3]);
  angleLayout->addWidget(mMoreButton);
  mLayout->addLayout(angleLayout, 2, 0, 1, 6);
}

QWidget *WbRotationEditor::lastEditorWidget() {
  return mSpinBoxes[3];
}

void WbRotationEditor::edit(bool copyOriginalValue) {
  // don't show the results if the rotation editor
  // is edited manually (applied) in order to prevent
  // automatic normalization
  if (mApplied)
    return;

  if (copyOriginalValue) {
    if (singleValue())
      mRotation = static_cast<WbSFRotation *>(singleValue())->value();
    else if (multipleValue())
      mRotation = static_cast<WbMFRotation *>(multipleValue())->item(index());
    updateSpinBoxes();
  }

  const bool hasRetrictedValues = field()->hasRestrictedValues();
  for (int i = 0; i < 4; ++i) {
    mLabel[i]->setVisible(!hasRetrictedValues);
    mSpinBoxes[i]->setVisible(!hasRetrictedValues);
    // in the compact layout only the angle keeps its unit: the axis is a unit vector
    mUnitLabel[i]->setVisible(!hasRetrictedValues && (!mIsCompact || i == 3));
  }
  if (mMoreButton)
    mMoreButton->setVisible(!hasRetrictedValues);
}

void WbRotationEditor::updateSpinBoxes() {
  for (int i = 0; i < 4; ++i)
    if (WbSimulationState::instance()->isPaused() || !mSpinBoxes[i]->hasFocus()) {
      if (mRotationTypeComboBox->currentIndex() == QUATERNIONS) {
        const WbQuaternion quaternion = mRotation.toQuaternion();
        mSpinBoxes[i]->setValueNoSignals(quaternion.ptr()[i]);
      } else  // AXIS_ANGLE
        mSpinBoxes[i]->setValueNoSignals(mRotation[i]);
    }
}

void WbRotationEditor::resetFocus() {
  for (int i = 0; i < 4; ++i)
    mSpinBoxes[i]->clearFocus();
}

void WbRotationEditor::takeKeyboardFocus() {
  mSpinBoxes[0]->setFocus();
  mSpinBoxes[0]->selectAll();
}

WbRotation WbRotationEditor::computeRotation() {
  if (mCurrentRotationType == QUATERNIONS) {
    WbQuaternion quaternion =
      WbQuaternion(mSpinBoxes[0]->value(), mSpinBoxes[1]->value(), mSpinBoxes[2]->value(), mSpinBoxes[3]->value());
    quaternion.normalize();
    return WbRotation(quaternion);
  }
  assert(mCurrentRotationType == AXIS_ANGLE);
  return WbRotation(mSpinBoxes[0]->value(), mSpinBoxes[1]->value(), mSpinBoxes[2]->value(), mSpinBoxes[3]->value());
}

void WbRotationEditor::applyIfNeeded() {
  if (field() && ((field()->hasRestrictedValues() && mRotation != WbRotation(mComboBox->currentText())) ||
                  (!field()->hasRestrictedValues() && mRotation != computeRotation())))
    apply();
}

void WbRotationEditor::apply() {
  mRotation = computeRotation();
  mRotation.normalize();

  if (field()->hasRestrictedValues())
    mRotation = WbRotation(mComboBox->currentText());

  if (singleValue()) {
    const WbSFRotation *const sfRotation = static_cast<WbSFRotation *>(singleValue());
    if (sfRotation->value() == mRotation)
      return;

    mPreviousValue->setRotation(sfRotation->value());

  } else if (multipleValue()) {
    const WbMFRotation *const mfRotation = static_cast<WbMFRotation *>(multipleValue());
    if (mfRotation->item(index()) == mRotation)
      return;

    mPreviousValue->setRotation(mfRotation->item(index()));
  }

  mNewValue->setRotation(mRotation);
  mApplied = true;
  WbValueEditor::apply();
  mApplied = false;
}

void WbRotationEditor::normalize() {
  applyIfNeeded();
  updateSpinBoxes();
}

void WbRotationEditor::updateRotationType(int index) {
  applyIfNeeded();
  for (int i = 0; i < 4; ++i) {
    mLabel[i]->setText(LABELS[mRotationTypeComboBox->currentIndex()][i]);
    mUnitLabel[i]->setText(UNITS[mRotationTypeComboBox->currentIndex()][i]);
    if (mIsCompact)
      mLabel[i]->setText(compactAxisLabel(mLabel[i]->text()));
    mSpinBoxes[i]->setMode(i == 3 && index == AXIS_ANGLE ? WbFieldDoubleSpinBox::RADIANS : WbFieldDoubleSpinBox::AXIS);
  }
  mCurrentRotationType = index;
  updateSpinBoxes();
}
