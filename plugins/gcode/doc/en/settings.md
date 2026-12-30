# G-code settings
<!-- help-widget: SettingsDialog/tabGCode -->

**Service → Settings**, the **G-Code** tab. Inside it are the **Common Settings** tab and one tab for each operation.

The changes take effect when you click **OK** in the settings window.

![Settings window](images/gcode-settings.png)

## Common Settings

### Postprocessor
<!-- help-widget: SettingsDialog/cbxPost -->

The **Postprocessor (CNC controller dialect):** list selects the G-code dialect for the controller of your machine: grbl, LinuxCNC, Mach3, Fanuc, etc. Below the list are the description of the selected post and the file extension it produces.

If the post has its own options, the **Postprocessor options** group appears below: coolant, drilling cycles, your own lines at the start and the end of the program, etc. Each post has its own, see [Postprocessor options](posts.md#postprocessor-options).

The **Edit** button opens the chosen post in the [script editor](help:scripting/editor.md), and **Open scripts folder** opens the `scripts` folder with the posts and the generation scripts. For where it is, see [Generation scripts](help:scripting/index.md#where-the-scripts-are).

For details, see the [Postprocessors](posts.md) page.

### Project folder
<!-- help-widget: SettingsDialog/chbxSameGFolder -->

**Save the G-Code to the project folder.** — when on, the window for saving G-code opens in the folder of the project file. When off, it opens in the folder where you saved last time. See [Saving G-code](save.md#folder).

### Comment with parameters
<!-- help-widget: SettingsDialog/chbxInfo -->

**Add a comment with the parameters G-Code** — comments are written to each program after the header: name, program, source files with the number of objects taken from them, tool, tool stepover, feed rate in mm/s, pass depth, depth, side. The comments are written in the style of the selected postprocessor: `;` or `( )`.

### Offset calculation
<!-- help-widget: SettingsDialog/cbxOffsetMethod -->

The **Offset calculation:** list selects how offsets from a contour are calculated: pocket passes, machining boundaries, etc.

| Method | What it is |
|---|---|
| **Standard (recommended)** | The proven calculation, on by default |
| **Fast (experimental)** | The new calculation. Where it fails, GGEasy switches to the standard one by itself |

When you select the fast calculation, GGEasy asks you to confirm, and a warning stays below the list: toolpaths may contain errors, so check every program before milling.

The choice applies to new calculations. Finished toolpaths do not change until you recalculate them.

### Machine axes skew
<!-- help-widget: SettingsDialog/grbxSkew -->

The X and Y axes of a machine are never at an exact right angle. As long as everything is made on one machine, you do not notice it. But if you drill the board on one machine and expose or cut it on another, the holes and the pattern do not match. GGEasy can output G-code with the opposite skew, so that the part comes out rectangular.

Each kind of tool has its own compensation: the **Mill** row applies to programs with an end mill, a drill or an engraver, and the **Laser** row to programs with a laser.

| Field | What to enter |
|---|---|
| **Side X**, **Side Y** | Sides of the rectangle as drawn, mm |
| **Diagonal ⟋** | From the near left corner to the far right one, mm |
| **Diagonal ⟍** | From the near right corner to the far left one, mm |

Below the fields, GGEasy shows the angle between the axes and the deviation per 100 mm. If at least one diagonal is zero, there is no compensation.

How to measure:

1. Set the diagonals to zero and click **OK**: you need to measure the machine without compensation.
2. Cut a rectangle on the machine, for example 100 × 100 mm, with the [Profile](help:gcprofile/index.md) operation, outside the contour.
3. While the part is still on the table, mark the near left corner, the one where X and Y are smallest.
4. Measure both diagonals and enter them in the row of your machine.
5. To check, save the G-code again and cut a second rectangle: its diagonals should now be equal.

The larger the rectangle, the better the accuracy: a caliper error of 0.02 mm with a 100 mm side gives a deviation of about 0.014 mm per 100 mm, and half that with a 200 mm side.

Good to know:

- Only the angle between the axes is corrected. If the sides themselves have the wrong size, adjust the steps per millimeter in the machine controller.
- The X axis is taken as straight, and the zero point stays in place. The board side does not matter.
- The compensation is applied to the G-code text of all toolpaths in the project right after **OK**; you do not need to turn it on separately. Toolpaths on the canvas are drawn without the compensation, but the [G-code viewer](viewer3d.md) shows it.
- With the compensation, a circle becomes slightly elongated and is written as several arcs. The deviation is no more than 0.005 mm; with a postprocessor that replaces arcs with chords, the chord tolerance is added to it.
- If **Add a comment with the parameters G-Code** is on, a line with the angle of the axes is added to the comment.

Red text means that the numbers do not look like a measurement and the compensation is not applied: the diagonals do not fit the sides, or the skew is more than 3°. Check that the dimensions are in millimeters and the sides are not swapped.

## Operation tabs

The tab of each operation has the internal name of the operation: **Profile**, **PocketOffset**, **PocketRaster**, **Drilling**, etc.

**G-code generation script:** — the path to the script that writes the G-code text of this operation. By default it is `<name>.js` in the [scripts folder](help:scripting/index.md#where-the-scripts-are), where the name is the internal name of the operation in lowercase: `profile.js`, `pocketoffset.js`, etc. If you clear the field, the default script is used.

| Button | What it does |
|---|---|
| **Browse...** | Choose your own `.js` file |
| **Edit** | Open this script in the [script editor](help:scripting/editor.md) |
| **Default** | Enter the path to the default script |

A script inside the program folder is stored as a relative path, so you can move GGEasy to another folder together with the scripts. If the stored script is missing, the default one is used.

### Script options
<!-- help-widget: AbstractFileSettings/grbxScriptOptions -->

Below the path are the options declared by the script itself, in the same tree as the [options of the postprocessor](posts.md). A value that differs from the default is bold. A script without options shows no group. If the script has an error, the error is shown instead.

Two of the built-in scripts have options: the [milling sequence](help:gcprofile/index.md#milling-sequence) of a profile and the [drill retract](help:gcdrill/index.md#retract-between-passes). You can add options to your own script of any operation, see [G-code generation](help:scripting/generate.md#options).

To learn what a generation script is and how to edit it, see the [Generation scripts](help:scripting/generate.md) page.
