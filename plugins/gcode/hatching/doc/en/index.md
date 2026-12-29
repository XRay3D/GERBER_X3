# Crosshatch
<!-- help-widget: CrossHatch::Form -->

The **Crosshatch** operation fills an area with crosshatching: two sets of parallel lines at right angles to each other. Unlike a pocket, the area is covered not with loops but with the lines of a grid.

To open the form, use **Toolpaths → Crosshatch**, the **Crosshatch** button on the toolbar, or **Ctrl+Shift+C**.

The hatching is built from the objects selected on the canvas. The fields common to all operations (**Tool**, **Depth**, **Name**, the **Create** and **Close** buttons) and the rules for selecting objects are described in [Operations](help:gcode/index.md).

![Crosshatch form](images/gchatching-form.png)

## Workflow

1. Select the objects on the canvas.
2. Select a tool and set the **Depth**.
3. Choose **Align**: hatch the objects themselves or the gaps between them.
4. Set the **Hatch step**, the **Raster Angle** and, if you need a pass along the contour, the **Profile Pass**.
5. Click **Create**.

## Align
<!-- help-widget: CrossHatch::Form/groupBox_4 -->

| Option | What is hatched |
|---|---|
| **Inside** | The selected objects themselves |
| **Outside** | Gaps enclosed on all sides by the selected objects. If there are none, the area around the objects within their bounding box, expanded by the cutter diameter plus 1 mm |

In both cases the area is first reduced by the cutter radius, so that the cutter does not go beyond its edge. Areas narrower than the cutter diameter are skipped.

The default toolpath name depends on this option: “Hatching Inside” or “Hatching Outside”.

## Direction
<!-- help-widget: CrossHatch::Form/groupBox_2 -->

**Climb** or **Conventional**. It affects only the pass along the contour (see [Profile Pass](#profile-pass)); the hatch lines go in a zigzag and do not depend on the direction. The picture on the right shows the selected direction.

## Hatching parameters
<!-- help-widget: CrossHatch::Form/dsbxAngle CrossHatch::Form/dsbxHathStep -->

| Field | What it sets | Units and limits |
|---|---|---|
| **Raster Angle:** | Angle of the first set of lines. The second set is at +90° to the first | degrees, 0…180 |
| **Hatch step:** | Distance between neighboring lines of one set | mm, from the tool diameter to 100 |

The smallest step is the diameter of the selected tool: when you change the tool, the lower limit of the field changes automatically.

The lines of each set are joined into continuous passes: when the cutter reaches the edge of the area, it follows the edge to the next line and comes back along it. An area with a complex shape may give several such passes. Both sets and the pass along the contour go into one toolpath and are milled in depth passes set by the **Pass (Ap)** of the tool.

## Profile Pass
<!-- help-widget: CrossHatch::Form/cbxPass -->

**Profile Pass:** is a pass of the cutter along the edge of the hatched area that makes the edge smooth:

| Option | Order |
|---|---|
| **No Profile Pass** | Hatching only |
| **First** | The contour first, then the hatching |
| **Last** | The hatching first, then the contour |

## Finishing pass

The edge of the area can be milled separately to remove a thin allowance from it. The fields of this group are described on the [Operation form](help:gcode/form.md#finishing-pass) page.

In this case the roughing pass along the edge is always made, even if **No Profile Pass** is selected (it is then made after the hatching).

![Finished crosshatch toolpath on the canvas](images/gchatching-result.png)

## From the command line

The `cross-hatch` command builds a crosshatch from what is selected on the canvas:

```
GGEasy --batch board-F_Cu.gbr \
  -c "select all" \
  -c "cross-hatch tool='mill 1' side=outside depth=copper step=1.5 angle=45" \
  -c "save-gcode out"
```

The line step `step` is required and is at least the mill diameter. The other parameters: the side `side`, the direction `direction`, the angle `angle`, the profile pass `profile`, the finishing pass `finish`, `allowance`, `finish-mode`.

`GGEasy --help cross-hatch` prints the full list of parameters with the allowed values. How commands are written and how they end is described in [Command line](help:ggeasy/cli.md#script-commands).
