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

#ifndef WB_FLUENT_STYLE_HPP
#define WB_FLUENT_STYLE_HPP

//
// Description: state of the Fluent themes, detected once at startup from the loaded theme,
//              and helpers for the Fluent-only layout
//

class QDialog;

class WbFluentStyle {
public:
  static bool isEnabled();
  static void setEnabled(bool enabled);

  // true for Fluent Dark, false for Fluent Light
  static bool isDark();
  static void setDark(bool dark);

  // applies the Fluent dialog layout; does nothing when a Fluent theme is not loaded
  static void decorateDialog(QDialog *dialog);

private:
  WbFluentStyle() {}

  static bool cIsEnabled;
  static bool cIsDark;
};

#endif
