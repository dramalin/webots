# Fluent icons

Renders the icon sets of the Fluent Dark and Fluent Light themes from [Fluent UI System Icons](https://github.com/microsoft/fluentui-system-icons) (MIT License, see `LICENSE`).

Run from `scripts/fluent_icons`:

```sh
npm ci && node generate.mjs
```

The script writes 128×128 PNG files into four folders of `resources/icons`, each with a copy of `LICENSE`:

| Folder | Glyphs |
|---|---|
| `fluent_on_dark` | white (`#FFFFFF`) |
| `fluent_on_dark_disabled` | white at 40% opacity |
| `fluent_on_light` | near-black (`#1B1B1B`) |
| `fluent_on_light_disabled` | near-black at 40% opacity |

`icon_map.json` maps each Webots icon name (the PNG file name without `.png`) to a Fluent icon name, using its 20 px `regular` SVG.
An entry can also be an object, `{ "icon": "<fluent name>", "style": "filled", "color": "#E81123" }`, to use the `filled` style or another colour:

- `"color": "#RRGGBB"` is a fixed colour in both themes (used for the red recording-state icons);
- `"color": "onAccent"` is the text colour on the accent fill, `#003A57` on dark and `#FFFFFF` on light (used for `checkboxCheckmark`, drawn on the accent-filled checked checkbox, and the `*_on_accent` play, pause and fast glyphs);
- `"color": "accent"` is the accent colour, `#60CDFF` on dark and `#005FB8` on light (used for the tree-branch hover glyphs).

The script stops with an error if a mapped Fluent icon does not exist.

`tests/sources/test_fluent_icons.py` checks that the folders hold every icon the GUI loads.
