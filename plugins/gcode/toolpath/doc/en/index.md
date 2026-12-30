# Scripted
<!-- help-widget: Toolpath::Form -->

The **Scripted** operation builds the toolpath with a JavaScript program. The script takes what is selected on the canvas and puts the paths together from the same steps the built-in operations are made of: offset, contours, loops, zigzag, order of travel. This is how you make an operation the program does not have: several isolation passes, a chamfer on an edge, a fill of your own.

Seven scripts are included, and you can add your own — see [Writing a script](help:scripting/toolpaths.md). The script does not write the G-code text: it names a ready output strategy, and the [postprocessor](help:gcode/posts.md) chooses the words.

To open the form, use **Toolpaths → Scripted**, the **Scripted** button on the toolbar, or **Ctrl+Shift+J**.

The fields common to all operations (**Tool**, **Depth**, **Name**, the **Create** and **Close** buttons) and the rules for selecting objects are described in [Operations](help:gcode/index.md).

![Scripted operation form](images/gctoolpath-form.png)

## Workflow

1. Select the objects on the canvas.
2. Select a tool and set the **Depth**.
3. Choose a script in the **Script:** list.
4. Set the side, the direction and the options — those the script has shown.
5. Click **Create**.

## Script
<!-- help-widget: Toolpath::Form/cbxScript Toolpath::Form/pbEdit Toolpath::Form/pbReload Toolpath::Form/pbFolder Toolpath::Form/lblError -->

