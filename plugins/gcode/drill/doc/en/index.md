# Drilling
<!-- help-widget: Drilling::Form -->

The **Drill** operation creates toolpaths for holes and slots: it drills the holes, mills the slots, and can machine large holes as a pocket or a profile. It takes the holes from the whole file, so you do not need to select them on the canvas: the program lists them in a table by diameter, and you assign a tool to each row.

To open the form, use **Toolpaths → Drill**, the **Drill** button on the **Toolpath** toolbar, or **Ctrl+Shift+D**.

The fields common to all operations (**Depth**, **Name**, the **Create** and **Close** buttons) are described in [Operations](help:gcode/index.md). This page covers only what is specific to drilling.

![Drilling form with an Excellon file open](images/gcdrill-form.png)

## Workflow

1. Select the file with the holes in the **File:** list.
2. Check the tools in the table. The program picks them automatically; rows without a suitable tool keep the text **Select Tool**. Assign a tool by double-clicking the cell or from the context menu.
3. Clear the check boxes of the rows you do not want to drill.
4. Choose the **Work Type**.
5. Set the **Depth** and click **Create**.

The program creates one toolpath per tool.

## File
<!-- help-widget: Drilling::Form/cbxFile -->

The **File:** list contains all project files in which holes were found and, if circles are drawn in the project, a **Circle** entry. Excellon files (`*.drl` and others) come first, then the other files in project order, and **Circle** comes last. When the form opens, the first entry is selected.

