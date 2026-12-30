# Profile
<!-- help-widget: Profile::Form -->

A profile is a pass of the cutter along a contour: outside it, inside it, or on the line itself. Use it to cut the board out along its outline, cut windows and slots, isolate tracks and engrave lines.

To open it, use the **Profile** button on the **Toolpath** toolbar, the **Toolpaths → Profile** menu or Ctrl+Shift+F. The panel is called “Profile Toolpath”.

![The whole Profile Toolpath panel](images/profile-form.png)

## How to use it

1. Select contours on the canvas: copper, the board outline, lines, shapes.
2. Choose a [tool](help:gcode/form.md#tool) and a [depth](help:gcode/form.md#depth). To cut the board out, choose the depth **B**, the board thickness.
3. Set **Align** and **Direction**.
4. When you cut a board out, place [bridges](bridges.md) so that it does not fall out.
5. Press **Create**.

The common fields (**Depth:**, **Tool:**, **Name:**) and the buttons are described on the [Operation form](help:gcode/form.md) page.

The picture at the bottom of the panel shows how the cutter will move with the selected **Align** and **Direction** options.

## Align
<!-- help-widget: Profile::Form/groupBox -->

Which side of the contour the cutter follows.

| Option | Toolpath | Default name |
|---|---|---|
| **Outside** | Outside a closed contour, one cutter radius away from it: the edge of the cut lies on the contour, and the contour stays whole | Profile Outside |
| **Inside** | Inside a closed contour, one cutter radius away from it: a window is cut out along the contour | Profile Inside |
| **On** | The center of the cutter follows the line itself | Profile On |

Open lines (segments, arcs, lines from DXF):

- **On**: the cutter follows the line. Lines whose ends touch (within the [glue](help:gcode/properties.md#glue) distance) are joined into one pass;
- **Outside**: the cutter runs one radius away from the line, all round it or on one side, see [Open lines](#open-lines);
- **Inside**: a line has no inside, so it is skipped.

Nested contours are machined from the inside out: first the holes and inner contours, and the outer one last. The [Milling sequence](#milling-sequence) setting controls how exactly the contours are grouped.

## Open lines
<!-- help-widget: Profile::Form/cbxOpenSide Profile::Form/lblOpenSide -->

The **Open lines:** list sets how the cutter goes along an open line with **Outside**:

| Option | Toolpath |
|---|---|
| **All round** | Around the line, on both sides of it |
| **On the right** | Only to the right of the line, looking along its direction |
| **On the left** | Only to the left of the line, looking along its direction |

The direction of a line is from its start to its end. You cannot see it on the drawing, so with **On the right** and **On the left** green marks appear at the selected lines on the canvas: the arrow shows the direction, and the circle shows the side the cutter will be on. If it is the wrong side, choose the other one.

![Marks showing the direction and the cutter side at open lines](images/profile-openside.png)

- The cutter goes along the line from start to end and does not go past its ends.
- Lines whose ends touch are joined into one, and they share one mark.
- A roughing pass with a [spiral ramp](#spiral-ramp) goes back and forth. A [finishing](#finishing-pass) pass always goes one way: climb or conventional, as set.
- The list has no effect on closed contours.

## Direction
<!-- help-widget: Profile::Form/groupBox_2 -->

| Option | Meaning |
|---|---|
| **Climb** | Climb milling: the cutter rotates with the feed. The edge is usually cleaner |
| **Conventional** | Conventional milling: the cutter rotates against the feed |

## Trimming
<!-- help-widget: Profile::Form/cbxTrimming -->

The name and the meaning of this check box depend on the **Align** option. Its state is remembered separately for each meaning.

**Trimming** (with **On**): open lines are shortened by the cutter radius at each end, so that the round cutter does not go past the end of the line. A line shorter than the cutter diameter is dropped.

**Corner Trimming** (with **Outside** and **Inside**): a short cut along the bisector (a “dog bone”) is added in inner right angles. A round cutter does not clear a corner completely; with the trimming, the corner of the mating part fits in. Only corners of exactly 90° between straight sections long enough for the cut are trimmed; rounded corners are skipped.

## Finishing pass

The roughing pass runs farther from the contour by the allowance; then, after all the roughing passes, the finishing pass goes exactly along the contour. The fields of the group are described on the [Operation form](help:gcode/form.md#finishing-pass) page. With **On** the group is disabled.

- The allowance also applies to open lines.
- The finishing pass does not cut off the [bridges](bridges.md): it rises above them just like the roughing pass.
- With **Corner Trimming**, both passes make the corner cuts.

## Spiral ramp
<!-- help-widget: Profile::Form/cbxSpiral -->

With **Spiral ramp** on, the cutter goes down to the depth of the next pass gradually as it moves along the contour:

- a closed contour is cut in a spiral going down, pass after pass, with one more lap at full depth at the end to cut off the step left by the spiral;
- an open line is cut in a zigzag: back and forth, going down along the way.

With it off, the cutter goes straight down at the plunge rate on every pass.

If the depth fits into one pass, the spiral still gives a smooth entry instead of a vertical one.

## Bridges
<!-- help-widget: Profile::Form/groupBox_3 -->

Tabs that keep the part you cut out attached to the workpiece. See the [Bridges](bridges.md) page for details.

## Milling sequence
<!-- help-widget: SettingsDialog/cbxProfileSort -->

**Service → Settings**, the **G-Code** → **Profile** tab, the **Milling sequence:** list.

| Option | Order |
|---|---|
| **Grouping by nesting** | By nesting level across the whole board: first all the most deeply nested contours, then the next level, and so on to the outer ones. Within a level, by proximity |
| **Grouping by nesting depth** | By part: each outer contour comes right after its own holes and nested contours. Each contour starts at the point nearest to where the previous one ended |

## Laser

If a laser is chosen, the profile is done once, without depth, bridges or plunging. The beam is turned on along the toolpaths and off between them. Inside and outside, the offset from the contour takes the [shape of the spot](help:tooldatabase/tool.md#laser-spot) into account: an elongated spot touches the contour but does not go beyond it.

## Check before the calculation

With **Outside** and **Inside**, the program looks for places the cutter cannot enter before it calculates the toolpath. If it finds any, it shows a table, see [Milling errors](help:gcode/form.md#milling-errors).

## Script

The text of the profile program is written by the `scripts/profile.js` script. The program passes the bridges to it in the `file.ext` object: pieces of the path and the humps over the bridges. See [G-code generation](help:scripting/generate.md) and [Bridges](help:scripting/bridges.md).

## From the command line

The `profile` command builds a toolpath from what is selected on the canvas:

```
GGEasy --batch board-Edge_Cuts.gbr \
  -c "select all" \
  -c "profile tool='mill 1' side=outside depth=board bridges=4" \
  -c "save-gcode out"
```

The parameters repeat the fields of the form: the side `side`, the direction `direction`, the spiral plunge `spiral`, trimming `trimming`, open lines `open-side`, the bridges `bridges`, `bridge-placement`, `bridge-length`, `bridge-height`, the finishing pass `finish`, `allowance`, `finish-mode`. The command places the bridges itself, according to `bridge-placement`; placing them one by one is possible only in the window.

`GGEasy --help profile` prints the full list of parameters with the allowed values. How commands are written and how they end is described in [Command line](help:ggeasy/cli.md#script-commands).
