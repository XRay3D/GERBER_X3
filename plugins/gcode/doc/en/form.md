# Operation form

Each operation opens as a panel to the right of the canvas. The panel title is the name of the operation, for example “Profile Toolpath”. From top to bottom, the panel contains:

- the **Depth:** row;
- the fields of the operation itself: tool, side, direction, etc. (described on the page of the operation);
- the [**Finishing pass**](#finishing-pass) group, for operations that cut along walls;
- the **Name:** field;
- the **Create** and **Close** buttons.

![The whole “Profile Toolpath” panel](images/gcode-form.png)

All fields of the form are remembered between program runs, separately for each operation.

## Depth
<!-- help-widget: Profile::Form/dsbxDepth PocketOffset::Form/dsbxDepth PocketRaster::Form/dsbxDepth Drilling::Form/dsbxDepth Thermal::Form/dsbxDepth CrossHatch::Form/dsbxDepth Voronoi::Form/dsbxDepth Threading::Form/dsbxDepth -->

The cutting depth from the surface of the workpiece, in millimeters. The radio buttons to the left of the field set where the depth comes from:

| Button | Tooltip | Depth |
|---|---|---|
| **C** | Copper | Copper thickness from the [G-code properties](properties.md#material). The field only shows it |
| **B** | Board | Board thickness from the [G-code properties](properties.md#material), to cut right through the board. The field only shows it |
| **U** | User | Your own value: from 0 to 100 mm, in steps of 0.005 mm |
| **A** | Auto: depth of the selected objects | The depth at which the selected objects lie in the drawing, see [Auto](#auto) |

If you change the copper or board thickness in the G-code properties, the depth in the form follows at once.

If the depth is greater than the pass depth of the tool (the Ap parameter in the tool database), the program cuts in several passes. The number of passes is the depth divided by the pass depth, rounded up; all passes are equally thick.

With an engraver (V-shaped cutter), the width of the cut depends on the depth: the deeper, the wider. The toolpath is calculated for the width at the given depth.

A laser has no depth: each toolpath is followed once.

### Auto

The depth is given by the selected objects themselves: fills and outlines of a [DXF drawing](help:file_dxf/entities.md#depth) or a [STEP model](help:file_step/index.md#depth). The tooltip of an object shows its depth when you point at it. The field shows the depth of the selected objects and changes with the selection; a dash means that they have no depth.

If objects at different depths are selected, **Create** makes a toolpath for each depth. All of them are under one program name, and the depth is in the file name: `Pocket Inside_2mm_M-D1MM`, `Pocket Inside_5mm_M-D1MM`. The field then shows the largest depth, and its tooltip lists them all.

- Openings in an area are avoided only if material sticks up in them, such as a boss or a post. The tool passes straight over a hole or a deeper pocket: it is empty there anyway. With a depth set by hand all the openings are avoided.
- The diameter of an engraver and the allowance of the finishing pass are calculated for each depth separately.
- Objects on the surface and objects without a depth are skipped, and the program tells how many there were.
- Editing any of these toolpaths brings back the whole selection and **A**; **Update** recalculates all the depths.

In [drilling](help:gcdrill/index.md#depth) and [threading](help:gcthread/index.md#depth) **A** takes the depth of the holes in the table, not of the selection. Thermal reliefs do not have this switch.

## Tool
<!-- help-widget: Profile::Form/toolHolder PocketRaster::Form/toolHolder1 -->

The **Tool:** row shows the icon and the name of the selected tool. Hover over it to see the note for the tool.

A red **Tool:** label means that the tool is not in the database: it was deleted from there, or no tool has been selected in this form yet. You can still calculate with it, because the form keeps its own copy of the parameters, but you cannot select it from the database again.

| Button | What it does |
|---|---|
| **Select** | Opens the tool database. Milling operations offer end mills, engravers and lasers |
| **Edit** | Opens the parameters of the selected tool. Your changes apply to the tool in this form only; the tool database stays the same |

If one of the required tool parameters is not set (diameter, feed rate, stepover, pass depth or plunge rate; a laser does not need the last two), the calculation does not start and the warning “No valid tool...!!!” appears.

The tool parameters — feed rate, spindle speed, stepover (Ae), pass depth (Ap) — are taken at the moment of calculation and stored in the toolpath. If you change the tool in the database later, the finished toolpath does not change.

For more about the tool database, see the [Tool database](help:tooldatabase/index.md) help.

## Finishing pass
<!-- help-widget: Profile::Form/grbxFinish Profile::Form/dsbxAllowance Profile::Form/cbxFinishMode PocketOffset::Form/grbxFinish PocketOffset::Form/dsbxAllowance PocketOffset::Form/cbxFinishMode PocketRaster::Form/grbxFinish PocketRaster::Form/dsbxAllowance PocketRaster::Form/cbxFinishMode CrossHatch::Form/grbxFinish CrossHatch::Form/dsbxAllowance CrossHatch::Form/cbxFinishMode Drilling::Form/grbxFinish Drilling::Form/dsbxAllowance Drilling::Form/cbxFinishMode Toolpath::Form/grbxFinish Toolpath::Form/dsbxAllowance Toolpath::Form/cbxFinishMode -->

The roughing pass leaves a thin layer of material at the walls, and the finishing pass removes it in one go. The cutter is under almost no load and does not bend, so the wall comes out smooth and the size is accurate.

The **Finishing pass** group is available in [Profile](help:gcprofile/index.md), [Pocket](help:gcpocketoffset/index.md), [Raster pocket](help:gcpocketraster/index.md), [Crosshatch](help:gchatching/index.md), and in [Drilling](help:gcdrill/index.md) in the **Pocket** and **Profile** modes. In the [Scripted](help:gctoolpath/index.md) operation it is shown if the script can do a finishing pass; of the built-in scripts it is `outline.js`. Select the check box to expand the group:

| Field | What it sets |
|---|---|
| **Allowance:** | Thickness of the layer that roughing leaves for finishing, mm. The maximum is a quarter of the cutter diameter. When you change the tool or the depth, an allowance greater than 1/20 of the diameter is reduced to that value |
| **Pass:** | How the finishing pass goes down in depth, see below |

| **Pass:** | How the cutter moves |
|---|---|
| **Full cutting edge** | One lap at the full depth. No steps from separate passes are left on the wall. If the cut is deeper than the cutting edge, there are several laps of equal depth |
| **By depth steps** | One lap at each depth of the roughing pass (Ap of the tool) |

The length of the cutting edge is the [**Length:**](help:tooldatabase/tool.md#geometry) field of the tool. The default is 1 mm: enter the real length, otherwise there will be more laps than needed.

![The “Finishing pass” group](images/gcode-finish.png)

### How the cutter approaches the wall

- The cutter goes down where roughing has already removed everything, and approaches the wall along a short tangential arc. It leaves the wall along an arc too, after passing the start of the lap with a small overlap. The plunge leaves no mark on the wall.
- The cut is climb or conventional, as set in **Direction**. The approach and exit arcs follow the same direction.
- If there is no room for an arc, the approach is straight and short: as long as the allowance.
- A place that the cutter can enter only without the allowance is first cut as in roughing, with the usual depth steps. The finishing pass does not cut at full width there.
- Finishing comes after all roughing passes.

A laser has no finishing pass.

## Name
<!-- help-widget: Profile::Form/leName PocketOffset::Form/leName PocketRaster::Form/leName Drilling::Form/leName Thermal::Form/leName CrossHatch::Form/leName Voronoi::Form/leName Threading::Form/leName -->

The **Name:** field is the name of the program. The form fills it in from the selected settings: “Profile Outside”, “Pocket Inside”, “Drilling”, “Internal Thread” and so on. You can type your own name. Each time you open the form again, the name is filled in from the settings; the name used when you last edited a toolpath is not kept.

In the project tree, the tool code and the board side are added to the name: `Profile Outside_M-D1MM_TS`. See [Toolpaths in the project tree](tree.md#toolpath-name-in-the-tree).

### The name is already in use

If the project already has a toolpath with this name, clicking **Create** brings up the question “Toolpath "…" already exists in the project.”:

| Button | What happens |
|---|---|
| **Replace** | The new toolpath takes the place of the old one. If the old one consisted of several files, the extra ones are deleted |
| **Add Number** | The next free number is added to the name: “Profile Outside (2)”, then “(3)” and so on |
| **Cancel** | The calculation does not start |

If a toolpath is open for editing and you changed its name by hand, the question is “Toolpath "…" is open for editing, but the name has been changed to "…".”:

| Button | What happens |
|---|---|
| **Rename** | The edited toolpath is recalculated and gets the new name |
| **Save as New** | The edited toolpath stays as it was, and a new one appears next to it |
| **Cancel** | The calculation does not start |

If the name changed by itself (you switched the side while editing, and the form filled in a new default name), there is no question: the toolpath is simply renamed.

## Create
<!-- help-widget: Profile::Form/pbCreate PocketOffset::Form/pbCreate PocketRaster::Form/pbCreate Drilling::Form/pbCreate Thermal::Form/pbCreate CrossHatch::Form/pbCreate Voronoi::Form/pbCreate Threading::Form/pbCreate -->

This button starts the calculation for the objects selected on the canvas.

- While the calculation is running, the button is called **Cancel** and stops it. A progress bar covers the **Close** button and shows the program name and the current stage (checking the milling for errors, building the toolpath), with a percentage if it can be calculated.
- If a toolpath is open for editing, the button is called **Update**: the calculation overwrites the same toolpath. See [Editing a toolpath](tree.md#editing-a-toolpath).
- After the calculation, the form stays in the same mode: clicking the button again recalculates the toolpath you have just created, under the same name and without questions.

The board side (top or bottom) is taken from the selected objects: if most of them are on the bottom side, the toolpath is made for the bottom, otherwise for the top. You can change the side later in the project tree.

## Close
<!-- help-widget: Profile::Form/pbClose PocketOffset::Form/pbClose PocketRaster::Form/pbClose Drilling::Form/pbClose Thermal::Form/pbClose CrossHatch::Form/pbClose Voronoi::Form/pbClose Threading::Form/pbClose -->

Closes the operation panel. The values of the fields are kept. If you open the operation again with its toolbar button, the form creates a new toolpath and does not edit the previous one.

## Milling errors
<!-- help-widget: Profile::Form/errBtnBox PocketOffset::Form/errBtnBox PocketRaster::Form/errBtnBox Drilling::Form/errBtnBox Thermal::Form/errBtnBox CrossHatch::Form/errBtnBox Voronoi::Form/errBtnBox Threading::Form/errBtnBox -->

Before calculating a profile or a pocket, GGEasy checks whether the cutter fits everywhere:

- outside: whether there are gaps between the selected objects that are narrower than the cutter, where material will be left;
- inside: whether the cutter fits into the contour at all, and whether the pass breaks up into separate pieces.

Only places with an area noticeably larger than the footprint of the cutter are counted. If there are such places, a table replaces the fields of the form:

| Column | What it shows |
|---|---|
| **Position** | Coordinates of the center of the place, X and Y, with an icon of its shape |
| **Area mm²** | Area of the material that will be left |

The places are also marked on the canvas. Select rows, and the canvas zooms in on the selected places.

- **Continue** — go on with the calculation as is.
- **Break** — cancel the calculation.

<!-- снимок: gcode-errors.png — the panel with the table of errors and the places marked on the canvas -->

## If no toolpath was created

| Message | Reason |
|---|---|
| “No data for working...” | Nothing is selected on the canvas, or the selected objects have no contours |
| “No objects with a depth are selected...” | The depth **A** is chosen, but the selected objects have no depth, see [Auto](#auto) |
| “No valid tool...!!!” | Required parameters of the tool are not set, see [Tool](#tool) |
| “The tool doesn`t fit in the Working items!” | The toolpath came out empty: the cutter is too wide for the selected objects |

If the calculation produced at least one file, it appears in the tree, even when there was no work for another tool.
