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

#include "WbWizardStepIndicator.hpp"

#include <QtCore/QTimer>
#include <QtGui/QFontMetrics>
#include <QtGui/QPainter>
#include <QtGui/QPolygonF>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QStyle>
#include <QtWidgets/QWizard>
#include <QtWidgets/QWizardPage>

static const int CIRCLE_DIAMETER = 22;
static const int STEP_SPACING = 8;
static const int CONNECTOR_MARGIN = 8;
static const int MINIMUM_CONNECTOR = 12;
static const int ELIDE_SLACK = 4;  // measured text widths are rounded down
static const int HORIZONTAL_MARGIN = 11;
static const int INDICATOR_BOTTOM_SPACING = 16;
static const int MINIMUM_WIZARD_WIDTH = 720;

WbWizardStepIndicator::WbWizardStepIndicator(QWizard *wizard, QWidget *parent) : QWidget(parent), mWizard(wizard) {
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  setContentsMargins(HORIZONTAL_MARGIN, 0, HORIZONTAL_MARGIN, 0);
  connect(wizard, &QWizard::currentIdChanged, this, &WbWizardStepIndicator::refresh);
}

QList<int> WbWizardStepIndicator::stepIds() const {
  const int currentId = mWizard->currentId();
  if (currentId == -1)
    return mWizard->pageIds();
  QList<int> ids = mWizard->visitedIds();
  if (ids.isEmpty() || ids.last() != currentId)
    ids.append(currentId);
  int id = mWizard->page(currentId)->nextId();
  while (id != -1 && !ids.contains(id) && mWizard->page(id)) {
    ids.append(id);
    id = mWizard->page(id)->nextId();
  }
  return ids;
}

void WbWizardStepIndicator::refresh() {
  updateGeometry();
  update();
}

QSize WbWizardStepIndicator::sizeHint() const {
  return QSize(stepIds().size() * 120 + 2 * HORIZONTAL_MARGIN, CIRCLE_DIAMETER + 2);
}

QSize WbWizardStepIndicator::minimumSizeHint() const {
  return QSize(stepIds().size() * (CIRCLE_DIAMETER + 2 * CONNECTOR_MARGIN) + 2 * HORIZONTAL_MARGIN, CIRCLE_DIAMETER + 2);
}

void WbWizardStepIndicator::paintEvent(QPaintEvent *event) {
  const QList<int> ids = stepIds();
  const int stepCount = ids.size();
  if (stepCount == 0)
    return;
  QStringList stepTitles;
  foreach (int id, ids)
    stepTitles << mWizard->page(id)->title();
  // the steps before the current one are the visited pages
  const int currentStep = ids.indexOf(mWizard->currentId());

  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);
  const QRect area = contentsRect();
  painter.translate(area.topLeft());

  QFont circleFont = font();
  circleFont.setBold(true);
  // the Fluent stylesheet sets the font in pixels, which leaves the point size undefined
  if (font().pixelSize() > 0)
    circleFont.setPixelSize(qMax(1, qRound(font().pixelSize() * 0.9)));
  else
    circleFont.setPointSizeF(font().pointSizeF() * 0.9);

  const QColor textColor = palette().color(QPalette::WindowText);
  QColor mutedColor = textColor;
  mutedColor.setAlphaF(0.5);
  QColor lineColor = textColor;
  lineColor.setAlphaF(0.2);
  const QColor accentColor = palette().color(QPalette::Highlight);
  const QColor onAccentColor = palette().color(QPalette::HighlightedText);

  // every title keeps its natural width, unless they do not all fit: then they are elided in proportion
  QFont currentFont = font();
  currentFont.setBold(true);
  QList<int> titleWidths;
  int titlesWidth = 0;
  for (int i = 0; i < stepCount; ++i) {
    const int titleWidth = QFontMetrics(i == currentStep ? currentFont : font()).horizontalAdvance(stepTitles[i]);
    titleWidths.append(titleWidth);
    titlesWidth += titleWidth;
  }
  const int connectorCount = stepCount - 1;
  const int fixedWidth =
    stepCount * (CIRCLE_DIAMETER + STEP_SPACING) + connectorCount * (2 * CONNECTOR_MARGIN + MINIMUM_CONNECTOR);
  const double titleScale = titlesWidth > 0 ? qMin(1.0, double(qMax(0, area.width() - fixedWidth)) / titlesWidth) : 1.0;

  QList<int> shownWidths;
  int shownWidth = 0;
  for (int i = 0; i < stepCount; ++i) {
    shownWidths.append(int(titleWidths[i] * titleScale));
    shownWidth += shownWidths[i];
  }
  const int connectorWidth =
    connectorCount > 0 ? (area.width() - stepCount * (CIRCLE_DIAMETER + STEP_SPACING) - shownWidth) / connectorCount : 0;

  const int centerY = area.height() / 2;
  int left = 0;
  for (int i = 0; i < stepCount; ++i) {
    const QRect circle(left, centerY - CIRCLE_DIAMETER / 2, CIRCLE_DIAMETER, CIRCLE_DIAMETER);
    const bool isDone = i < currentStep;
    const bool isCurrent = i == currentStep;

    painter.setFont(circleFont);
    if (isDone) {
      painter.setPen(Qt::NoPen);
      painter.setBrush(mutedColor);
      painter.drawEllipse(circle);
      // check mark
      painter.setBrush(Qt::NoBrush);
      // in the colour of the dialog background: the transparent background of the indicator makes its own Window colour
      // transparent
      QPen checkPen(window()->palette().color(QPalette::Window), 1.8);
      checkPen.setCapStyle(Qt::RoundCap);
      checkPen.setJoinStyle(Qt::RoundJoin);
      painter.setPen(checkPen);
      const QPointF c = circle.center() + QPointF(0.5, 0.5);
      QPolygonF check;
      check << c + QPointF(-4.5, 0.5) << c + QPointF(-1.5, 3.5) << c + QPointF(4.5, -3);
      painter.drawPolyline(check);
    } else if (isCurrent) {
      painter.setPen(Qt::NoPen);
      painter.setBrush(accentColor);
      painter.drawEllipse(circle);
      painter.setPen(onAccentColor);
      painter.drawText(circle, Qt::AlignCenter, QString::number(i + 1));
    } else {
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(mutedColor, 1));
      painter.drawEllipse(circle.adjusted(0, 0, -1, -1));
      painter.setPen(mutedColor);
      painter.drawText(circle, Qt::AlignCenter, QString::number(i + 1));
    }

    QFont titleFont = font();
    titleFont.setBold(isCurrent);
    painter.setFont(titleFont);
    painter.setPen(isCurrent ? textColor : mutedColor);
    const int textLeft = circle.right() + 1 + STEP_SPACING;
    const QString title = QFontMetrics(titleFont).elidedText(stepTitles[i], Qt::ElideRight, shownWidths[i] + ELIDE_SLACK);
    painter.drawText(QRect(textLeft, 0, shownWidths[i] + 2, area.height()), Qt::AlignVCenter | Qt::AlignLeft, title);

    left = textLeft + shownWidths[i];
    if (i < connectorCount) {
      painter.setPen(lineColor);
      painter.drawLine(left + CONNECTOR_MARGIN, centerY, left + connectorWidth - CONNECTOR_MARGIN, centerY);
      left += connectorWidth;
    }
  }
}

