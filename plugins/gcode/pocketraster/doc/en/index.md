# Raster pocket
<!-- help-widget: PocketRaster::Form -->

A raster pocket clears an area in parallel rows, like hatching. The rows run at a given angle and are linked in a zigzag. In addition, the contour of the pocket can be cut with a profile pass, before or after the raster. For a laser there is the HLDI exposure mode: the beam scans the whole area row by row at a constant speed.

To open it, use the **Pocket Raster** button on the **Toolpath** toolbar, the **Toolpaths → Pocket Raster** menu or Ctrl+Shift+R.

To clear an area in concentric loops, use the [Pocket](help:gcpocketoffset/index.md).

![The raster pocket panel](images/pocketraster-form.png)

## How to use it

1. Select contours on the canvas: copper, shapes, contours from DXF.
2. Choose a [tool](help:gcode/form.md#tool) and a [depth](help:gcode/form.md#depth).
3. Set **Type**, **Align**, **Raster Angle:** and **Profile Pass:**.
4. Press **Create**.

The common fields (**Depth:**, **Tool:**, **Name:**) and the buttons are described on the [Operation form](help:gcode/form.md) page.

The distance between the rows is the stepover (Ae) of the tool from the tool database.

## Type
<!-- help-widget: PocketRaster::Form/groupBox -->

| Option | What it does |
|---|---|
| **Milling** | An ordinary raster pocket with a cutter or a laser |
| **HLDI** | Laser exposure of the whole area in rows, see [below](#hldi-exposure). Available only if a laser is chosen |

If you choose a tool that is not a laser, the type switches to **Milling** by itself.

## Align
<!-- help-widget: PocketRaster::Form/groupBox_4 -->

| Option | What is cleared | Default name |
|---|---|---|
| **Inside** | The area inside the selected contours, one cutter radius away from them. Holes in them are not touched | Raster Inside |
| **Outside** | The recesses between the selected contours: their holes and enclosed gaps | Raster Outside |

With **Outside**, the area is built from a frame around the selection with a margin of one cutter diameter plus 1 mm. The field between the frame and the parts is cleared only if there are no other recesses.

## Direction
<!-- help-widget: PocketRaster::Form/groupBox_2 -->

**Climb** or **Conventional**. It applies to the profile pass: with **Conventional**, the contour is cut in the opposite direction. It does not affect the raster rows.

## Raster angle
<!-- help-widget: PocketRaster::Form/dsbxAngle PocketRaster::Form/labelAngle -->

**Raster Angle:** is the angle of the rows to the X axis, from 0 to 180°, clockwise. At 0° the rows run along X, at 90° along Y.

## Profile pass
<!-- help-widget: PocketRaster::Form/cbxPass PocketRaster::Form/labelPass -->

**Profile Pass:** sets whether to cut the contour of the pocket (one cutter radius away from the boundary) in a separate pass. The raster leaves small ridges at the boundary, at the ends of the rows; a pass along the contour cuts them off.

| Option | What it does |
|---|---|
| **No Profile Pass** | Raster only |
| **First** | The contour first, then the raster |
| **Last** | The raster first, then the contour |

## Finishing pass

The walls of the pocket can be cut separately to remove a thin allowance from them. The fields of the group are described on the [Operation form](help:gcode/form.md#finishing-pass) page.

In this case the roughing pass along the contour is always made, even if **No Profile Pass** is chosen (then it comes after the raster): otherwise the finishing pass would have to cut the ridges left by the rows.

## HLDI exposure

A mode for a laser, turned on with the **HLDI** option in the **Type** group.

- The rows zigzag across the whole exposed area at once, not pocket by pocket. The beam is on only over the area.
- Before each exposed section the head accelerates with the beam off. From the end of a row it goes diagonally straight to the acceleration point of the next row and slows down on the way; a straight run-out remains only before a sharp move across an empty place. This way the exposure runs at a constant speed and is even along the whole length.
- The profile pass, if chosen, comes after the raster, even with **First**.

### Elongated spot

If the laser spot is not round, set its height and angle in the [tool parameters](help:tooldatabase/tool.md#laser-spot). The rows then keep different distances from the edge: larger along the long side of the spot, smaller across it.

- **Stepover** is counted from the shorter side of the spot, so the rows overlap at any raster angle.

If stray exposure still remains outside the contour, enter spot sizes [slightly larger than the real ones](help:tooldatabase/tool.md#laser-spot).

### Fast exposure
<!-- help-widget: PocketRaster::Form/chbxSpotScan -->

The fastest way is to run the rows across the long side of the spot: the strip exposed in one pass is then as wide as that side, and fewer rows are needed. When a laser with unequal sides is chosen in **HLDI** mode, the program offers to set this up for you. You can also turn it on or off later with the **Angle and stepover for the laser spot** check box, which is visible only with such a laser.

With the check box on:

- the rows run across the long side of the spot. You do not enter **Raster Angle:**: the program takes it from the rotation of the spot and the side of the board;
- the distance between the rows grows by the ratio of the long side to the short one. The overlap of the rows stays as set by the stepover. Example: with a 0.1×0.3 mm spot and a stepover of 0.05 mm, the rows are 0.15 mm apart, and there are three times fewer of them;
- the exposure dose decreases by the same factor. Find the feed rate and the power again: you save time as long as the laser has enough power for the previous feed rate;
- **Profile Pass:** must be set to “Last”. With wide spacing, the ends of the rows form steps, and only a pass along the contour can expose the edge. If you accept the offer, the program turns this pass on by itself.

### One-way exposure
<!-- help-widget: PocketRaster::Form/chbxOneWay -->

Normally the beam works while moving both ways. If the machine has backlash, neighboring rows shift relative to each other, and the edge comes out jagged.

With the **Expose in one direction only** check box on, all the rows run in the same direction, and the head returns with the beam off. The backlash is taken up during the acceleration before the row, and the rows line up. The exposure then takes about twice as long.

### Acceleration
<!-- help-widget: PocketRaster::Form/dsbxAcc PocketRaster::Form/labelAcc -->

**Acceleration:** is the acceleration of the machine axes, mm/s², from 1 to 10000. The length of the acceleration run is calculated from it: the square of the feed rate (in mm/s) divided by twice the acceleration. The lower the acceleration, the longer the run. It is used only in **HLDI** mode.

## How the cutter moves along the raster

- Rows that can be linked without raising the cutter are joined in a zigzag.
- Each continuous piece of the zigzag starts with an approach and a plunge and ends with a retract.
- In depth: first all the pieces on the first pass, then on the second, and so on.
- If a laser is chosen, each toolpath is done once, without depth.

## Check before the calculation

Before the calculation, the program looks for places the cutter cannot enter and shows a table if it finds any. See [Milling errors](help:gcode/form.md#milling-errors).

## Script

The text of the program is written by the `scripts/pocketraster.js` script. See [Generation scripts](help:scripting/generate.md).

## From the command line

The `pocket-raster` command builds a raster pocket from what is selected on the canvas:

```
GGEasy --batch board-F_Cu.gbr \
  -c "select all" \
  -c "pocket-raster tool='mill 1' side=outside depth=copper angle=45 profile=last" \
  -c "save-gcode out"
```

The parameters repeat the fields of the form: the side `side`, the direction `direction`, the angle of the rows `angle`, the profile pass `profile`, the mode `mode` (milling, or laser exposure row by row `hldi` with `acceleration`, `one-way`, `spot-angle`), the finishing pass `finish`, `allowance`, `finish-mode`.

`GGEasy --help pocket-raster` prints the full list of parameters with the allowed values. How commands are written and how they end is described in [Command line](help:ggeasy/cli.md#script-commands).
