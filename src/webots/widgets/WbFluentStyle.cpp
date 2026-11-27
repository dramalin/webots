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

#include "WbFluentStyle.hpp"

#include <QtCore/QList>
#include <QtGui/QPixmap>
#include <QtWidgets/QBoxLayout>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QWizard>

bool WbFluentStyle::cIsEnabled = false;
bool WbFluentStyle::cIsDark = false;

bool WbFluentStyle::isEnabled() {
  return cIsEnabled;
}

void WbFluentStyle::setEnabled(bool enabled) {
  cIsEnabled = enabled;
}

bool WbFluentStyle::isDark() {
  return cIsDark;
}

void WbFluentStyle::setDark(bool dark) {
  cIsDark = dark;
}

namespace {
  const int DIALOG_PADDING = 24;
  const int FOOTER_PADDING_VERTICAL = 20;
  const int FOOTER_SPACING = 8;
  const int MESSAGE_ICON_SIZE = 22;
  const int MESSAGE_BADGE_SIZE = 40;
  const int MESSAGE_TEXT_INDENT = 16;  // gap between the icon badge and the text

  // the footer content found in the dialog layout tree, and the layout that currently holds it
  struct FooterSource {
    QLayout *holder;
    QDialogButtonBox *buttonBox;  // either a button box...
    QBoxLayout *buttonRow;        // ...or a row of push buttons
  };

  bool isButtonRow(QBoxLayout *layout) {
    if (layout->direction() != QBoxLayout::LeftToRight && layout->direction() != QBoxLayout::RightToLeft)
      return false;
    for (int i = 0; i < layout->count(); ++i) {
      const QWidget *widget = layout->itemAt(i)->widget();
      if (widget && qobject_cast<const QPushButton *>(widget))
        return true;
    }
    return false;
  }

  // the dialog button box wins; otherwise the last horizontal layout that holds push buttons
  void findFooterSource(QLayout *layout, FooterSource &source) {
    for (int i = 0; i < layout->count(); ++i) {
      QLayoutItem *item = layout->itemAt(i);
      QDialogButtonBox *box = qobject_cast<QDialogButtonBox *>(item->widget());
      if (box) {
        source.holder = layout;
        source.buttonBox = box;
        source.buttonRow = NULL;
        return;
      }
      QLayout *child = item->layout();
      if (!child)
        continue;
      findFooterSource(child, source);
      if (source.buttonBox)
        return;
      QBoxLayout *row = qobject_cast<QBoxLayout *>(child);
      if (row && isButtonRow(row)) {
        source.holder = layout;
        source.buttonRow = row;
      }
    }
  }

  // a nested layout is deleted with its parent layout, so it has to follow its item to the new parent
  QLayoutItem *adoptLayout(QLayoutItem *item, QLayout *newParent) {
    if (item->layout())
      static_cast<QObject *>(item->layout())->setParent(newParent);
    return item;
  }

  // moves every item of source into target (same kind of layout), keeping grid cells, stretches and spacing
  void moveItems(QLayout *source, QLayout *target) {
    target->setSpacing(source->spacing());
    QGridLayout *sourceGrid = qobject_cast<QGridLayout *>(source);
    QBoxLayout *sourceBox = qobject_cast<QBoxLayout *>(source);
    if (sourceGrid) {
      QGridLayout *targetGrid = static_cast<QGridLayout *>(target);
      while (sourceGrid->count() > 0) {
        int row, column, rowSpan, columnSpan;
        sourceGrid->getItemPosition(0, &row, &column, &rowSpan, &columnSpan);
        QLayoutItem *item = adoptLayout(sourceGrid->takeAt(0), targetGrid);
        targetGrid->addItem(item, row, column, rowSpan, columnSpan, item->alignment());
      }
      for (int i = 0; i < sourceGrid->columnCount(); ++i) {
        targetGrid->setColumnStretch(i, sourceGrid->columnStretch(i));
        targetGrid->setColumnMinimumWidth(i, sourceGrid->columnMinimumWidth(i));
      }
      for (int i = 0; i < sourceGrid->rowCount(); ++i) {
        targetGrid->setRowStretch(i, sourceGrid->rowStretch(i));
        targetGrid->setRowMinimumHeight(i, sourceGrid->rowMinimumHeight(i));
      }
    } else if (sourceBox) {
      QBoxLayout *targetBox = static_cast<QBoxLayout *>(target);
      QList<int> stretches;
      for (int i = 0; i < sourceBox->count(); ++i)
        stretches.append(sourceBox->stretch(i));
      int index = 0;
      while (sourceBox->count() > 0) {
        QLayoutItem *item = adoptLayout(sourceBox->takeAt(0), targetBox);
        targetBox->addItem(item);
        targetBox->setStretch(index, stretches[index]);
        ++index;
      }
    }
  }

  QLayout *createLayoutLike(QLayout *layout) {
    QBoxLayout *box = qobject_cast<QBoxLayout *>(layout);
    if (box)
      return new QBoxLayout(box->direction());
    if (qobject_cast<QGridLayout *>(layout))
      return new QGridLayout();
    return NULL;
  }

