#!/usr/bin/env python

# Copyright 1996-2024 Cyberbotics Ltd.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     https://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""Test the Fluent Dark and Fluent Light theme files."""
import unittest
import os
import re

WEBOTS_HOME = os.path.normpath(os.environ['WEBOTS_HOME'])
RESOURCES = os.path.join(WEBOTS_HOME, 'resources')
THEMES = {
    'dark': os.path.join(RESOURCES, 'webots_fluent_dark.qss'),
    'light': os.path.join(RESOURCES, 'webots_fluent_light.qss'),
}
FLUENT_OBJECT_NAMES = [
    '#fluentToolBarArea',
    '#fluentSegment',
    'QToolButton#fluentAccentButton',
    '#fluentCard',
    '#fluentDialogFooter',
    '#fluentDialogTitle',
    '#fluentMessageTitle',
    '#fluentMessageIcon',
    'WbWizardStepIndicator',
    '#fluentTitleBar',
    'QToolButton#fluentCaptionButton',
    'QToolButton#fluentCloseButton',
]
# Selectors that only one theme needs. Fluent Light: the empty custom-colour swatches of QColorDialog get a darker stroke
# to be visible on the light background; Fluent Dark keeps their default stroke.
LIGHT_ONLY_SELECTORS = {'QColorDialog QWidget:pressed', 'QColorDialog QPushButton:pressed'}
COLOR_PROPERTIES = [
    # WbTextBuffer
    'apiColor', 'commentColor', 'keywordColor', 'numberColor', 'preprocessorColor', 'quotationColor',
    'gutterBackgroundColor', 'gutterForegroundColor',
    # WbTreeView
    'defaultColor', 'modifiedColor',
    # WbNewVersionDialog
    'backgroundColor',
    # WbSplashScreen
    'backgroundGradientStartColor', 'backgroundGradientEndColor', 'companyColor', 'taglineColor', 'versionColor',
    'loadingColor',
]


def read_file(path):
    with open(path, encoding='utf-8') as file:
        return file.read()


def strip_comments(text):
    return re.sub(r'/\*.*?\*/', '', text, flags=re.DOTALL)


def selectors(text):
    """Return the normalised selector text of every rule."""
    return {' '.join(selector.split()) for selector in re.findall(r'([^{}]+)\{', strip_comments(text))}


