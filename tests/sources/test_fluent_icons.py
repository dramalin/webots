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

"""Test that the Fluent icon sets provide every icon the GUI loads."""
import unittest
import os
import glob
import re

from PIL import Image

WEBOTS_HOME = os.path.normpath(os.environ['WEBOTS_HOME'])
ICONS_PATH = os.path.join(WEBOTS_HOME, 'resources', 'icons')
NODE_CATEGORY_ICONS = [
    'node_robot.png', 'node_device.png', 'node_light.png', 'node_solid.png',
    'node_geometry.png', 'node_appearance.png', 'node_joint.png', 'node_world.png'
]
MINIMUM_ICON_SIZE = 64
# glyphs drawn on the accent fill of the Fluent toolbar play buttons
ON_ACCENT_ICONS = ['real_time_button_on_accent.png', 'pause_button_on_accent.png', 'fast_button_on_accent.png']
# the check mark is drawn on the accent-filled checked checkbox, so it takes the theme's text-on-accent colour
CHECKMARK_COLORS = {'fluent_on_dark': (0x00, 0x3A, 0x57), 'fluent_on_light': (0xFF, 0xFF, 0xFF)}
# the tree-branch hover glyphs take the accent colour of the theme
ACCENT_COLORS = {'fluent_on_dark': (0x60, 0xCD, 0xFF), 'fluent_on_light': (0x00, 0x5F, 0xB8)}


class TestFluentIcons(unittest.TestCase):
    """Unit test of the Fluent icon sets."""

    def setUp(self):
        """Gather the icon names loaded through the enabledIcons: and disabledIcons: search paths."""
        sources = glob.glob(os.path.join(WEBOTS_HOME, 'src', 'webots', '**', '*.cpp'), recursive=True)
        # Fluent Dark is the base of the Fluent themes, stylesheet.*.qss apply to every theme
        style_sheets = [os.path.join(WEBOTS_HOME, 'resources', 'webots_fluent_dark.qss')] + \
            glob.glob(os.path.join(WEBOTS_HOME, 'resources', 'stylesheet.*.qss'))
        self.enabledNames = set(NODE_CATEGORY_ICONS + ON_ACCENT_ICONS)
        self.disabledNames = set()
        for path in sources:
            with open(path, encoding='utf-8') as file:
                content = file.read()
            self.enabledNames.update(re.findall(r'enabledIcons:([A-Za-z0-9_\-]+\.png)', content))
            self.disabledNames.update(re.findall(r'disabledIcons:([A-Za-z0-9_\-]+\.png)', content))
        for path in style_sheets:
            with open(path, encoding='utf-8') as file:
                content = file.read()
            self.enabledNames.update(re.findall(r'url\((?:enabledIcons|newVersionIconPath):([^)]+)\)', content))
            self.disabledNames.update(re.findall(r'url\(disabledIcons:([^)]+)\)', content))
        self.assertIn('node.png', self.enabledNames)
        self.assertIn('proto.png', self.enabledNames)
        self.assertIn('field.png', self.enabledNames)
        self.assertIn('checkboxCheckmark.png', self.enabledNames)
        self.disabledNames.update(ON_ACCENT_ICONS)

    def test_icon_sets_complete(self):
        """Test that each Fluent icon folder has every required icon, a licence and well-formed PNG files."""
        folders = {
            'fluent_on_dark': self.enabledNames,
            'fluent_on_light': self.enabledNames,
            'fluent_on_dark_disabled': self.disabledNames,
            'fluent_on_light_disabled': self.disabledNames
        }
        for folder, required_names in folders.items():
            folder_path = os.path.join(ICONS_PATH, folder)
            self.assertTrue(os.path.isdir(folder_path), msg='Missing icon folder "%s".' % folder_path)
            missing = sorted(name for name in required_names if not os.path.isfile(os.path.join(folder_path, name)))
            self.assertFalse(missing, msg='Icons missing in "%s": %s' % (folder, ', '.join(missing)))
            license_path = os.path.join(folder_path, 'LICENSE')
            self.assertTrue(os.path.isfile(license_path), msg='Missing LICENSE in "%s".' % folder)
            with open(license_path, encoding='utf-8') as file:
                self.assertIn('MIT License', file.read(), msg='LICENSE of "%s" is not the MIT License.' % folder)
            for path in glob.glob(os.path.join(folder_path, '*.png')):
                with Image.open(path) as image:
                    width, height = image.size
                self.assertEqual(width, height, msg='Icon "%s" is not square.' % path)
                self.assertGreaterEqual(width, MINIMUM_ICON_SIZE, msg='Icon "%s" is smaller than %d px.' %
                                        (path, MINIMUM_ICON_SIZE))

    def test_checkmark_on_accent_color(self):
        """Test that the checkbox check mark is drawn in the text-on-accent colour of each theme."""
        for folder, color in CHECKMARK_COLORS.items():
            with Image.open(os.path.join(ICONS_PATH, folder, 'checkboxCheckmark.png')) as image:
                opaque_colors = {pixel[:3] for pixel in image.convert('RGBA').getdata() if pixel[3] == 255}
            self.assertEqual(opaque_colors, {color}, msg='Wrong check mark colour in "%s".' % folder)

    def test_accent_colored_icons(self):
        """Test that the hover glyphs and the on-accent glyphs use the right theme colours."""
        for folder, color in ACCENT_COLORS.items():
            for name in ['tree_branch_closed_hover.png', 'tree_branch_open_hover.png']:
                with Image.open(os.path.join(ICONS_PATH, folder, name)) as image:
                    opaque_colors = {pixel[:3] for pixel in image.convert('RGBA').getdata() if pixel[3] == 255}
                self.assertEqual(opaque_colors, {color}, msg='Wrong colour of "%s" in "%s".' % (name, folder))
            for name in ON_ACCENT_ICONS:
                with Image.open(os.path.join(ICONS_PATH, folder, name)) as image:
                    opaque_colors = {pixel[:3] for pixel in image.convert('RGBA').getdata() if pixel[3] == 255}
                self.assertEqual(opaque_colors, {CHECKMARK_COLORS[folder]},
                                 msg='Wrong colour of "%s" in "%s".' % (name, folder))


if __name__ == '__main__':
    unittest.main()
