# Toolpaths in the project tree

All toolpaths you create are collected in the **GCode** folder of the project tree. Each row is one toolpath: its path on the canvas and its G-code text.

![Project tree](images/gcode-tree.png)

## Toolpath name in the tree

A row in the tree is made up of three parts:

```
Profile Outside_M-D1MM_TS
```

- `Profile Outside` — the program name from the **Name:** field of the form;
- `M-D1MM` — the tool code;
- `_TS` — the top side of the board, `_BS` — the bottom side.

Tool codes:

| Code | Tool |
|---|---|
| `M-D1MM` | End mill, Ø1 mm |
| `V-D0.1MMA30DEG` | Engraver: 0.1 mm tip, 30° angle |
| `L-D0.2MM` | Laser, round spot Ø0.2 mm |
| `L-W0.1H0.3A30MM` | Laser, 0.1×0.3 mm spot at an angle of 30° |
| `D-D0.8MM` | Drill, Ø0.8 mm |
| `T-D3MM` | Thread mill, Ø3 mm |

A toolpath whose text was [edited by hand](viewer3d.md#editing-the-text) has `[edited]` at the end of its name, or `[outdated edit]` if the edit is outdated.

The tooltip of a row shows the short name and the full name; after saving, the full name is the path to the file on disk.

## A program with several files

One calculation can produce several files. For example, a [pocket](help:gcpocketoffset/index.md) made with several tools gives one file per tool. Such files are collected in a subfolder with the name of the program. When only one file is left in the program, the subfolder disappears.

## Visibility

The check box to the left of the name shows and hides the toolpath on the canvas. It also chooses the toolpaths for the **Save Selected Tool Paths...** command when no toolpath is selected in the tree: in that case, only the visible ones are saved. See [Saving G-code](save.md#saving-selected-toolpaths).

**Hide other** in the context menu leaves only this toolpath visible.

## Side

The **Side** column shows which side of the board the toolpath is for: **Top** or **Bottom**. Click it to open a list where you can change the side. The toolpath is then mirrored but not recalculated: if the laser spot is elongated and [rotated](help:tooldatabase/tool.md#laser-spot), GGEasy warns you that the toolpath has to be created again.

For the bottom side, GGEasy mirrors the toolpath about the midpoint between the pins (along the X axis), so that you can flip the board over on the pins. The toolpath on the canvas does not change when you change the side; only the G-code text does. The text is rebuilt at once, and an open viewer window is updated too.

## Renaming

Select a toolpath and press F2. You edit the program name; GGEasy adds the tool code itself.

## Editing a toolpath

Double-click a toolpath to open the panel of its operation in edit mode:

- the fields of the form are filled with the parameters the toolpath was calculated with: tool, depth, side, direction, etc.;
- the visibility of the project files returns to what it was at the moment of calculation;
- the objects the toolpath was calculated from are selected on the canvas.

The tool in the form is a copy made during the calculation: it may no longer be in the tool database.

In edit mode, the **Create** button is called **Update**. It recalculates the toolpath and puts the result in place of the old one, together with all its files. If you change the name while editing, GGEasy asks whether to rename the toolpath or save it as a new one, see [The name is already in use](form.md#the-name-is-already-in-use).

## Toolpath context menu

| Item | What it does |
|---|---|
| **Save Toolpath** | Writes the G-code to a file, see [Saving G-code](save.md#saving-one-toolpath) |
| **Hide other** | Hides the other toolpaths of the same tree level on the canvas |
| **Show source** | Opens the G-code text and its 3D view, where you can also edit the text, see [G-code viewer](viewer3d.md) |
| **Delete Toolpath** | Deletes the toolpath from the project |

## Folder context menu

| Item | What it does |
|---|---|
| **Delete All Toolpaths** | Deletes all toolpaths of the project after the question “Really?” |
| **Save Selected Tool Paths...** | The same as **File → Save Selected Tool Paths...**, see [Saving G-code](save.md#saving-selected-toolpaths) |