| Item | What it does |
|---|---|
| **Script:** | The list of the `*.js` files in `toolpaths` in the [scripts folder](help:scripting/index.md#where-the-scripts-are) |
| **Edit the script** (button) | Opens the script in the [script editor](help:scripting/editor.md) |
| **Read the script again** (button) | Reads the selected file again. Usually you do not need it: the form itself notices that the file has changed or that a new one has appeared in the folder |
| **Open the folder of toolpath scripts** (button) | Opens the folder in the file manager |
| Red line | A script error: the file name, the line number and the text. While it is shown, the **Create** button is disabled |

GGEasy updates the built-in scripts [by the same rules](help:scripting/index.md#where-the-scripts-are) as the generation scripts: your edits are not lost. The [script editor](help:scripting/editor.md) restores an original script.

## Side and direction
<!-- help-widget: Toolpath::Form/grbxSide Toolpath::Form/grbxDirection -->

The **Side** (**Outside**, **Inside**, **On**) and **Direction** (**Climb**, **Conventional**) groups are shown only for the scripts that ask for them. So is the [**Finishing pass**](help:gcode/form.md#finishing-pass) group. What they mean is up to the script; in the built-in ones they mean the same as in the [profile](help:gcprofile/index.md) and the [pocket](help:gcpocketoffset/index.md).

## Script options
<!-- help-widget: Toolpath::Form/scriptOptions -->

The tree below the list holds the options the script itself declares: the labels, limits, groups and tooltips are taken from it. A click on a row opens the value field; a value that differs from the default of the script is shown in bold. The tree works the same way as the [postprocessor options](help:gcode/posts.md#postprocessor-options). A script without options has no tree.

- The program remembers the last values separately for each script, between runs too.
- A script can fit its options to the tool: when another tool is chosen, it puts in its own values — this is how `chamfer.js` takes the chamfer angle from the angle of the engraver.
- A toolpath stores the values it was calculated with. When you [edit a finished toolpath](help:gcode/tree.md), the form restores the script, these values, the side, the direction and the tool.

## Built-in scripts

| File | What it builds | Options |
|---|---|---|
| `isolation.js` | Several isolation passes around the selected copper, each next one farther from it | **Passes** — how many; **Overlap, %** — how much a pass overlaps the previous one |
| `pocket.js` | A pocket of concentric loops — the same chain of steps as the built-in [pocket](help:gcpocketoffset/index.md) with one tool. A sample of how a built-in operation reads as a script | none |
| `hatch.js` | A zigzag fill at an angle with a pass along the walls | **Step, mm** (0 — the stepover of the tool); **Angle, °**; **Pass along the walls** — no pass, first or last |
| `profile.js` | A pass along the contour of the selection — outside, inside or on the line itself — with dog-bones in the inner corners | see below |
| `chamfer.js` | A chamfer or a rounded edge on the edge of the selection | see below |
| `groove.js` | A groove or a step open at the ends of the part: the cutter runs past the edge and leaves no radii in the corners, and it ignores the bites that deeper holes take out of the walls. Select the floor of the groove | **Open sides** — on which sides of the canvas the groove runs out; **Overrun, mm** (0 — the cutter diameter); **Straighten the walls** — turn off if the floor is not convex |
| `outline.js` | The outer contour of a part without its holes: cut it out of the blank. Select the whole view of the model | none; can make a [finishing pass](help:gcode/form.md#finishing-pass) |

### Profile with dog-bones

The `profile.js` script follows the contour of the selection, as the [profile](help:gcprofile/index.md) does, and trims the inner corners: a round cutter leaves its radius in a corner, and a part with a sharp corner does not fit into such a slot. Unlike the built-in **Corner Trimming**, here you choose the shape of the dive, the range of angles and the overcut.

| Option | What it sets |
|---|---|
| **Corner relief** | Whether to make the dives. Without them this is a plain profile |
| **Dive** | `bisector` — along the bisector of the corner (a “dog-bone”); `wall-in`, `wall-out` — along the incoming or the outgoing wall (a “T-bone”) |
| **Corners from, °**, **Corners up to, °** | In which angles between the walls the dive is made |
| **Overcut, mm** | How much farther to dive than the geometry requires |
| **A bone that does not fit** | A wall at the corner is shorter than the bone — for example, at the end of a slot 2 mm wide made with a 1.9 mm cutter. `sideways` — dive sideways: along the short wall, into the long one, no farther than the cutter radius; this makes a “T” at the end of the slot. `skip` — leave the corner as it is |

With **On** the cutter follows the lines themselves, and there are no bones: a line has no side to dive to. The same bones can be added to the built-in profile with a [hook script](help:scripting/hooks.md#example-dog-bones-in-profile-corners).

### Chamfer

The `chamfer.js` script cuts a chamfer with any cutter. A chamfer is given the way a drawing gives it — by its width as seen from above and by its angle. The **Depth** in the form is the level of the surface the edge lies in: 0 — the edge is at the surface of the board, more — the edge of a step already milled down to that depth. From that level the chamfer goes down by its height: the width × the tangent of the angle, or the radius for a rounded edge.

Here the depth of the cut is not one number but a surface, and the cutter follows it by its level lines — lap after lap, each deeper and closer to the edge.

| Option | What it sets |
|---|---|
| **Edge** | `chamfer` — a flat chamfer, `round` — an edge rounded by a quarter of a circle |
| **Width, mm** | As seen from above: how far the chamfer goes from the edge into the part. The radius of a rounded edge |
| **Chamfer angle, °** | The angle between the chamfer and the surface of the board, 5…85. A rounded edge does not use it |
| **Level height, mm** | How much deeper each lap is than the previous one. The smaller it is, the smoother the surface and the more laps |
| **Edges** | `all` — all the edges of the selection, `holes` — only its holes. The second one is for the floor of a pocket or a groove: its outer edge is a wall |

**Outside** — the chamfer is on the edge of the selected areas themselves; **Inside** — the selection is treated as a hole, and the chamfer runs along its edge.

An end mill touches the surface with the corner of its bottom and leaves steps as high as the level.

An engraver cuts a chamfer with the side of its cone, so the angle of the chamfer is set by the angle of the cutter itself. When an engraver is chosen in the form, the script puts into the options:

- **Edge** — `chamfer`;
- **Chamfer angle** — by the angle of the cutter: a tip angle of 60° gives a 60° chamfer, 90° — a 45° chamfer;
- **Level height** — the length of the cutting edge (**Length** in the tool). A chamfer not higher than the edge is cut in one lap, a higher one — in several, one edge length per lap.

When an end mill is chosen, the level height goes back to 0.1 mm. The values put in can be changed: they stay until another tool is chosen.

The cutter runs next to the edge, and on the lower laps entirely beyond it. If the outline of the part has not been cut yet, there is material there: a lap deeper than the **Pass (Ap)** of the tool is cut in several depth passes, as in the profile. The passes are counted from the surface of the board, so for an edge below it the upper ones run through the air.

## Result

The default toolpath name is the name of the script file with a capital letter: “Isolation”, “Chamfer”. On the canvas the toolpath looks like a built-in operation with the same output strategy (profile, pocket or raster), unless the script has set a view of its own.

If the script has built nothing — for example, the cutter does not fit between the objects — no toolpath is created. What to do is described in [If no toolpath was created](help:gcode/form.md#if-no-toolpath-was-created).

![Isolation in two passes on the canvas](images/gctoolpath-result.png)

The calculation can be interrupted with the **Cancel** button: it stops the script itself too, even one stuck in an endless loop.

## From the command line

The `toolpath` command builds a scripted toolpath from what is selected on the canvas:

```
GGEasy --batch board-F_Cu.gbr \
  -c "select all" \
  -c "toolpath script=isolation tool='V 30' depth=0.1 passes=3 overlap=30" \
  -c "save-gcode out"
```

`script` is the name of a file in `scripts/toolpaths`, with or without `.js`. The options of the script are written by their names, with dashes instead of capital letters: `stepOver` → `step-over`. The side `side` and the direction `direction` are for the scripts that ask for them. `finish=yes` adds a finishing pass and `allowance` sets its allowance; if the script cannot make one, the command ends with an error. The depth `depth` of this command may be zero: the script decides what it means, for `chamfer.js` it is the level of the edge.

The command does not read the values remembered by the form: the options not named in it take the defaults of the script.

`GGEasy --help toolpath` prints the full list of the common parameters. How commands are written and how they end is described in [Command line](help:ggeasy/cli.md#script-commands).