void WbWizardStepIndicator::install(QWizard *wizard) {
  foreach (int id, wizard->pageIds()) {
    QWizardPage *page = wizard->page(id);
    QBoxLayout *oldLayout = qobject_cast<QBoxLayout *>(page->layout());
    if (!oldLayout)
      continue;

    QBoxLayout *innerLayout = new QBoxLayout(oldLayout->direction());
    innerLayout->setSpacing(oldLayout->spacing());
    innerLayout->setContentsMargins(oldLayout->contentsMargins());
    QList<int> stretches;
    for (int j = 0; j < oldLayout->count(); ++j)
      stretches.append(oldLayout->stretch(j));
    for (int j = 0; oldLayout->count() > 0; ++j) {
      QLayoutItem *item = oldLayout->takeAt(0);
      // a nested layout is deleted with its parent, so it has to follow its item
      if (item->layout())
        static_cast<QObject *>(item->layout())->setParent(innerLayout);
      innerLayout->addItem(item);
      innerLayout->setStretch(j, stretches[j]);
    }
    delete oldLayout;

    QVBoxLayout *pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(INDICATOR_BOTTOM_SPACING);
    WbWizardStepIndicator *indicator = new WbWizardStepIndicator(wizard, page);
    pageLayout->addWidget(indicator);
    pageLayout->addLayout(innerLayout, 1);
    page->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    // a choice on the page may change the pages that follow it
    foreach (QAbstractButton *button, page->findChildren<QAbstractButton *>())
      connect(button, &QAbstractButton::toggled, indicator, &WbWizardStepIndicator::refresh);
  }
  wizard->setMinimumWidth(MINIMUM_WIZARD_WIDTH);

  // the labels that show the page title above the page, outside of it, get the Fluent dialog title style.
  // Qt sets their text when it shows the page
  QObject::connect(wizard, &QWizard::currentIdChanged, wizard, [wizard](int id) {
    if (id == -1)
      return;
    QTimer::singleShot(0, wizard, [wizard, id]() {
      if (wizard->currentId() != id)
        return;
      const QString title = wizard->page(id)->title();
      foreach (QLabel *label, wizard->findChildren<QLabel *>()) {
        if (label->objectName() == "fluentDialogTitle" || title.isEmpty() || label->text() != title)
          continue;
        bool isInPage = false;
        for (const QWidget *ancestor = label->parentWidget(); ancestor && ancestor != wizard && !isInPage;
             ancestor = ancestor->parentWidget())
          isInPage = qobject_cast<const QWizardPage *>(ancestor) != NULL;
        if (isInPage)
          continue;
        label->setObjectName("fluentDialogTitle");
        label->style()->unpolish(label);
        label->style()->polish(label);
      }
    });
  });
}
