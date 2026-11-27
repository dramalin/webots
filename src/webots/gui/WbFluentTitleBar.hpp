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

#ifndef WB_FLUENT_TITLE_BAR_HPP
#define WB_FLUENT_TITLE_BAR_HPP

//
// Description: title bar of the main window in the Fluent layout on Windows: app icon, menu bar and caption buttons.
//              It holds no platform code: WbMainWindow handles the native window messages.
//

#include <QtWidgets/QWidget>

class QMenuBar;
class QToolButton;

class WbFluentTitleBar : public QWidget {
  Q_OBJECT

public:
  WbFluentTitleBar(QMenuBar *menuBar, QWidget *parent);

  // in this widget's coordinates
  QRect maximizeButtonGeometry() const;
  bool isDragArea(const QPoint &localPos) const;

  // shows the maximize or the restore glyph
  void setMaximized(bool maximized);

signals:
  void minimizeClicked();
  void maximizeClicked();
  void closeClicked();

private:
  QMenuBar *mMenuBar;
  QToolButton *mMinimizeButton, *mMaximizeButton, *mCloseButton;
  QString mIconsFamily;  // font of the caption glyphs, empty when the text fallback is used
};

#endif
