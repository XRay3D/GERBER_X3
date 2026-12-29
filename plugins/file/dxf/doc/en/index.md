# DXF

The **DXF** plugin opens AutoCAD DXF drawings (text format): a board
outline, parts to be milled, labels, holes. The geometry is sorted by the
layers of the drawing; you can show or hide each layer and choose whether it
is drawn as a fill or as outlines. The visible layers are the source data
for operations, see [Operations](help:gcode/index.md).

For the supported DXF entities, block insertion and projections of a 3D model,
see [Drawing entities](entities.md).

## Opening a file

1. Choose **File → Open...** (`Ctrl+O`) and select the files. The list of
   types has a **DXF (\*.dxf)** filter. You can also drag files onto the
   canvas with the mouse.
2. The file appears in the file tree in the **Dxf Files** folder, with its
   non-empty layers under it.

A file with the `.dxf` extension is always opened by this plugin. A file with
another extension is recognized by its beginning: `0` / `SECTION` / `2` / `HEADER`.
Binary DXF is not supported.

UTF-8 text is read as is; if the file is not in UTF-8, it is read as
Windows-1251.

The drawing units are taken from the `$INSUNITS` variable and converted to
millimeters: inches, feet, cm, m, mils, µm, dm. Without it (and with `0`,
“unitless”), coordinates are read as millimeters. If the drawing still comes
out the wrong size, you can correct the scale with the **Transform** item in
the tree, see [Files](help:ggeasy/files.md).

If no sections are found in the file, the program reports “No sections
found!” and the file is not opened.

![A DXF file in the tree](images/dxf-tree.png)

## Layers in the file tree

