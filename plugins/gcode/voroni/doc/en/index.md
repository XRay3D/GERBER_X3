# Voronoi
<!-- help-widget: Voronoi::Form -->

The **Voronoi** operation makes isolation from a Voronoi diagram: the cutter goes midway between neighboring conductors, at an equal distance from each of them. The copper is not outlined along the contour of each conductor but divided by separation lines into isolated areas; the copper that the cutter does not touch stays on the board.

To open the form, use **Toolpaths → Voronoi**, the **Voronoi** button on the toolbar, or **Ctrl+Shift+V**.

The diagram is built from the objects selected on the canvas. The fields common to all operations (**Tool**, **Depth**, **Name**, the **Create** and **Close** buttons) and the rules for selecting objects are described in [Operations](help:gcode/index.md). The default toolpath name is “Voronoi”.

![Voronoi form](images/gcvoroni-form.png)

## Workflow

1. On the canvas, select the copper you want to separate, usually the whole layer.
2. Select a tool and set the **Depth**.
3. Choose the **Solver:** and set the **Precision:** and the **Frame Offset:**.
4. Set the **Width:** to 0 to mill a single line, or to more than the cutter diameter to widen the gap.
5. Click **Create**.

## What you get

Each separate body of copper (a conductor with its pads) is one region. A separation line, the skeleton of the Voronoi diagram, runs between neighboring regions. There are no lines between parts of the same body, for example between its outer contour and a hole in it.

A rectangular frame is built around the selection: the bounding box of the objects expanded by the **Frame Offset**. The skeleton is clipped by the frame.

| Width | Result |
|---|---|
| 0 | The cutter follows the skeleton lines and cuts a gap as wide as its diameter. The frame is not milled |
| More than the cutter diameter | A strip of this width, minus the copper, is cut along the skeleton and the frame. The strip is cleared like a pocket, in loops with the **Stepover (Ae)** of the tool. Where the gap between conductors is narrower than the cutter and the pocket does not reach, the cutter follows the skeleton line itself |

With the [**Narrow gaps only**](#narrow-gaps-only) check box selected, only the lines in tight gaps remain, without the strip.

The lines are visited in nearest-neighbor order. The depth is reached in passes set by the **Pass (Ap)** of the tool. The form has no choice of milling direction.

![Finished Voronoi toolpath on the canvas](images/gcvoroni-result.png)

## Narrow gaps only
<!-- help-widget: Voronoi::Form/chbxNarrow Voronoi::Form/dsbxNarrowGap Voronoi::Form/labelNarrowGap -->

A pocket does not separate conductors where the cutter does not fit between them. The **Narrow gaps only** check box keeps exactly these lines of the diagram: the cutter goes along the middle of each such gap and leaves the rest alone.

**Narrower than:** sets which gaps count as narrow, mm, 0…10. 0 (“the tool”) means the gaps that the tool selected in this form does not fit into.

To use it together with a pocket:

1. Make a [pocket](help:gcpocketoffset/index.md) with the main cutter.
2. Open **Voronoi** for the same copper and select a thinner tool, for example an engraver.
3. Select **Narrow gaps only** and enter the diameter of the cutter used for the pocket in **Narrower than:**.

The lines start where the pocket stops. If the cutter is wider than the gap, it cuts into the copper equally on both sides. **Width:** has no effect in this mode.

## Solver
<!-- help-widget: Voronoi::Form/cbxSolver -->

**Solver:** is the library that builds the diagram.

| Option | How it works |
|---|---|
| **BOOST** | Boost.Polygon. Builds the diagram from the segments of the copper contours; arcs are replaced by chords. Curved parts of the skeleton (between a point and a segment) are split into segments with a step of **Precision**. Selected by default |
| **JC_VORONOI** | The jc_voronoi library. Builds the diagram from points: the copper contours are split into points no farther apart than **Precision**. The smaller the step, the smoother the lines and the longer the calculation |

## Parameters
<!-- help-widget: Voronoi::Form/dsbxPrecision Voronoi::Form/dsbxOffset Voronoi::Form/dsbxWidth -->

| Field | What it sets | Units and limits |
|---|---|---|
| **Precision:** | The splitting step: for **BOOST**, of the curved parts of the skeleton; for **JC_VORONOI**, of the copper contours. **JC_VORONOI** also drops fragments shorter than half the step | mm, 0.01…1; 0.1 by default |
| **Frame Offset:** | Distance from the bounding box of the selected objects to the frame | mm, 0…10; 1 by default |
| **Width:** | Full width of the strip along the skeleton, see [What you get](#what-you-get). 0 means no strip | mm, 0…10; 0 by default |

If **Width** is not zero, it must be larger than the cutter diameter at the given depth. If you enter an equal or smaller value, the program shows the message “The width must be larger than the tool diameter!” and sets the cutter diameter plus 0.05 mm. The same check is made when you change the depth or the tool.

## From the command line

The `voronoi` command builds the isolation from what is selected on the canvas:

```
GGEasy --batch board-F_Cu.gbr \
  -c "select all" \
  -c "voronoi tool='V 60' depth=0.1 width=0.5" \
  -c "save-gcode out"
```

The parameters repeat the fields of the form: the solver `solver`, the accuracy `precision`, the frame distance `frame`, the isolation width `width`, only the narrow gaps `narrow` and `narrow-gap`.

`GGEasy --help voronoi` prints the full list of parameters with the allowed values. How commands are written and how they end is described in [Command line](help:ggeasy/cli.md#script-commands).
