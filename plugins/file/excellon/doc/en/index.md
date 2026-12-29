# Excellon

The **Excellon** plugin opens drill files in the Excellon (NC Drill) format:
holes and routed slots with their tool diameters. The opened file is the
source for [drilling](help:gcdrill/index.md) and other operations.

## Opening a file

1. Choose **File → Open...** (`Ctrl+O`) and select the files. The type list has
   the **Excellon (\*.exc \*.drl)** filter, but the extension does not matter.
   You can also drag files onto the canvas with the mouse.
2. The file appears in the file tree in the **Excellon** folder, and its holes
   appear on the canvas.

The format is detected from the contents: an Excellon file is a file with a
tool selection line `T<number>` (for example, `T01C0.8`) or a comment with the
word `Holesize`. The plugin does not take `.dxf` files.

A file without any holes is not added to the project.

![Opened drill file](images/excellon-scene.png)

## How the file is read

To convert the numbers in the file to millimeters, three things are needed:
the units (inches or millimeters), which zeros are omitted, and how many
integer and decimal digits a number has. The plugin gets them as follows:

1. First, the default values from the settings, see [Settings](#settings).
2. Then, what the file itself says: the `METRIC`/`INCH` header with `LZ`/`TZ`
   and a `000.000` template, the `M71`/`M72` commands, the `FILE_FORMAT=…`
   comment. For details, see [Format support](format.md).

If the file does not specify the format or specifies it incorrectly, the holes
end up in the wrong places or at the wrong scale. In this case, correct the
format by hand in the [Excellon Format](#excellon-format-window) window.

The format does not affect coordinates with a decimal point: they are read as
they are, and only the units matter.

## File tree

An Excellon file has two columns in the tree:

- the check box next to the name shows or hides the holes on the canvas;
- **Side** is **Top** or **Bottom**; double-click to change it.

An Excellon file has no view mode (the **Type** column) and no color choice.

## Context menu

| Item | Action |
|---|---|
| **Hide other** | Leaves only this file on the canvas. Double-clicking the file name does the same |
| **Show source** | A window with the file text and syntax highlighting |
| **Edit Format** | The [Excellon Format](#excellon-format-window) window. While the window is open, the menu does not have this item |
| **Close** | Closes the file |

The items common to all files (**Transform** and others) are described in the
[GGEasy](help:ggeasy/index.md) help. The menu of the **Excellon** folder has
**Close All Files**.

## Excellon Format window
<!-- help-widget: Excellon::FormatDialog -->
![Format window on top of the main window](images/excellon-format.png)

Opens with **Edit Format** in the context menu of the file. The window title is
the file name. The window is not modal and stays on top of the others: you can
change the parameters and see the result on the canvas right away.

Every change is applied to the file at once: the holes are recalculated from the
original numbers in the file, and the view is fitted to the window.

| Field | What it sets |
|---|---|
| **Units** — **Inches** / **Millimeters** | The units of the coordinates and diameters |
| **Zeroes** — **Leading** / **Trailing** | Which zeros are present in a number without a decimal point. **Leading** (LZ): leading zeros are included and trailing zeros are omitted, so the missing digits are added on the right. **Trailing** (TZ): trailing zeros are included and leading zeros are omitted, so the digits are added on the left |
| **Format** — two numbers separated by “:” | The number of integer and decimal digits, 1…8 each |
| **Offset** → **Align by selected** | Moves the file so that the selected hole is placed at the center of the selected pad of another file. Select one hole and one pad on the canvas (with `Ctrl`); it is easier to select the pad in the **Aperture paths** view, where each flash is a separate item. **Cancel** also undoes the move |
| **Set as default** | Saves the current units, zeros and format as the default values for the next files; these are the same values as on the settings tab |

- **OK** keeps the new format for the file; it is saved in the project.
- **Cancel** or closing the window restores the format that was set before the
  window was opened.

Tip: if the hole pattern is 10, 100… times larger or smaller than it should be,
the problem is in **Format** or **Zeroes**; if it is off by a factor of 25.4,
the problem is in **Units**.

## Settings
<!-- help-widget: SettingsDialog/tabExcellon -->

**Service → Settings**, the **Excellon** tab, the **Default values** group.
It has the same fields as the format window: **Units**, **Zeroes**,
**Format**. Every new file gets these values before it is read; anything
specified in the file itself overrides them.

The **Set as default** button in the format window writes to the same place.

![The Excellon tab in the Settings window](images/excellon-settings.png)

## From the command line

The `excellon-format` command sets the number format of a drill file — the same as the [Excellon Format window](#excellon-format-window):

```
GGEasy --batch board.drl \
  -c "excellon-format units=mm zeros=leading integer=3 decimal=3" \
  -c "drilling file=board.drl depth=board" \
  -c "save-gcode out"
```

The parameters: the units `units`, which zeros are written `zeros`, the number of digits before and after the point `integer` and `decimal`. Only the named ones change. If there are several drill files, the one you need is named in `file`.

`GGEasy --help excellon-format` prints the full list of parameters with the allowed values. How commands are written and how they end is described in [Command line](help:ggeasy/cli.md#script-commands).
