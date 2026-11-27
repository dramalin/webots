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
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QStyle>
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

  // Qt 6.5 can leave a QFileDialog with an extra Cancel button that its button box does not know as a standard button;
  // the dialog only has standard buttons, so anything else is a duplicate
  void removeStrayButtons(QDialogButtonBox *buttonBox) {
    foreach (QAbstractButton *button, buttonBox->buttons()) {
      if (buttonBox->standardButton(button) == QDialogButtonBox::NoButton) {
        buttonBox->removeButton(button);
        delete button;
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

  QLabel *findMessageTextLabel(QMessageBox *messageBox) {
    QLabel *label = messageBox->findChild<QLabel *>("qt_msgbox_label");
    // a previous decoration renames the label of a message box with an informative text
    return label ? label : messageBox->findChild<QLabel *>("fluentMessageTitle");
  }

  void setObjectNameAndRepolish(QWidget *widget, const QString &name) {
    if (widget->objectName() == name)
      return;
    widget->setObjectName(name);
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
  }

  // QMessageBox sizes itself from its own grid layout, so it is decorated in place: the grid keeps its cells, the contents
  // get their 24 px padding as label margins, the standard icon sits in a round 40 px badge and the button box in a footer.
  // Qt rebuilds the grid when the text, the icon or the style changes: the button box is then back in the grid, and the
  // message box is decorated again (and resizes itself on the resulting layout request)
  void decorateMessageBox(QMessageBox *messageBox) {
    QGridLayout *grid = qobject_cast<QGridLayout *>(messageBox->layout());
    QDialogButtonBox *buttonBox = messageBox->findChild<QDialogButtonBox *>();
    if (!grid || !buttonBox || grid->indexOf(buttonBox) < 0)
      return;  // not a standard message box, or already decorated

    // the wrappers of a previous decoration are no longer in the grid: give their contents back, then delete them
    QLabel *iconLabel = messageBox->findChild<QLabel *>("qt_msgboxex_icon_label");
    if (iconLabel && iconLabel->parentWidget() != messageBox)
      iconLabel->setParent(messageBox);  // Qt keeps the label of a message box without icon out of the grid, hidden
    const QList<QWidget *> wrappers = messageBox->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
    foreach (QWidget *wrapper, wrappers) {
      if (wrapper->objectName() == "fluentDialogFooter" || wrapper->objectName() == "fluentMessageIconHolder")
        delete wrapper;
    }

    grid->setContentsMargins(0, 0, 0, 0);

    const bool hasIcon = iconLabel && grid->indexOf(iconLabel) >= 0 && !iconLabel->pixmap().isNull();
    if (hasIcon) {
      int row, column, rowSpan, columnSpan;
      grid->getItemPosition(grid->indexOf(iconLabel), &row, &column, &rowSpan, &columnSpan);
      iconLabel->setPixmap(iconLabel->pixmap().scaled(MESSAGE_ICON_SIZE * iconLabel->devicePixelRatioF(),
                                                      MESSAGE_ICON_SIZE * iconLabel->devicePixelRatioF(), Qt::KeepAspectRatio,
                                                      Qt::SmoothTransformation));
      QWidget *iconHolder = new QWidget(messageBox);
      iconHolder->setObjectName("fluentMessageIconHolder");
      // the text column takes the extra width of the message box
      iconHolder->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
      QWidget *badge = new QWidget(iconHolder);
      badge->setObjectName("fluentMessageIcon");
      badge->setAttribute(Qt::WA_StyledBackground);
      badge->setFixedSize(MESSAGE_BADGE_SIZE, MESSAGE_BADGE_SIZE);
      QHBoxLayout *badgeLayout = new QHBoxLayout(badge);
      badgeLayout->setContentsMargins(0, 0, 0, 0);
      badgeLayout->addWidget(iconLabel, 0, Qt::AlignCenter);

      QVBoxLayout *holderLayout = new QVBoxLayout(iconHolder);
      holderLayout->setContentsMargins(DIALOG_PADDING, DIALOG_PADDING, 0, 0);
      holderLayout->addWidget(badge, 0, Qt::AlignTop);
      holderLayout->addStretch();
      grid->addWidget(iconHolder, row, column, rowSpan, columnSpan, Qt::AlignTop);
    }

    const int leftPadding = hasIcon ? MESSAGE_TEXT_INDENT : DIALOG_PADDING;
    QLabel *textLabel = findMessageTextLabel(messageBox);
    if (textLabel) {
      textLabel->setContentsMargins(leftPadding, DIALOG_PADDING, DIALOG_PADDING, 0);
      setObjectNameAndRepolish(textLabel, messageBox->informativeText().isEmpty() ? "qt_msgbox_label" : "fluentMessageTitle");
    }
    QLabel *informativeLabel = messageBox->findChild<QLabel *>("qt_msgbox_informativelabel");
    if (informativeLabel)
      informativeLabel->setContentsMargins(leftPadding, 0, DIALOG_PADDING, 0);

    int row, column, rowSpan, columnSpan;
    grid->getItemPosition(grid->indexOf(buttonBox), &row, &column, &rowSpan, &columnSpan);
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
  if (!isEnabled() || !dialog)
    return;

  QMessageBox *messageBox = qobject_cast<QMessageBox *>(dialog);
  if (messageBox) {
    dialog->setProperty("fluentDecorated", true);
    decorateMessageBox(messageBox);
    return;
  }

  if (dialog->property("fluentDecorated").toBool())
    return;
  dialog->setProperty("fluentDecorated", true);

  // the wizard pages are decorated by WbWizardStepIndicator::install(), and QWizard manages its own layout;
  // QInputDialog keeps a pointer to its top layout to swap its input widget: both keep their layout
  if (qobject_cast<QWizard *>(dialog) || qobject_cast<QInputDialog *>(dialog))
    return;

  QLayout *layout = dialog->layout();
  if (!layout)
    return;

  QLayout *body = createLayoutLike(layout);
  if (!body)
    return;

  FooterSource source = {NULL, NULL, NULL};
  findFooterSource(layout, source);

  // the layouts are filled before they are set on their widget: setLayout() reparents the widgets they manage
  QWidget *footer = NULL;
  if (source.buttonBox || source.buttonRow) {
    footer = new QWidget(dialog);
    footer->setObjectName("fluentDialogFooter");
    footer->setAttribute(Qt::WA_StyledBackground);
    QHBoxLayout *footerLayout = new QHBoxLayout();
    if (source.buttonBox) {
      if (qobject_cast<QFileDialog *>(dialog))
        removeStrayButtons(source.buttonBox);
      // the file dialog stacks its buttons vertically next to the file name
      source.buttonBox->setOrientation(Qt::Horizontal);
      source.holder->removeWidget(source.buttonBox);
      footerLayout->addWidget(source.buttonBox);
    } else {
      // the emptied row stays in the body (the dialog may keep a pointer to it): an empty layout gets no spacing
      moveItems(source.buttonRow, footerLayout);
    }
    footerLayout->setContentsMargins(DIALOG_PADDING, FOOTER_PADDING_VERTICAL, DIALOG_PADDING, FOOTER_PADDING_VERTICAL);
    footerLayout->setSpacing(FOOTER_SPACING);
    footer->setLayout(footerLayout);
  }

  QWidget *bodyWidget = new QWidget(dialog);
  moveItems(layout, body);
  body->setContentsMargins(DIALOG_PADDING, DIALOG_PADDING, DIALOG_PADDING, DIALOG_PADDING);
  bodyWidget->setLayout(body);
  // a fixed-size dialog (QColorDialog, the video recorder dialog) keeps its size constraint
  const QLayout::SizeConstraint sizeConstraint = layout->sizeConstraint();
  delete layout;

  QVBoxLayout *outerLayout = new QVBoxLayout(dialog);
  outerLayout->setSizeConstraint(sizeConstraint);
  outerLayout->setContentsMargins(0, 0, 0, 0);
  outerLayout->setSpacing(0);
  outerLayout->addWidget(bodyWidget, 1);
  if (footer)
    outerLayout->addWidget(footer);
  dialog->resize(dialog->size().expandedTo(outerLayout->totalMinimumSize()));
}
