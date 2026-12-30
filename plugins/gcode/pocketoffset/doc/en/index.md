# Pocket
<!-- help-widget: PocketOffset::Form -->

A pocket clears the material from an area in concentric loops, each one a stepover away from the previous one. Use it to remove copper between tracks and to clear windows and recesses. You can use up to four tools: a large cutter removes most of the material, and smaller ones finish the places it could not enter.

To open it, use the **Pocket Offset** button on the **Toolpath** toolbar, the **Toolpaths → Pocket Offset** menu or Ctrl+Shift+P. The panel is called “Pocket Offset Toolpath”.

To clear an area in rows instead of loops, use the [Raster pocket](help:gcpocketraster/index.md).

![The Pocket Offset Toolpath panel with two tools](images/pocketoffset-form.png)

## How to use it

1. Select contours on the canvas: copper, shapes, contours from DXF.
2. Set the number of tools and choose them.
3. Set the [depth](help:gcode/form.md#depth), **Align** and **Direction**.
4. Press **Create**.

The common fields (**Depth:**, **Name:**) and the buttons are described on the [Operation form](help:gcode/form.md) page.

The distance between the loops is the stepover (Ae) of the tool from the tool database.

## Tools
<!-- help-widget: PocketOffset::Form/sbxToolQty PocketOffset::Form/label_2 PocketOffset::Form/toolHolder1 PocketOffset::Form/toolHolder2 PocketOffset::Form/toolHolder3 PocketOffset::Form/toolHolder4 -->

**Qty of tools:** sets how many tools are used, from 1 to 4. The form shows the same number of rows, **Tool 1:** to **Tool 4:**. The **Select** and **Edit** buttons in each row work as in the [common form](help:gcode/form.md#tool).

With several tools:

- the tools are sorted by their diameter at the given depth, largest first; tools of the same diameter count as one;
- the largest tool goes first, and each next one clears only what the previous ones could not reach;
- each tool gives its own toolpath file. The files of one program are collected in the project tree in a subfolder with its name, see [Toolpaths in the project tree](help:gcode/tree.md#a-program-with-several-files);
- **Steps:** counts loops for the largest cutter only, see [Steps](#steps).

If there is no work left for a tool, no file is created for it.

## Align
<!-- help-widget: PocketOffset::Form/groupBox_4 -->

| Option | What is cleared | Default name |
|---|---|---|
| **Inside** | The area inside the selected contours. Holes in them are not touched | Pocket Inside |
| **Outside** | Everything around the selection: the field around the parts and the holes in them. Islands inside the holes are not touched | Pocket Outside |

The boundary of the area with **Outside** depends on the number of selected parts:

- several parts: the pocket is limited by a rectangular frame around them, with a margin of about one diameter of the largest cutter. The cutter goes round the parts along their outer contours, and the rest of the field is cleared in loops;
- one part: there is no frame. The cutter goes once round the part along its outer contour, and the holes of the part are cleared as pockets.

## Direction
<!-- help-widget: PocketOffset::Form/groupBox_2 -->

| Option | Meaning |
|---|---|
| **Climb** | Climb milling: the cutter rotates with the feed |
| **Conventional** | Conventional milling: the cutter rotates against the feed |

The picture on the right shows the direction of travel.

## Steps
<!-- help-widget: PocketOffset::Form/sbxSteps PocketOffset::Form/labelSteps -->

**Steps:** sets how many loops to make.

- **0** means until the area is filled: loops are added until the whole pocket is cleared. The field shows “0 - Infinity”.
- **1 or more** gives exactly that number of loops. With **Inside** they go from the contour inward, with **Outside** from the part outward, without a frame. This is how you get isolation of a given width around tracks.

With several tools, the largest cutter makes the given number of loops, and they set the width of the strip. The other tools clear the places in this strip that the large one could not enter: narrow gaps, recesses, inner corners. Tiny leftovers, smaller than the cutter itself, are skipped.

## Skipping corners
<!-- help-widget: PocketOffset::Form/dsbxSkipShort PocketOffset::Form/labelSkipShort -->

After a large cutter, a little copper remains in every inner corner of a track. A thin cutter visits these corners one by one, which adds up to hundreds of short passes on a board. Usually this copper does no harm.

**Skip corners shorter than:** is the length of a pass in millimeters, from 0 to 20. Corners and dead ends where the path of the thin cutter is shorter than this are left as they are. With 0 everything is cleared, and the field shows “do not skip”. The field is present only with two or more tools.

- In a right-angle corner, the path of the thin cutter is about 1.8 times the difference between the diameters. For a pair of 0.8 and 0.1 mm this is 1.25 mm: to skip such corners, set 1.3 or a little more.
- A pass between two conductors is never skipped, however short it is, so no short circuit is left. The same goes for places that the large cutter could not enter at all.

## Finishing pass

The walls of the pocket can be cut separately: all the cutters leave an allowance on them, and the last, thinnest one removes it together with the corners. The fields of the group are described on the [Operation form](help:gcode/form.md#finishing-pass) page.

- The allowance is limited to a quarter of the diameter of the thinnest cutter.
- [Skipping corners](#skipping-corners) does not work in this case and is disabled: in a skipped corner, the finishing pass would cut with the full width of the cutter.

## How the cutter moves through the pocket

- The loops of one pocket are linked at depth: the cutter moves to the next loop without rising if it is closer than three cutter diameters. If it is farther, the cutter rises and plunges again.
- The cutter always rises to move to another pocket.
- On every depth pass, the cutter goes straight down at the plunge rate.
- If a laser is chosen, each loop is done once, without depth. The offset from the contour takes the [shape of the spot](help:tooldatabase/tool.md#laser-spot) into account.

## Check before the calculation

Before the calculation, the program looks for places the cutter cannot enter and shows a table if it finds any. See [Milling errors](help:gcode/form.md#milling-errors).

## Script

The text of the program is written by the `scripts/pocketoffset.js` script. See [Generation scripts](help:scripting/generate.md).

## From the command line

The `pocket-offset` command builds a pocket from what is selected on the canvas:

```
GGEasy --batch board-F_Cu.gbr \
  -c "select all" \
  -c "pocket-offset tool='mill 1' tool='mill 0.4' side=outside depth=copper" \
  -c "save-gcode out"
```

The `tool` parameter can be repeated up to four times — these are the mills from the largest to the smallest, as in the form. The other parameters: the side `side`, the direction `direction`, the number of passes around `steps`, `skip-short` for several mills, the finishing pass `finish`, `allowance`, `finish-mode`.

`GGEasy --help pocket-offset` prints the full list of parameters with the allowed values. How commands are written and how they end is described in [Command line](help:ggeasy/cli.md#script-commands).
