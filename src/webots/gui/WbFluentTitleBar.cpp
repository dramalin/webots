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

#include "WbFluentTitleBar.hpp"

#include <QtCore/QStringList>
#include <QtGui/QFontDatabase>
#include <QtGui/QIcon>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QToolButton>

// Segoe Fluent Icons glyphs (Windows 11), or the same code points of Segoe MDL2 Assets (Windows 10),
// with a plain text fallback when neither font is installed
static const QChar gMinimizeGlyph(0xE921), gMaximizeGlyph(0xE922), gRestoreGlyph(0xE923), gCloseGlyph(0xE8BB);
static const QString gMinimizeText(QChar(0x2013)), gMaximizeText(QChar(0x25A1)), gCloseText(QChar(0x2715));

static QString captionIconsFamily() {
  const QStringList families = {"Segoe Fluent Icons", "Segoe MDL2 Assets"};
  foreach (const QString &family, families) {
    if (QFontDatabase::hasFamily(family))
      return family;
  }
  return QString();
}

WbFluentTitleBar::WbFluentTitleBar(QMenuBar *menuBar, QWidget *parent) :
  QWidget(parent),
  mMenuBar(menuBar),
  mIconsFamily(captionIconsFamily()) {
  setObjectName("fluentTitleBar");
  setAttribute(Qt::WA_StyledBackground);
  setFixedHeight(40);

  QLabel *icon = new QLabel(this);
  icon->setPixmap(QIcon("coreIcons:webots.png").pixmap(16, 16));

  const auto createCaptionButton = [this](const QString &objectName, const QString &toolTip) {
    QToolButton *button = new QToolButton(this);
    button->setObjectName(objectName);
    button->setToolTip(toolTip);
    button->setFocusPolicy(Qt::NoFocus);
    if (!mIconsFamily.isEmpty()) {
      QFont font(mIconsFamily);
      font.setPixelSize(10);
      button->setFont(font);
    }
    return button;
  };
  mMinimizeButton = createCaptionButton("fluentCaptionButton", tr("Minimize"));
  mMinimizeButton->setText(!mIconsFamily.isEmpty() ? QString(gMinimizeGlyph) : gMinimizeText);
  mMaximizeButton = createCaptionButton("fluentCaptionButton", QString());
  mCloseButton = createCaptionButton("fluentCloseButton", tr("Close"));
  mCloseButton->setText(!mIconsFamily.isEmpty() ? QString(gCloseGlyph) : gCloseText);
  setMaximized(false);

  connect(mMinimizeButton, &QToolButton::clicked, this, &WbFluentTitleBar::minimizeClicked);
  connect(mMaximizeButton, &QToolButton::clicked, this, &WbFluentTitleBar::maximizeClicked);
  connect(mCloseButton, &QToolButton::clicked, this, &WbFluentTitleBar::closeClicked);

  QHBoxLayout *layout = new QHBoxLayout(this);
  layout->setContentsMargins(12, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(icon);
  layout->addSpacing(8);
  layout->addWidget(mMenuBar, 0, Qt::AlignVCenter);
  layout->addStretch(1);
  layout->addWidget(mMinimizeButton);
  layout->addWidget(mMaximizeButton);
  layout->addWidget(mCloseButton);
}

QRect WbFluentTitleBar::maximizeButtonGeometry() const {
  return mMaximizeButton->geometry();
}

bool WbFluentTitleBar::isDragArea(const QPoint &localPos) const {
  return rect().contains(localPos) && !mMenuBar->geometry().contains(localPos) &&
         !mMinimizeButton->geometry().contains(localPos) && !mMaximizeButton->geometry().contains(localPos) &&
         !mCloseButton->geometry().contains(localPos);
}

void WbFluentTitleBar::setMaximized(bool maximized) {
  if (!mIconsFamily.isEmpty())
    mMaximizeButton->setText(QString(maximized ? gRestoreGlyph : gMaximizeGlyph));
  else
    mMaximizeButton->setText(gMaximizeText);
  mMaximizeButton->setToolTip(maximized ? tr("Restore") : tr("Maximize"));
}
