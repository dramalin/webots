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

// Renders the Fluent icon sets of Webots (resources/icons/fluent_on_*) from Fluent UI System Icons.
// Usage, from scripts/fluent_icons: npm ci && node generate.mjs

import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {Resvg} from '@resvg/resvg-js';

const scriptFolder = path.dirname(fileURLToPath(import.meta.url));
const iconsFolder = path.join(scriptFolder, 'node_modules', '@fluentui', 'svg-icons', 'icons');
const outputFolder = path.resolve(scriptFolder, '..', '..', 'resources', 'icons');
const licenseFile = path.join(scriptFolder, 'LICENSE');
const iconSize = 128;
const disabledOpacity = 0.4;
// color: the glyph colour; onAccent: the text colour on the accent fill (check mark, play buttons); accent: the accent colour (hover glyphs)
const themes = [
  {folder: 'fluent_on_dark', color: '#FFFFFF', onAccent: '#003A57', accent: '#60CDFF'},
  {folder: 'fluent_on_light', color: '#1B1B1B', onAccent: '#FFFFFF', accent: '#005FB8'}
];
const colorRoles = ['onAccent', 'accent'];

const iconMap = JSON.parse(fs.readFileSync(path.join(scriptFolder, 'icon_map.json'), 'utf8'));

function resolveEntry(webotsName, entry) {
  const spec = typeof entry === 'string' ? {icon: entry} : entry;
  const style = spec.style || 'regular';
  const svgPath = path.join(iconsFolder, `${spec.icon}_20_${style}.svg`);
  if (!fs.existsSync(svgPath))
    throw new Error(`icon_map.json: "${webotsName}" maps to "${spec.icon}" (${style}), but ${svgPath} does not exist`);
  if (spec.color !== undefined && !/^#[0-9A-Fa-f]{6}$/.test(spec.color) && !colorRoles.includes(spec.color))
    throw new Error(`icon_map.json: "${webotsName}" has color "${spec.color}", expected #RRGGBB or one of ${colorRoles}`);
  return {svg: fs.readFileSync(svgPath, 'utf8'), color: spec.color};
}

function themeColor(theme, color) {
  if (color === undefined)
    return theme.color;
  return colorRoles.includes(color) ? theme[color] : color;
}

function colorize(svg, color, opacity) {
  if (!/^<svg\b/.test(svg))
    throw new Error('unexpected SVG content');
  const attributes = ` fill="${color}"` + (opacity < 1 ? ` opacity="${opacity}"` : '');
  return svg.replace(/^<svg\b/, `<svg${attributes}`);
}

function render(svg) {
  const resvg = new Resvg(svg, {fitTo: {mode: 'width', value: iconSize}, font: {loadSystemFonts: false}});
  return resvg.render().asPng();
}

// Resolve every entry first so that a missing glyph fails before anything is written.
const entries = Object.entries(iconMap).map(([webotsName, entry]) => [webotsName, resolveEntry(webotsName, entry)]);

for (const theme of themes) {
  for (const [suffix, opacity] of [['', 1], ['_disabled', disabledOpacity]]) {
    const folder = path.join(outputFolder, theme.folder + suffix);
    fs.rmSync(folder, {recursive: true, force: true});
    fs.mkdirSync(folder, {recursive: true});
    for (const [webotsName, {svg, color}] of entries)
      fs.writeFileSync(path.join(folder, `${webotsName}.png`), render(colorize(svg, themeColor(theme, color), opacity)));
    fs.copyFileSync(licenseFile, path.join(folder, 'LICENSE'));
    console.log(`${path.relative(process.cwd(), folder)}: ${entries.length} icons`);
  }
}