  // QMessageBox sizes itself from its own grid layout, so it is decorated in place: the grid keeps its cells, the contents
  // get their 24 px padding as label margins, the standard icon sits in a round 40 px badge and the button box in a footer
  void decorateMessageBox(QMessageBox *messageBox, QGridLayout *grid) {
    grid->setContentsMargins(0, 0, 0, 0);

    QLabel *iconLabel = messageBox->findChild<QLabel *>("qt_msgboxex_icon_label");
    const bool hasIcon = iconLabel && iconLabel->isVisibleTo(messageBox) && !iconLabel->pixmap().isNull();
    if (hasIcon) {
      int row, column, rowSpan, columnSpan;
      grid->getItemPosition(grid->indexOf(iconLabel), &row, &column, &rowSpan, &columnSpan);
      iconLabel->setPixmap(iconLabel->pixmap().scaled(MESSAGE_ICON_SIZE * iconLabel->devicePixelRatioF(),
                                                      MESSAGE_ICON_SIZE * iconLabel->devicePixelRatioF(), Qt::KeepAspectRatio,
                                                      Qt::SmoothTransformation));
      QWidget *badge = new QWidget(messageBox);
      badge->setObjectName("fluentMessageIcon");
      badge->setAttribute(Qt::WA_StyledBackground);
      badge->setFixedSize(MESSAGE_BADGE_SIZE, MESSAGE_BADGE_SIZE);
      QHBoxLayout *badgeLayout = new QHBoxLayout(badge);
      badgeLayout->setContentsMargins(0, 0, 0, 0);
      badgeLayout->addWidget(iconLabel, 0, Qt::AlignCenter);

      QWidget *iconHolder = new QWidget(messageBox);
      QVBoxLayout *holderLayout = new QVBoxLayout(iconHolder);
      holderLayout->setContentsMargins(DIALOG_PADDING, DIALOG_PADDING, 0, 0);
      holderLayout->addWidget(badge, 0, Qt::AlignTop);
      holderLayout->addStretch();
      grid->addWidget(iconHolder, row, column, rowSpan, columnSpan, Qt::AlignTop | Qt::AlignLeft);
    }

    const int leftPadding = hasIcon ? MESSAGE_TEXT_INDENT : DIALOG_PADDING;
    QLabel *textLabel = messageBox->findChild<QLabel *>("qt_msgbox_label");
    if (textLabel) {
      textLabel->setContentsMargins(leftPadding, DIALOG_PADDING, DIALOG_PADDING, 0);
      if (!messageBox->informativeText().isEmpty())
        textLabel->setObjectName("fluentMessageTitle");
    }
    QLabel *informativeLabel = messageBox->findChild<QLabel *>("qt_msgbox_informativelabel");
    if (informativeLabel)
      informativeLabel->setContentsMargins(leftPadding, 0, DIALOG_PADDING, 0);

    QDialogButtonBox *buttonBox = messageBox->findChild<QDialogButtonBox *>();
    if (!buttonBox)
      return;
    const int index = grid->indexOf(buttonBox);
    if (index < 0)
      return;
    int row, column, rowSpan, columnSpan;
    grid->getItemPosition(index, &row, &column, &rowSpan, &columnSpan);
    QWidget *footer = new QWidget(messageBox);
    footer->setObjectName("fluentDialogFooter");
    footer->setAttribute(Qt::WA_StyledBackground);
    QHBoxLayout *footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(DIALOG_PADDING, FOOTER_PADDING_VERTICAL, DIALOG_PADDING, FOOTER_PADDING_VERTICAL);
    footerLayout->addWidget(buttonBox);
    grid->addWidget(footer, row, column, rowSpan, columnSpan);
  }
}  // namespace

void WbFluentStyle::decorateDialog(QDialog *dialog) {
  if (!isEnabled() || !dialog || dialog->property("fluentDecorated").toBool())
    return;
  dialog->setProperty("fluentDecorated", true);

  // the wizard pages are decorated by WbWizardStepIndicator::install(), and QWizard manages its own layout
  if (qobject_cast<QWizard *>(dialog))
    return;

  QLayout *layout = dialog->layout();
  if (!layout)
    return;

  QMessageBox *messageBox = qobject_cast<QMessageBox *>(dialog);
  QGridLayout *messageBoxGrid = qobject_cast<QGridLayout *>(layout);
  if (messageBox && messageBoxGrid) {
    decorateMessageBox(messageBox, messageBoxGrid);
    return;
  }

  QLayout *body = createLayoutLike(layout);
  if (!body)
    return;

  FooterSource source = {NULL, NULL, NULL};
  findFooterSource(layout, source);

  QWidget *footer = NULL;
  if (source.buttonBox || source.buttonRow) {
    footer = new QWidget(dialog);
    footer->setObjectName("fluentDialogFooter");
    footer->setAttribute(Qt::WA_StyledBackground);
    QHBoxLayout *footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(DIALOG_PADDING, FOOTER_PADDING_VERTICAL, DIALOG_PADDING, FOOTER_PADDING_VERTICAL);
    footerLayout->setSpacing(FOOTER_SPACING);
    if (source.buttonBox) {
      // the file dialog stacks its buttons vertically next to the file name
      source.buttonBox->setOrientation(Qt::Horizontal);
      source.holder->removeWidget(source.buttonBox);
      footerLayout->addWidget(source.buttonBox);
    } else {
      moveItems(source.buttonRow, footerLayout);
      footerLayout->setSpacing(FOOTER_SPACING);
    }
  }

  QWidget *bodyWidget = new QWidget(dialog);
  moveItems(layout, body);
  body->setContentsMargins(DIALOG_PADDING, DIALOG_PADDING, DIALOG_PADDING, DIALOG_PADDING);
  bodyWidget->setLayout(body);
  delete layout;

  QVBoxLayout *outerLayout = new QVBoxLayout(dialog);
  outerLayout->setContentsMargins(0, 0, 0, 0);
  outerLayout->setSpacing(0);
  outerLayout->addWidget(bodyWidget, 1);
  if (footer)
    outerLayout->addWidget(footer);
  dialog->resize(dialog->size().expandedTo(outerLayout->totalMinimumSize()));
}
