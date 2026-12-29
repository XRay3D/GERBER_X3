# Gerber

The **Gerber X3** plugin opens printed circuit board layer files in the Gerber
format (RS-274X, including X2 attributes and X3 components). It builds the
copper of the layer from the file: aperture flashes, tracks and regions are
merged into one area, with polarity taken into account. This copper is then used
to create toolpaths: profile, pocket, thermal relief, drilling and others, see
[Operations](help:gcode/index.md).

What the plugin supports:

- standard apertures, aperture macros, block apertures, regions, step and
  repeat, polarity and layer transformations — for details, see
  [Format support](format.md);
- the side of the layer from the `.FileFunction` attribute or the file name;
- three view modes: copper, aperture paths, components;
- X3 components on the canvas and in a separate window, see
  [Components](components.md);
- a list of X2 nets with highlighting on the canvas, see [Netlist](netlist.md).

## Opening a file

1. Choose **File → Open...** (`Ctrl+O`) and select one or more files. The type
   list has the **Gerber (\*.gbr)** filter, but the extension does not matter.
   You can also drag files onto the canvas with the mouse.
2. The file appears in the file tree in the **Gerber Files** folder, and its
   copper appears on the canvas.

The format is detected from the contents: a Gerber file is a file with the
coordinate format command `%FS…X..Y..*%`. This is why a Gerber file with any
extension (`.gtl`, `.gbl`, `.art`, `.pho`…) opens in the same way as `.gbr`.

If the file is already open, the program asks whether to read it again. When a
file changes on disk, the program itself offers to reload it; for details, see
the [GGEasy](help:ggeasy/index.md) help.

A layer without a single graphical object (for example, an empty paste layer from
KiCad that has only a header) is not added to the project. This is not an
error.

![File tree with the Gerber Files folder](images/gerber-tree.png)

### Layer side

The **Side** column (**Top** / **Bottom**) is set when the file is opened:

1. If the file has a `%TF.FileFunction` attribute with a side (`Top`/`Bot`), that
   side is used.
2. Otherwise, if the file name contains `bot` (in any case), it is **Bottom**.
3. Otherwise, if the extension starts with `.gb` but is not `.gbr` (`.GBL`,
   `.GBO`, `.GBS`…), it is **Bottom**.
4. In all other cases it is **Top**.

You can change the side by hand by clicking the **Side** cell.

### Board thickness

If there is a `.gbrjob` job file next to the layer (KiCad, for example, writes
one), the program reads the board and copper thickness from it and suggests it in
the [G-code properties](help:gcode/properties.md#thickness-from-the-open-files).
You do not need to open the job file itself.

### Parsing errors

If the plugin does not understand a line, it skips the line and continues. It
also skips an object drawn with an aperture that does not exist, or an invalid
macro primitive: one such object does not discard the whole layer. Everything
skipped is recorded in the program log.

If the file cannot be parsed at all (it is empty or unreadable), the program
shows an error message with the file name.

You can cancel the parsing of a large file in the loading window.

## View mode
![The same layer in three views: normal, aperture paths, components](images/gerber-types.png)

The **Type** column in the file tree sets what is shown on the canvas.
Double-click the cell to open the list. It contains only the views for which the
file has data.

| View | Icon | What it shows |
|---|---|---|
| **Normal** | colored square | The copper of the layer: filled polygons after all objects are merged, with polarity taken into account |
| **Aperture paths** | square with the letter **A** | Only the center lines of the tracks and the contours of the regions, without width and without pads |
| **Components** | square with the letter **C** | X3 components: body, reference point, pins and labels, see [Components](components.md) |

When a file is opened, the view is chosen automatically: **Components** if the
file has X3 components; otherwise **Normal**; if there is no copper,
**Aperture paths**. The board outline layer (`.FileFunction,Profile`) is always
opened as **Aperture paths**.

The tooltip of a copper polygon shows the names of the X2 nets that are part of
it. If there is more than one net, the first line is “⚠ Short circuit:”: the
copper of different nets has merged, which is a short circuit on the board. The
tooltip of an aperture path shows the name of its net.

## Color

Layers without a color of their own get different hues from around the color
wheel, so that neighboring layers are easy to tell apart. The colors are
recalculated when the number of layers changes.

To set your own color, use **Change color** in the context menu of the layer. A
color set in this way is saved in the project and no longer changes
automatically.

## Layer context menu

Right-click the file in the tree:

| Item | Action |
|---|---|
| **Hide other** | Leaves only this file on the canvas. Double-clicking the file name does the same |
| **Show source** | A window with the file text and syntax highlighting. The text is shown already split into commands, one per line |
| **Show Components** | The components window, see [Components](components.md). The item is present only if the file has X3 components |
| **Show Netlist** | The list of nets, see [Netlist](netlist.md). The item is present only if the file has X2 nets (`%TO.N`) |
| **Change color** | Layer color selection, see [Color](#color) |
| **Close** | Closes the file |

The items below these are common to all files: **Transform** (rotation, translation and
scale of one or more selected files) and, if several rows are selected,
**Delete Selected**. They are described in the [GGEasy](help:ggeasy/index.md)
help.

The context menu of the **Gerber Files** folder has a **Close All Files** item:
after you confirm, all open files are closed.

## Settings
<!-- help-widget: SettingsDialog/tabGerber -->

**Service → Settings**, the **Gerber X3** tab, the **Gerber** group.

| Field | What it sets |
|---|---|
| **Skip duplicates** | In the **Aperture paths** view, identical paths (the same vertices and arcs to within 1 µm) are shown once. Applies to files opened after the setting is changed |

![The Gerber X3 tab in the Settings window](images/gerber-settings.png)