class TestFluentThemes(unittest.TestCase):
    """Unit test of the Fluent theme files."""

    def setUp(self):
        """Read the two Fluent themes."""
        self.themes = {name: read_file(path) for name, path in THEMES.items()}

    def test_themes_have_same_selectors(self):
        """Fluent Dark and Fluent Light style the same selectors: a rule added to one theme is added to the other."""
        dark_selectors = selectors(self.themes['dark'])
        light_selectors = selectors(self.themes['light']) - LIGHT_ONLY_SELECTORS
        self.assertFalse(dark_selectors - light_selectors,
                         msg='Only Fluent Dark styles: %s' % sorted(dark_selectors - light_selectors))
        self.assertFalse(light_selectors - dark_selectors,
                         msg='Only Fluent Light styles: %s' % sorted(light_selectors - dark_selectors))

    def test_theme_headers_and_properties(self):
        """The theme name and the icon folders are set."""
        for name, text in self.themes.items():
            title = name.capitalize()
            self.assertEqual(text.splitlines()[0], '/* theme-name: Fluent %s */' % title)
            body = strip_comments(text)
            self.assertIn('qproperty-enabledIconPath: "icons/fluent_on_%s";' % name, body)
            self.assertIn('qproperty-disabledIconPath: "icons/fluent_on_%s_disabled";' % name, body)
            self.assertIn('qproperty-newVersionIconPath: "icons/fluent_on_%s";' % name, body)
            self.assertIn('qproperty-coreIconPath: "icons/core";', body)

    def test_themes_use_palette(self):
        """Each theme uses its Fluent palette and not the old window background."""
        dark = strip_comments(self.themes['dark']).upper()
        for color in ['#202020', '#272727', '#2C2C2C', '#60CDFF', '#003A57', '#1C1C1C']:
            self.assertIn(color, dark)
        self.assertNotRegex(dark, r'BACKGROUND(-COLOR)?:\s*#444\b')
        light = strip_comments(self.themes['light']).upper()
        for color in ['#F3F3F3', '#F9F9F9', '#FFFFFF', '#005FB8', '#1B1B1B']:
            self.assertIn(color, light)
        for name, text in self.themes.items():
            body = strip_comments(text).upper()
            for old_color in ['#9B93FF', '#308CC6', 'DIMGREY']:
                self.assertNotIn(old_color, body, msg='Fluent %s still uses %s' % (name, old_color))

    def test_themes_style_fluent_object_names(self):
        """The object names that the Fluent layout sets are styled in both themes."""
        for name, text in self.themes.items():
            all_selectors = ' '.join(selectors(text))
            for object_name in FLUENT_OBJECT_NAMES:
                self.assertRegex(all_selectors, re.escape(object_name) + r'(?![A-Za-z])',
                                 msg='Fluent %s does not style %s' % (name, object_name))

    def test_themes_set_color_properties(self):
        """Every Q_PROPERTY(QColor) of the GUI is set in both themes."""
        for name, text in self.themes.items():
            body = strip_comments(text)
            for color_property in COLOR_PROPERTIES:
                self.assertIn('qproperty-%s:' % color_property, body,
                              msg='Fluent %s does not set %s' % (name, color_property))

    def test_themes_syntax(self):
        """Comments are closed and braces balance, without nesting."""
        for name, text in self.themes.items():
            self.assertEqual(text.count('/*'), text.count('*/'), msg='Fluent %s has an unclosed comment' % name)
            depth = 0
            for character in strip_comments(text):
                if character == '{':
                    depth += 1
                elif character == '}':
                    depth -= 1
                self.assertIn(depth, (0, 1), msg='Fluent %s has unbalanced or nested braces' % name)
            self.assertEqual(depth, 0, msg='Fluent %s has an unclosed rule' % name)

    def test_main_window_uses_window_color(self):
        """The main window background rule comes after the layer-coloured QWidget rule, which would hide it."""
        window_colors = {'dark': '#202020', 'light': '#F3F3F3'}
        for name, text in self.themes.items():
            rules = [(' '.join(selector.split()), body)
                     for selector, body in re.findall(r'([^{}]+)\{([^}]*)\}', strip_comments(text))]
            selector_lists = [[part.strip() for part in selector.split(',')] for selector, _ in rules]
            widget_index = selector_lists.index(['QWidget'])
            main_window_backgrounds = [index for index, (parts, (_, body)) in enumerate(zip(selector_lists, rules))
                                       if 'WbMainWindow' in parts and re.search(r'\bbackground\s*:', body)]
            self.assertTrue(main_window_backgrounds, msg='Fluent %s sets no WbMainWindow background' % name)
            last = main_window_backgrounds[-1]
            self.assertGreater(last, widget_index, msg='Fluent %s: QWidget overrides WbMainWindow' % name)
            self.assertIn('background: %s;' % window_colors[name], rules[last][1])

    def test_caption_buttons_use_icon_font(self):
        """The caption buttons name the icon font in the style sheet: the QToolButton font-family of the theme overrides
        setFont(), and a CJK fallback font shows the private-use caption glyphs as unrelated characters."""
        for name, text in self.themes.items():
            rules = {' '.join(selector.split()): body
                     for selector, body in re.findall(r'([^{}]+)\{([^}]*)\}', strip_comments(text))}
            body = rules.get('QToolButton#fluentCaptionButton, QToolButton#fluentCloseButton', '')
            self.assertRegex(body, r'font-family:\s*"Segoe Fluent Icons",\s*"Segoe MDL2 Assets"',
                             msg='Fluent %s does not set the icon font of the caption buttons' % name)

    def test_themes_icon_urls_exist(self):
        """Every icon a theme references exists in the Fluent icon folders of that theme."""
        folders = {'dark': 'fluent_on_dark', 'light': 'fluent_on_light'}
        for name, text in self.themes.items():
            for kind, icon in re.findall(r'url\((enabledIcons|disabledIcons|newVersionIconPath):([^)]+)\)', text):
                folder = folders[name] + ('_disabled' if kind == 'disabledIcons' else '')
                self.assertTrue(os.path.isfile(os.path.join(RESOURCES, 'icons', folder, icon)),
                                msg='Fluent %s references a missing icon: %s/%s' % (name, folder, icon))


if __name__ == '__main__':
    unittest.main()
