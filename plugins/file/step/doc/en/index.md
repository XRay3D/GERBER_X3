# STEP

The **STEP** plugin opens 3D models saved by CAD in the STEP format: parts to be
milled, enclosures, assemblies. A model is laid out as views from six sides. Each
view has the outline of the model, its visible edges, areas by depth and holes.
All of these are source data for operations, see
[Operations](help:gcode/index.md).

## Opening a file

1. Choose **File → Open...** (`Ctrl+O`) and select the files. The list of
   types has a **STEP (\*.step \*.stp)** filter. You can also drag files onto the
   canvas with the mouse.
2. The file appears in the file tree in the **STEP Models** folder, with its
   views under it.

A file with the `.step` or `.stp` extension is always opened by this plugin. A
file with another extension is recognized by its beginning: `ISO-10303-21`.

Dimensions are converted to millimeters from the units written in the file.

A large assembly takes a few seconds to open: the progress window shows how much
is done and lets you cancel.

![A STEP model](images/step-model.png)

## Views

A separate view is built for each side checked in the [settings](#settings):

| View | From where |
|---|---|
| 3D Top (XY) | From the top, onto the XY plane |
| 3D Bottom (XY) | From the bottom |
| 3D Front (XZ) | From the front, onto the XZ plane |
| 3D Back (XZ) | From the back |
| 3D Right (YZ) | From the right, onto the YZ plane |
| 3D Left (YZ) | From the left |

The views lie on top of each other on the canvas, so only the first of them,
usually the top view, is shown when a file is opened. Turn the others on with the
checkboxes in the tree.

Circles and arcs of the model that lie in the plane of a view stay arcs and get
into the program as `G2`/`G3` blocks. Other curves become short segments.

### Side of a view

A part machined from both sides is turned over. For the view that is machined from
below, choose **Bottom** in the **Side** column. The view is then laid on the canvas
mirrored, the way that side lies under the part when you look through it, and it
matches the view from the top. The same happens to the areas, sketches and holes of
the view.

Operations on such a view get the **Bottom** side: their programs are mirrored back,
and the [preview](help:gcode/machining.md) cuts the workpiece from below. The part is
turned over about the vertical line through the middle of the work area.

The usual pair is two opposite views: top and bottom, front and back, right and left.
A through hole seen from both sides has two rows in the drilling table, and the lower
one is marked “from below”.

### Areas

The flat areas of the model that face the viewer are separate layers under the row
of their view, one layer for each depth: “Depth: 2.000 mm”. The deeper the area,
the darker its color.

An area has only what is visible on it: a deeper pocket or a higher boss leaves
a hole in it. So you can select the bottom of a pocket with a click and use it in
the [Pocket](help:gcpocketoffset/index.md) operation. Sloped and curved surfaces
do not produce areas.

With the [**A**](help:gcode/form.md#auto) depth, holes and pockets deeper than the
area do not get in the way: the tool passes over them and avoids only what sticks
up, such as bosses and posts.

### Edges

In the **Paths** display type a layer shows the edges of the model visible from
that side: creases of the surface and its outlines. What is hidden by the surface
is dropped. The layers of areas show their boundaries.

### Sketches

If the CAD program saved the sketches of a part together with it, they are listed
under the view whose plane they are drawn on: “Sketch, depth 2.000 mm”. The file
holds no names for sketches, so everything drawn in one plane is one layer.
Sketches in slanted planes are not shown.

A sketch is lines only. Ends that meet are joined, so a closed sketch is machined
as an outline. Sketches are hidden when the file is opened; each has its own
checkbox.

### Depth

The tooltip of an area or an edge shows its depth, and an operation form takes the
depth by itself if you choose the [**A**](help:gcode/form.md#auto) depth. It is
measured downwards:

- in the top view, from the highest point of the model or from Z = 0, see
  [Depth of objects](#depth-of-objects);
- in the other views, from the point of the model nearest to the viewer;
- the outline has the depth of the very bottom of the model: it is used to cut the
  part out all the way through.

The program suggests the height of the model as the workpiece thickness in the
[G-code properties](help:gcode/properties.md#thickness-from-the-open-files).

## Holes

The round holes of the visible layers get into the table of
[Drilling](help:gcdrill/index.md) and into [Threading](help:gcthread/index.md)
with their diameter and depth: “Ø3.2|5 mm deep” or “Ø6|through”.

A view has a hole if the hole can be entered from that side: its axis points at
the viewer and nothing covers its mouth. A through hole is on both sides, a blind
one on a single side. So leave visible only the side you are machining. If the
table is empty, show the view from which the holes are seen: the table updates at
once.

- The depth goes to the end of the cylinder; the cone left by a drill is not
  included.
- Each step of a stepped hole is a row of the table of its own.
- Rounded corners and slots are not holes: a full cylinder is required.

### Threads

If the CAD program exported the cosmetic threads with the model, that is, lines of
the major diameter around the hole, as KOMPAS-3D does, [Threading](help:gcthread/index.md)
finds the nominal diameter, the pitch and the length and shows the row “M5×0.8”. The
pitch comes from the nominal diameter and the diameter of the hole; if the hole is
drawn for a drill, the coarse pitch of that diameter is taken. The file does not say
whether the thread is right-hand or left-hand.

Projects saved by earlier versions have no threads: open the STEP file again.

## Bodies of an assembly

If a file has several bodies, there is a **Bodies** branch under the row of the
file, with a checkbox for each body. The views, the areas, the holes and the
thickness are built from the checked bodies. The depth is measured from the top of
the checked bodies, so a part of an assembly can be machined as a separate one:
leave only that part checked.

The views are rebuilt half a second after the last click. The colors, visibility
and display types of the layers are kept.

The choice of bodies is saved in the project together with the finished views. The
bodies themselves are not in the project: to change the choice, the program reads
the STEP file again. If the file is no longer there, the program says so and leaves
the choice as it was.

![A STEP model in the tree](images/step-tree.png)

## File tree

| Column | File row | Row of a view or an area |
|---|---|---|
| Checkbox at the name | Show or hide the whole file | Show or hide the layer. A view is hidden and shown together with its areas |
| Icon | — | Color of the layer |
| **Side** | **Top** / **Bottom** for all the views at once, a click opens the list | [Side of the view](#side-of-a-view); areas and sketches share it with their view |
| **Type** | Display type for all the layers at once | Display type of this layer |

Display types:

| Type | What it shows |
|---|---|
| **Normal** | The filled outline and areas |
| **Paths** | The edges of the model and the boundaries of the areas |
| **Both** | Both of them |

### Context menu

| Row | Item | Action |
|---|---|---|
| File | **Hide other** | Leaves only this file on the canvas |
| File | **Colorize** | Gives the layers different colors |
| File | **Close** | Closes the file |
| **Bodies** | **Check all bodies**, **Uncheck all bodies** | Changes the choice for all the bodies at once |
| Body | **Only this body** | Unchecks the other bodies |
| View, area | **Hide other** | Leaves only this layer visible |
| View, area | **Change color** | Choose the color of the layer |

The items common to all files (**Transform** and others) are described in the
[GGEasy](help:ggeasy/files.md) help.

## Settings
<!-- help-widget: SettingsDialog/tabStep -->

**Tools → Settings**, the **STEP** tab. The settings apply to files opened after
the change: a file that is already open has to be opened again.

### View sides
<!-- help-widget: SettingsDialog/groupBoxStepViews -->

The **Views** group: the sides from which the [views](#views) are built, **Top**,
**Bottom**, **Front**, **Back**, **Right** and **Left**. All are checked by
default. A large assembly opens faster if you leave only the ones you need.

### Depth of objects
<!-- help-widget: SettingsDialog/groupBoxStepDepth -->

**Zero depth:** sets the height from which the depth in the top view is measured:

| Value | When it fits |
|---|---|
| **Highest point** | The default. The top of the part is the surface of the workpiece, whatever its height in the model |
| **Z = 0 of the model** | The surface of the workpiece lies at Z = 0 in the model. Whatever is above it has no depth |

![The “STEP” tab in the “Settings” window](images/step-settings.png)

## From the command line

The `step-layers` command shows and hides the views and areas of a model,
`step-bodies` chooses the bodies of an assembly. Pockets at two depths, a toolpath
for each:

```
GGEasy --batch part.step \
  -c "step-layers only='3D Top (XY) 2.000' show='3D Top (XY) 5.000'" \
  -c "select part.step" \
  -c "pocket-offset tool='mill 1' side=inside depth=auto" \
  -c "save-gcode out"
```

A single part of an assembly:

```
GGEasy --batch assembly.step \
  -c "step-bodies" \
  -c "step-bodies only='Plate*'" \
  -c "step-layers"
```

Without parameters the commands print the layers and the bodies of the file. `only`
leaves just the named ones, `show` and `hide` change only the named ones. `areas`
takes a layer as areas, `lines` — as bare edges. `bottom` and `top` set the
[side of a view](#side-of-a-view). `*` and `?` are allowed in the
names. If there are several STEP files, the one you need is named in `file`.

`GGEasy --help step-layers` and `GGEasy --help step-bodies` print the full lists of
parameters with the allowed values. How commands are written and how they end is
described in [Command line](help:ggeasy/cli.md#script-commands).
