# Saving G-code

Toolpaths live in the project and are saved with it. The G-code file for the machine is written separately, with one of the two commands below. Before writing, the G-code text is rebuilt using the current [G-code properties](properties.md) and the selected [postprocessor](posts.md).

## Saving one toolpath

Context menu of a toolpath in the tree → **Save Toolpath**.

The “Save GCode file” window opens. The default file name is the name of the toolpath, and the filter is “GCode (*.extension)”. The postprocessor sets the extension: `tap`, `nc`, `ngc`, `gcode`, etc.

## Saving selected toolpaths

**File → Save Selected Tool Paths...**, the same button on the **File** toolbar, or **Save Selected Tool Paths...** in the context menu of the **GCode** folder.

The toolpaths selected in the tree are saved. If no toolpath is selected in the tree, all toolpaths with the visibility check box on are saved. They are grouped by tool and board side:

- A toolpath with a unique combination of tool and side is written to its own file. The default name is the name of the toolpath with the side suffix `_TS` or `_BS`.
- Several toolpaths with the same tool and side are written to **one** file. The default name is the tool code with the side suffix, for example `M-D1MM_TS`. The postprocessor header is taken only from the first toolpath, and the footer only from the last one. The comment “Contains files:” at the start of the file lists the toolpaths in it.
- A toolpath [edited by hand](viewer3d.md#editing-the-text) is always written to its own file.

A save window opens for each file. If you cancel any of them, the remaining files are not saved.

Saved toolpaths are hidden on the canvas and their check boxes in the tree are cleared, so only the toolpaths that are not saved yet stay visible. If there are no selected or visible toolpaths, the message “No selected toolpath files.” appears.

## Folder

If **Save the G-Code to the project folder.** is on in the [settings](settings.md#common-settings), the save window opens in the folder of the project file. If you save G-code to another folder, that folder is offered until you close GGEasy.

If the setting is off, the folder where you last saved G-code is offered.

## Before saving

If the pins are not placed, GGEasy warns you: “Board dimensions may have changed…” and asks whether to continue saving. Click **No**, select the working objects and choose **Service → Autoplace All Refpoints**.

If the text of a toolpath was [edited by hand](viewer3d.md#editing-the-text) and the settings have changed since then, GGEasy asks what to write: **Save as Is** writes the edited text, and **Take the Calculated** writes the new one and drops the edit.

If there is an error in the postprocessor script, the file is not written. The message “Cannot write file…” appears with the text “Error in the post-processor script:” and a description of the error. See [Postprocessors](help:scripting/postprocessor.md#errors-in-a-post).

## What is written to the file

From top to bottom:

1. The postprocessor header: units, plane, spindle start, etc.
2. A rise to **Safe Z** (for a laser, to Z0).
3. Comments with the parameters, if **Add a comment with the parameters G-Code** is on in the [settings](settings.md#common-settings): name, program, sources, tool, tool stepover, feed rate, pass depth, depth, side.
4. The toolpaths. For each one: rapid move, descent, cutting and rise, see [heights](properties.md#g0-properties).
5. A rise to **Safe Z**; for a laser, switching the beam off and moving to the **Home** point.
6. The postprocessor footer.

Coordinates in the file are measured from the **Zero** marker, see [Markers Position](properties.md#markers-position). If a [layout](properties.md#layout) is set, the toolpaths are repeated for each copy of the board.
