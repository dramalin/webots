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

#ifndef WB_WIZARD_STEP_INDICATOR_HPP
#define WB_WIZARD_STEP_INDICATOR_HPP

//
// Description: row of numbered steps shown at the top of every page of a wizard in the Fluent themes
//

#include <QtWidgets/QWidget>

class QWizard;

class WbWizardStepIndicator : public QWidget {
  Q_OBJECT

public:
  WbWizardStepIndicator(QWizard *wizard, QWidget *parent);
  virtual ~WbWizardStepIndicator() {}

  // adds a step indicator above the content of every page of the wizard
  static void install(QWizard *wizard);

  QSize sizeHint() const override;
  QSize minimumSizeHint() const override;

protected:
  void paintEvent(QPaintEvent *event) override;

private:
  // the visited pages, then the pages the current choices lead to: the pages the path skips are left out
  QList<int> stepIds() const;
  void refresh();

  QWizard *mWizard;
};

#endif