The rows of the layers are under the file row. Layers without any entities
are not shown. The layer of a 3D model view has a branch of its own, the [flat
areas of the model at each depth](entities.md#flat-areas); the check box of the view
applies to them as well.

| Column | File row | Layer row |
|---|---|---|
| Check box next to the name | Shows or hides the whole file. A hidden file remembers which layers were visible and restores them when it is shown again | Shows or hides the layer |
| Icon | — | Layer color |
| **Side** | **Top** / **Bottom**, double-click to change | — |
| **Type** | Display type for all layers at once | Display type of this layer |

When a file is opened, layer visibility is taken from the drawing: layers
that are off or frozen are hidden. The layer color is its ACI color from the
layer table.

A hidden layer does not take part in operations: only visible layers get into
the G-code program.

### Display type

Double-clicking a **Type** cell opens a list:

| Type | What it shows |
|---|---|
| **Normal** | The fill: closed contours of the layer filled with the layer color, text, hatches, polylines with width |
| **Paths** | The outlines: entity lines without thickness, including open ones |
| **Both** | Both the fill and the outlines |

What is solid and what is a hole is decided by the nesting of closed contours
within the layer: a contour inside a contour is a hole, and inside a hole it is
solid again. So a board outline with holes and cutouts drawn as separate
entities is filled correctly. Contours at different heights are a special case,
see [Depth](entities.md#depth).

Open lines give no fill and are visible only with **Paths** or **Both**. When a
file is opened, a layer that has a fill is shown as **Normal**, the others as
**Paths**. The type chosen for each layer is saved in the project.

## Context menu

### File menu

| Item | Action |
|---|---|
| **Hide other** | Leaves only this file on the canvas. Double-clicking the file name does the same |
| **Show source** | The [source text](#source-text-window) window |
| **Colorize** | Gives the non-empty layers different colors around the color wheel |
| **Layers** | The [layers](#layers-window) window. While the window is open, this item is not in the menu |
| **Header** | The [header](#header-window) window. While the window is open, this item is not in the menu |
| **Close** | Closes the file |

Items common to all files (**Transform** and others) are described in the
[GGEasy](help:ggeasy/index.md) help. The menu of the **Dxf Files** folder has
**Close All Files**.

### Layer menu

**Change color** lets you choose the layer color.

## Layers window
![The layers window](images/dxf-layers.png)

Opened with **Layers** in the file menu. The window appears over the file
tree, with the file name in its title. These are the same layer settings as in
the tree, but shown as a list of all layers of the drawing, including empty
ones. Changes are visible at once both in the tree and on the canvas.

| Column | What it shows |
|---|---|
| Layer name | On the left, in the row header |
| **Visible & color** | Visibility check box and layer color. Double-click the cell to choose a color |
| **Entity count** | How many items of the layer are on the canvas with its current display type; for an empty layer, **Empty layer** |
| **Visible type** | **Solid** (the same as **Normal** in the tree), **Paths** or **Both**. Double-click to open the list. For an empty layer, **Empty layer** |

The **Colorize** button at the top gives the non-empty layers different colors.

## Header window

Opened with **Header** in the file menu. The window title is “Section
HEADER”. It is a tree of the variables in the `HEADER` section of the drawing
(`$ACADVER`, `$EXTMIN`…): under each variable are its group codes and values.
The window is for viewing only and stays on top of the others.

## Source text window
<!-- help-widget: Dxf::SourceDialog -->

Opened with **Show source** in the file menu. The DXF text is shown as a table
of “code — value” pairs:

| Column | What it shows |
|---|---|
| **Line** | Line number in the file |
| **Type** | **Code** is a line with a group code, **Data** is a line with a value |
| **Data** | Text of the line |

Below the table:

- the number field selects the line with this number;
- the search field selects, as you type, the first line that contains the
  typed text; case is ignored;
- **Next** and **Prev** go to the next and previous such line from the current one.

## Settings
<!-- help-widget: SettingsDialog/tabDxf -->

**Service → Settings**, the **DXF** tab. The settings apply to files opened
after you change them: a file that is already open must be opened again.

### Font

The font for `TEXT` and `MTEXT`.

| Field | What it sets |
|---|---|
| **Default Font** | Font for text without a style and for styles whose font is not installed in the system. Arial by default |
| **Bold** | Bold type. Works only if **Override declared fonts in DXF** is on |
| **Italic** | Italic type. Works in the same way |
| **Override declared fonts in DXF** | All text is drawn with the default font, bold or italic as set by the two check boxes above; the fonts of the drawing styles are not used |

### 3D projections

For drawings with 3D geometry (polyface meshes, polygon meshes, `3DFACE`), the
plugin builds one layer for each checked side: **Top**, **Bottom**,
**Front**, **Back**, **Right**, **Left**. The layer holds the silhouette of the
model as seen from that side and its outlines, and the flat areas at each depth are
under it. All sides are checked by default. For details, see
[Drawing entities](entities.md#3d-model-and-projections).

### Points
<!-- help-widget: SettingsDialog/groupBoxPoints -->

**Point style** sets how `POINT` is drawn: **Cross** (default, outline
only) or **Filled circle** (a filled stamp, suitable for drilling).
The size is `$PDSIZE` of the drawing if it is set as a number, otherwise 1 mm.

### Depth of objects
<!-- help-widget: SettingsDialog/groupBoxDepth -->

**Zero depth:** sets the height from which the [depth](entities.md#depth) of flat
objects and of the top view of a 3D model is measured:

| Value | When it fits |
|---|---|
| **Highest point** | The default. The top of the part is the surface of the workpiece, whatever its height in the drawing |
| **Z = 0 of the drawing** | The surface of the workpiece lies at Z = 0 in the drawing. Whatever is above it has no depth |

![The “DXF” tab in the “Settings” window](images/dxf-settings.png)

## From the command line

The `dxf-layers` command shows and hides the layers of a DXF file and sets how a layer lies on the canvas. Nothing is selected from the hidden layers, so they do not get into toolpaths:

```
GGEasy --batch panel.dxf \
  -c "dxf-layers" \
  -c "dxf-layers only=CUT* lines=CUT*" \
  -c "select panel.dxf" \
  -c "profile tool='mill 1' side=on depth=board" \
  -c "save-gcode out"
```

Without parameters the command prints the layers of the file. `only` shows the named layers and hides the others, `show` and `hide` change only the named ones. `areas` takes the closed contours of a layer as areas, `lines` — as bare lines. `*` and `?` are allowed in the layer names. If there are several DXF files, the one you need is named in `file`.

The flat areas of a 3D model are layers as well; their name is the name of the side and the depth. Pockets at two depths, a toolpath for each:

```
GGEasy --batch part.dxf \
  -c "dxf-layers only='3D Top (XY) 2.000' show='3D Top (XY) 5.000'" \
  -c "select part.dxf" \
  -c "pocket-offset tool='mill 1' side=inside depth=auto" \
  -c "save-gcode out"
```

`GGEasy --help dxf-layers` prints the full list of parameters with the allowed values. How commands are written and how they end is described in [Command line](help:ggeasy/cli.md#script-commands).