| Source | What goes into the table | Diameter |
|---|---|---|
| Excellon | Holes and slots, by the tools in the file (`T1`, `T2`, …) | Tool diameter from the file |
| Gerber | Aperture flashes (pads), by aperture (`D10`, `D11`, …) | The aperture hole if it is defined; otherwise the smallest dimension of the aperture |
| DXF | Circles and other closed “stamp” objects on visible layers. A circle can also be drawn with arcs: as two halves or as a polyline (`ARC`, `LWPOLYLINE`, `POLYLINE`) | The shorter side of the object's bounding box; for a circle drawn with a line width it depends on the [display type](help:file_dxf/index.md#display-type) of the layer: **Paths** — along the center of the line, **Normal** and **Both** — including the line width |
| STEP | Round holes of the visible views of the model, see [Holes](help:file_step/index.md#holes) | Hole diameter |
| Circle | Circles drawn in the project (see [Circle](help:shcircle/index.md)); hidden ones are not included | Circle diameter |

If the file is scaled, the diameter is recalculated with the scale. Mirroring does not change the size.

Selecting another file rebuilds the table. The table also follows the file tree: showing or hiding a layer changes the list of holes at once.

## Hole table
<!-- help-widget: Drilling::Form/toolTable -->

Each table row is one group of identical holes: the same Excellon tool or the same Gerber aperture. Slots and holes of the same size go into separate rows.

| Column | What it shows |
|---|---|
| Row header | The check box that includes the row in the calculation, and the group name: `T1`, `D10` |
| **Aperture / Tool** | An icon with the hole shape, the description and the diameter, for example `C(Ø1.2): Ø0.8` |
| **Tool** | The assigned tool, or **Select Tool** if there is none |

Icon color in the first column:

- normal — a hole with a tool;
- red — a slot with a tool;
- light red — a slot without a tool;
- gray — a hole without a tool.

### Selecting a tool

Double-click a cell in the **Tool** column to open the tool database (see [Tool database](help:tooldatabase/index.md)). It shows only suitable tool types:

| Row | Work type | Suitable tools |
|---|---|---|
| Slot | any | End mill |
| Hole | **Only drilling** | Drill, end mill |
| Hole | **Pocket**, **Profile** | Drill, end mill, engraver, laser |

The tool appears on the canvas at once: a circle of its diameter and a crosshair at the center of each hole.

If the tool is deleted from the database, the row goes back to having no tool.

### Table context menu

Right-click the selected cells:

| Item | Action |
|---|---|
| **Select Tool** | Assigns one tool to the selected rows. Holes that already have a tool but whose check box is cleared are skipped |
| **Remove Tool** | Removes the tool from the selected rows. The item is present if at least one of them has a tool |

If the selection includes slots and the chosen tool is not an end mill, the slots do not get it; the program shows a separate message for each slot.

Right-click the column header:

| Item | Action |
|---|---|
| **Choose a Tool for everyone** | Selects all rows and assigns a tool to them |
| **Remove Tool for everyone** | Removes the tools from all rows |

### Row check boxes

The check box in the row header includes the row in the calculation. You can select it only for a row that has a tool; assigning a tool selects it automatically.

- Click the check box to include or exclude the row.
- Drag with the right mouse button over the row headers to toggle every row the pointer passes over.
- The check box in the top left corner of the table: if no row is checked, it checks all rows that have a tool; otherwise it clears all check boxes.

The **Create** button is available while at least one row is checked. After the calculation, the check boxes of the processed rows are cleared, so that clicking the button again does not create the same toolpaths twice.

## Pick Up Tools
<!-- help-widget: Drilling::Form/pbPickUpTools -->

The **Pick Up Tools** button assigns a tool to every row that has none. It does not touch tools you assigned by hand. The same happens automatically when you select a file.

How tools are picked:

- a hole gets a drill or an end mill, a slot only an end mill;
- the tool diameter differs from the hole diameter by no more than 5%; the closest suitable tool is used;
- if the difference is the same, a drill is preferred to an end mill.

The tool diameter is taken at the given **Depth**: for a tapered tool it depends on the depth.

## Depth

Besides the usual [ways to set the depth](help:gcode/form.md#depth), drilling has **A** — auto: each row is machined to its own depth.

| Hole | Depth with **A** |
|---|---|
| [STEP](help:file_step/index.md) model | To the bottom of the hole; a through hole goes to where it leaves the part |
| DXF circle drawn below the surface | The height it is drawn at |
| The rest: Excellon, Gerber, circles on the surface and in the project | The board thickness from the [G-code properties](help:gcode/properties.md) |

- Each depth gives a toolpath of its own. If there are several depths, the depth goes into the name: `Drilling_5mm_...`.
- Equal holes of different depths are separate rows of the table.
- The field shows the greatest depth of the checked rows, its tooltip lists them all.

## Work Type
<!-- help-widget: Drilling::Form/groupBox -->

| Option | What it does |
|---|---|
| **Only drilling** | Drills holes at the center, mills slots |
| **Pocket** | Clears each hole from the inside as a pocket |
| **Profile** | Follows the contour of each hole |

### Only drilling

The hole is drilled at the center with a drill or an end mill. The holes are visited in nearest-neighbor order, starting from the **Home** marker.

Drilling is done in depth passes. The depth of one pass is the **Pass (Ap)** field of the tool in the database; if it is not set or is enough for the full depth, there is a single pass. If the drill has a point angle, the length of its point is added to the **Depth**, so that the hole goes through at full diameter. The total depth is divided into equal passes. What the drill does between passes is set in the settings, see [Retract between passes](#retract-between-passes).

A slot is milled with an end mill:

- if the slot is wider than the cutter, the cutter follows its contour, touching the edges;
- if the slot is not wider than the cutter, the cutter moves back and forth along the slot axis, going deeper at each end.

Following the contour does not clear the middle of a slot that is wider than two cutter diameters.

### Pocket and Profile

In these modes each hole is machined in the same way as in the [Pocket](help:gcpocketoffset/index.md) and [Profile](help:gcprofile/index.md) operations: by the contour of the hole (for Gerber, by the shape of the pad). Rows with a drill assigned are not calculated in these modes.

Tools are calculated one at a time; each tool gives its own toolpath.

Such a toolpath stays a drilling toolpath: it has the drilling icon in the tree, and editing it opens this form with the table of holes, not the Pocket or Profile form. In projects saved by earlier versions hole milling is stored as Pocket and Profile toolpaths — they open and are edited as before, with their own forms.

### Finishing pass

In the **Pocket** and **Profile** modes the form has a [**Finishing pass**](help:gcode/form.md#finishing-pass) group. Each cutter makes the finishing pass on its own holes and slots.

- The allowance is common to all tools, so it is limited to a quarter of the diameter of the thinnest cutter in the table.
- A hole slightly wider than the cutter is first milled in depth steps and then finished: it can be calculated even if it is wider than the cutter by less than two allowances.
- In the **Profile** mode with **Align** set to **On**, the group is disabled.

## Align
<!-- help-widget: Drilling::Form/grbxSide -->

Available only in the **Profile** mode. Sets where the cutter goes relative to the hole contour:

| Option | Cutter path |
|---|---|
| **On** | Along the contour itself |
| **In** | Inside the hole |
| **Out** | Outside the hole |

## Direction
<!-- help-widget: Drilling::Form/grbxDirection -->

Available in the **Pocket** and **Profile** modes: **Climb** or **Conventional** milling. For details, see the [Profile](help:gcprofile/index.md) help.

## Holes on the canvas
<!-- help-widget: Drilling::Form/chbxZoomToSelected -->

While the form is open, all holes of the selected file are shown on the canvas on top of the board:

- gray — the row has no tool or its check box is cleared;
- red with the tool outline — the hole will be included in the calculation;
- dark red with a gray outline — the hole was excluded by a double click.

Selecting rows in the table highlights their holes on the canvas. If **Zoom To Selected** is checked, the view also zooms to them.

Double-click a red hole on the canvas to exclude only that hole, not the whole row. Double-click it again to bring it back. The exclusions are reset when you select another file or close the form.

![Canvas with holes](images/gcdrill-scene.png)

## Result

Each tool gives a separate toolpath. Its name is taken from the **Name** field (“Drilling”, “Hole Pocket” or “Hole Profile”, depending on the work type). In the **Only drilling** mode, the tool name and the table row numbers are added to it: `Drilling_D-D1MM_T1,2`; in the **Pocket** and **Profile** modes, the tool code is added, as in the other operations. Slots and round holes made with the same tool go into different toolpaths.

If you check the rows again and click **Create** without closing the form, toolpaths for the same file and the same tool are replaced, not added once more. After you close and reopen the form, new toolpaths are added again. When you edit an existing toolpath, the first of the new ones takes its place.

When you edit an existing drilling toolpath, the form restores its work type, source file and row tools. The other rows stay unchecked. For the general editing procedure, see the [Operations](help:gcode/index.md) help.

## Retract between passes

**Service → Settings**, the **G-Code** → **Drilling** tab, the **Between drilling passes** [script option](help:gcode/settings.md#script-options):

| Option | What the drill does after a pass |
|---|---|
| **full retract above the board** | Removes the chips: rises to **Plunge Z**, then moves down rapidly almost to the bottom already drilled |
| **short retract in the hole** | Only breaks the chips: rises a little inside the hole without leaving it |

The gap above the bottom is four times the **Feed per Tooth (Fz)** of the tool, or 0.5 mm if it is not set. The setting takes effect when the text of the drilling program is generated.

With the [grblHAL postprocessor](help:gcode/posts.md#grblhal) drilling is written with the cycles of the machine: a hole in one pass — `G81`, passes with a short retract — `G73`. In `G73` the controller itself sets the retract height. With the full retract no cycle is used, and the holes are written as for the other posts.

## From the command line

The `drilling` command builds the drilling of the holes of a file. Nothing has to be selected, the file is named in `file`:

```
GGEasy --batch board.drl \
  -c "drilling file=board.drl depth=board" \
  -c "drilling file=board.drl depth=board holes=0.8,1 tool.0.8='drill 0.8' tool.1='drill 1'" \
  -c "drilling file=board.drl depth=board operation=profile tool='mill 1' missing=skip" \
  -c "save-gcode out post=grblhal"
```

- Without `tool` a tool for each diameter is picked automatically, as the **Pick Up Tools** button does. `tool.<diameter>=` assigns a tool to the round holes of one diameter, `slot.<width>=` — to the slots, `tool=` — to all of them.
- `holes` keeps the holes of the named diameters.
- If no tool is found for a hole, the command ends with an error; with `missing=skip` such holes are skipped.
- `operation` is the type of work: `drill`, `pocket` or `profile`; the profile has `side`.
- `file=circles` takes the drawn circles.
- Each tool gives its own toolpath, as in the window.

`GGEasy --help drilling` prints the full list of parameters with the allowed values. How commands are written and how they end is described in [Command line](help:ggeasy/cli.md#script-commands).
