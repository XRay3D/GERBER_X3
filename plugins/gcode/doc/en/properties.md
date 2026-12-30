# G-code properties
<!-- help-widget: GCode::PropertiesForm -->

Values shared by all toolpaths of the project: material thickness, heights of rapid moves, zero point, layout of copies. They are stored in the project.

To open: **Service → G-Code Properties**, the button on the **Service** toolbar, or Ctrl+Shift+G. The “G-Code Properties” panel opens to the right of the canvas.

![The whole “G-Code Properties” panel](images/gcode-properties.png)

All dimensions are in millimeters. The Z axis is measured from the top surface of the workpiece: Z0 is the surface, and the cutting depth is below zero.

## How the values are applied

- The fields take effect at once, while you are changing them: the markers move on the canvas, and the depth in the operation forms follows the thickness.
- **Ok** confirms the values, rebuilds the G-code text of all toolpaths in the project and closes the panel. The thicknesses, heights and glue are remembered and become the initial values for new projects.
- If you close the panel without **Ok** (for example, by opening an operation), the values return to what they were when you opened the panel. Markers that you dragged with the mouse on the canvas stay in their new place.

**Ok** does not work if the board thickness, the copper thickness or **Clearance Z** is zero: the zero fields blink.

## Material
<!-- help-widget: GCode::PropertiesForm/groupBox_4 -->

| Field | What it sets | Limits | Default |
|---|---|---|---|
| **Board Thickness** | Thickness of the workpiece. The **B** depth in the operation forms uses it to cut right through | 0–100 mm | 1 mm |
| **Copper Thickness** | Thickness of the foil. The **C** depth uses it to remove only the copper | 0–1 mm | 0.03 mm |

See [Depth](form.md#depth).

### Thickness from the open files

If an open file states the thickness itself, a row appears under the fields with this thickness, the name of the file and the **Take** button, which puts the thickness into the fields. The fields never change by themselves: the workpiece on the table can be different, and CAD programs often write their default 1.6 mm without asking. A row that matches the fields is hidden.

| Source | What is taken |
|---|---|
| Gerber job file (`.gbrjob`) in the same folder as the layer | Board thickness and, if it is recorded, the thickness of the outer copper. The job file that lists this layer is used |
| [3D model in a DXF drawing](help:file_dxf/entities.md#3d-model-and-projections), [STEP model](help:file_step/index.md) | Height of the model along Z from top to bottom. This is the thickness of the workpiece if the model is the part itself and lies flat |

When you open a file, the status bar also reports a thickness that differs from the current one.

## G0 Properties
<!-- help-widget: GCode::PropertiesForm/groupBox_3 -->

Heights of rapid moves (G0) above the surface of the workpiece.

| Field | Where it is used | Limits | Default |
|---|---|---|---|
| **Safe Z** | Rise at the start of the program, right after the header, and at the end, before the footer | 5–1000 mm | 20 mm |
| **Clearance Z** | Rise after each toolpath; the tool moves to the next one at this height | 0–100 mm | 10 mm |
| **Plunge Z** | Height to which the tool goes down fast (G0) before a toolpath. From there to Z0 it moves at the plunge rate (G1) | 0–100 mm | 2 mm |

In a milling program, each toolpath starts and ends like this:

```
G0 X… Y…        move to the start of the toolpath
G0 Z2           fast down to “Plunge Z”
G1 Z0 F…        to the surface at the plunge rate
…               cutting
G0 Z10          rise to “Clearance Z”
```

The order of the heights is maintained automatically: **Plunge Z** ≤ **Clearance Z** ≤ **Safe Z**. If you raise one above the next, the next one rises too; if you lower one, the lower ones go down with it.

A laser has no heights: its toolpaths run at Z0, and the beam is switched on and off.

## Markers Position
<!-- help-widget: GCode::PropertiesForm/groupBox_2 -->

Coordinates of the two markers on the canvas: **Home** and **Zero**. The fields and the markers are linked both ways: you can drag a marker with the mouse, and the fields show its new position.

| Marker | What it means |
|---|---|
| **Zero** | The origin of the G-code program. All coordinates in the G-code are measured from it. Place it at the point where zero is set on the machine |
| **Home** | The point from which GGEasy starts sorting toolpaths by proximity. A laser program returns to this point at the end |

The **0** button next to a marker puts it at the origin of the canvas.

You can place the markers and pins automatically: select the working objects and choose **Service → Autoplace All Refpoints**. For details, see the [GGEasy](help:ggeasy/index.md) help.

## Layout
<!-- help-widget: GCode::PropertiesForm/groupBox_5 -->

The layout repeats each toolpath several times, for example to make several identical boards on one workpiece.

| Field | What it sets | Limits |
|---|---|---|
| **Steps** X, Y | Number of copies along X and Y. 1 × 1 is one board, without a layout | 1–100 |
| **Space** X, Y | Gap between neighboring copies | 0–100 mm |

The copies are shifted by the width (height) of the work area plus the gap. The work area is the bounding box of the objects that were selected for **Autoplace All Refpoints**.

The program that drills the pin holes is not repeated by the layout: there is one for the whole workpiece.

## Glue
<!-- help-widget: GCode::PropertiesForm/dsbxGlue GCode::PropertiesForm/glueLabel -->

Tolerance for joining contours: 0–1 mm, 0.05 mm by default.

A contour from a drawing is often split into separate lines and arcs whose ends do not meet exactly. Ends that are no farther apart than this value are considered connected: the pieces are joined into one contour, and a contour that closes is machined as an area. The same tolerance is used when you select connected lines on the canvas with Shift+click.

## Ok
<!-- help-widget: GCode::PropertiesForm/pbOk -->

Confirms the values, see [How the values are applied](#how-the-values-are-applied).
