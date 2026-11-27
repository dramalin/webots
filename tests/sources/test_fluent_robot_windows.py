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

"""Test that the robot windows get the Fluent styles only when the page is given a Fluent theme."""
import unittest
import os
import re
import subprocess

WEBOTS_HOME = os.path.normpath(os.environ['WEBOTS_HOME'])
GENERIC_DIRECTORY = 'resources/projects/plugins/robot_windows/generic'
FLUENT_SCOPE = 'html[data-theme^="fluent"]'
# Last upstream commit before the Fluent work: the robot windows are compared with their state there.
BASE_COMMIT = '20bf9e65c'
# Project windows are served from the installation directory (/~WEBOTS_HOME/projects/...) or from the project's plugins
# folder (/robot_windows/<name>/...); only a webots:// URL, which the server rewrites, reaches the generic files from both.
PROJECT_PREFIX = 'webots://resources/projects/plugins/robot_windows/generic/'

# Style sheets of robot windows that may hold Fluent overrides next to their original rules.
ROBOT_WINDOW_STYLE_SHEETS = [
    GENERIC_DIRECTORY + '/generic.css',
    'projects/humans/c3d/plugins/robot_windows/c3d_viewer_window/c3d_viewer_window.css',
    'projects/robots/gctronic/e-puck/plugins/robot_windows/e-puck/e-puck.css',
    'projects/robots/mobsya/thymio/plugins/robot_windows/thymio2/thymio2.css',
    'projects/samples/howto/custom_robot_window/plugins/robot_windows/custom_robot_window/custom_robot_window.css',
    'projects/samples/robotbenchmark/include/tabs.css',
    'projects/vehicles/plugins/robot_windows/automobile/automobile.css'
]

FLUENT_TAGS = [
    '<link rel="stylesheet" type="text/css" href="{prefix}fluent.css">',
    '<script src="{prefix}fluent_theme.js"></script>'
]


def read(relative_path):
    with open(os.path.join(WEBOTS_HOME, relative_path), 'r', encoding='utf-8') as file:
        return file.read()


def read_from_base_commit(relative_path):
    return subprocess.run(['git', 'show', BASE_COMMIT + ':' + relative_path], cwd=WEBOTS_HOME, check=True,
                          capture_output=True, text=True).stdout


def project_robot_window_pages():
    pages = []
    for root_path, _, file_names in os.walk(os.path.join(WEBOTS_HOME, 'projects')):
        relative_root_path = os.path.relpath(root_path, WEBOTS_HOME).replace(os.sep, '/')
        if '/plugins/robot_windows/' not in relative_root_path + '/':
            continue
        pages.extend(relative_root_path + '/' + file_name for file_name in file_names if file_name.endswith('.html'))
    return sorted(pages)


def without_lines(text, removed_lines):
    """Return the text without the lines that, stripped, are in removed_lines."""
    return '\n'.join(line for line in text.split('\n') if line.strip() not in removed_lines)


def top_level_rules(css):
    """Return the (prelude, block) pairs of the top-level rules of a style sheet without comments."""
    css = re.sub(r'/\*.*?\*/', '', css, flags=re.DOTALL)
    rules = []
    depth = 0
    start = 0
    prelude_end = 0
    for index, character in enumerate(css):
        if character == '{':
            if depth == 0:
                prelude_end = index
            depth += 1
        elif character == '}':
            depth -= 1
            if depth == 0:
                rules.append((css[start:prelude_end].strip(), css[start:index + 1]))
                start = index + 1
    return rules


def is_fluent_scoped(prelude):
    return all(selector.strip().startswith(FLUENT_SCOPE) for selector in prelude.split(','))


def without_fluent_rules(css):
    """Return the style sheet's rules outside the Fluent scope, one normalized rule per entry."""
    return [re.sub(r'\s+', ' ', block).strip() for prelude, block in top_level_rules(css) if not is_fluent_scoped(prelude)]


class TestFluentRobotWindows(unittest.TestCase):
    """Unit test of the Fluent styles shared by the robot windows."""

    def test_fluent_css_scoped(self):
        """Test that every selector of fluent.css only applies under a Fluent theme."""
        rules = top_level_rules(read(GENERIC_DIRECTORY + '/fluent.css'))
        self.assertTrue(rules, msg='fluent.css has no rule.')
        for prelude, _ in rules:
            self.assertTrue(is_fluent_scoped(prelude),
                            msg='Selector "%s" of fluent.css is not scoped under %s.' % (prelude, FLUENT_SCOPE))

    def test_robot_windows_link_fluent(self):
        """Test that the generic and the project robot windows load fluent.css and fluent_theme.js in their head."""
        pages = [(GENERIC_DIRECTORY + '/generic.html', '')]
        project_pages = project_robot_window_pages()
        self.assertEqual(len(project_pages), 19, msg='Unexpected number of project robot windows: %s' % project_pages)
        for page in project_pages:
            pages.append((page, PROJECT_PREFIX))
        for page, prefix in pages:
            content = read(page)
            head = content[:content.index('</head>')]
            positions = []
            for tag in FLUENT_TAGS:
                tag = tag.format(prefix=prefix)
                self.assertIn(tag, head, msg='"%s" does not load "%s" in its head.' % (page, tag))
                positions.append(head.index(tag))
            if page.endswith('/generic.html'):
                continue
            for style_sheet in re.finditer(r'<link [^>]*stylesheet[^>]*>|<style', head):
                if 'fluent.css' not in style_sheet.group(0):
                    self.assertLess(max(positions), style_sheet.start(),
                                    msg='"%s" loads its own styles before the Fluent ones.' % page)

    def test_generic_without_theme_unchanged(self):
        """Test that, outside the Fluent scope, the robot-window style sheets and pages are as before the Fluent work."""
        try:
            read_from_base_commit(ROBOT_WINDOW_STYLE_SHEETS[0])
        except subprocess.CalledProcessError:
            self.skipTest('Commit %s is not available (shallow clone?).' % BASE_COMMIT)
        for style_sheet in ROBOT_WINDOW_STYLE_SHEETS:
            self.assertEqual(without_fluent_rules(read(style_sheet)), without_fluent_rules(read_from_base_commit(style_sheet)),
                             msg='"%s" changes rules outside the Fluent scope.' % style_sheet)
        pages = [(GENERIC_DIRECTORY + '/generic.html', '')]
        pages += [(page, PROJECT_PREFIX) for page in project_robot_window_pages()]
        for page, prefix in pages:
            tags = [tag.format(prefix=prefix) for tag in FLUENT_TAGS]
            self.assertEqual(without_lines(read(page), tags), without_lines(read_from_base_commit(page), tags),
                             msg='"%s" changes more than adding the Fluent tags.' % page)


if __name__ == '__main__':
    unittest.main()
