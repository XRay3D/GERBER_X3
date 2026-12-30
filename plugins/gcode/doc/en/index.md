# Operations and G-code programs

An operation builds a toolpath from the objects selected on the canvas: it cuts around a contour, clears a pocket, drills holes and so on. The result is a G-code program for a CNC machine. It appears in the project tree as a toolpath, is shown on the canvas and can be saved to a G-code file.

This section describes what all operations have in common. Fields that only one operation has are described on the page of that operation.

## Types of operations

Start an operation from the **Toolpaths** menu or with a button on the **Toolpath** toolbar. The buttons and the menu items have the same names.

| Button | Keys | What it does | Help |
|---|---|---|---|
| **Profile** | Ctrl+Shift+F | A pass along a contour: outside, inside or on the line itself; bridges | [Profile](help:gcprofile/index.md) |
| **Pocket Offset** | Ctrl+Shift+P | Clears a pocket with concentric passes, using up to four tools | [Pocket](help:gcpocketoffset/index.md) |
| **Pocket Raster** | Ctrl+Shift+R | Clears a pocket with parallel rows (raster); laser exposure | [Raster pocket](help:gcpocketraster/index.md) |
| **Drill** | Ctrl+Shift+D | Drills holes | [Drilling](help:gcdrill/index.md) |
| **Thermal** | Ctrl+Shift+T | Thermal reliefs around pads | [Thermal relief](help:gcthermal/index.md) |
| **Crosshatch** | Ctrl+Shift+C | Crosshatching | [Crosshatch](help:gchatching/index.md) |
| **Voronoi** | Ctrl+Shift+V | Isolation based on a Voronoi diagram | [Voronoi diagram](help:gcvoroni/index.md) |
| **Thread** | Ctrl+Shift+H | Thread milling | [Thread](help:gcthread/index.md) |
| **Scripted** | Ctrl+Shift+J | A toolpath built by a JavaScript script: isolation in several passes, a chamfer, a fill of your own | [Scripted](help:gctoolpath/index.md) |

The operation buttons and the **G-Code Properties** button work as toggles: a pressed button opens its panel to the right of the canvas, and the previous panel closes.

## How to create a toolpath

1. Open the board files (Gerber, Excellon, DXF, STEP, etc.) or draw shapes. See [GGEasy](help:ggeasy/index.md).
2. Check the [G-code properties](properties.md): board and copper thickness, safe heights, position of the zero point.
3. On the canvas, select the objects to build the toolpath from. An operation uses **only what is selected**.
4. Open the operation with a button on the **Toolpath** toolbar, from the **Toolpaths** menu or with a keyboard shortcut.
5. Choose the tool and the depth, then fill in the fields of the operation. The common fields are described on the [Operation form](form.md) page.
6. Check the name in the **Name:** field and click **Create**.

The calculation runs in the background, so the main window stays responsive. A progress bar replaces the **Close** button, and the **Create** button turns into **Cancel**. When the calculation is finished, the toolpath appears on the canvas and a new row appears in the **GCode** folder of the project tree.

![Main window with an operation form](images/gcode-create.png)

Drilling works differently: you choose the file and the holes in the form itself. For details, see the [Drilling](help:gcdrill/index.md) help.

## What next

- View the finished program as text and in 3D: [G-code viewer](viewer3d.md).
- Run all toolpaths of the project on the stock and see what is left of it: [Machining preview](machining.md).
- To change the parameters and recalculate, double-click the toolpath in the tree: [Toolpaths in the project tree](tree.md#editing-a-toolpath).
- Write a file for the machine: [Saving G-code](save.md).
- Choose the dialect of your machine (grbl, LinuxCNC, Mach3, Fanuc…): [Postprocessors](posts.md).

## Where the G-code text comes from

GGEasy calculates the toolpath, and JavaScript scripts turn it into G-code text. The operation script decides how to follow the toolpath and in what order, and the [postprocessor](posts.md) decides which words to write for your machine. The scripts are in the data folder of the program, and you can edit them in the [script editor](help:scripting/editor.md). See [Generation scripts](help:scripting/generate.md).

The G-code text is rebuilt when you create or save a toolpath, change the board side, confirm the [G-code properties](properties.md) with the **Ok** button, or change the [axes skew compensation](settings.md#machine-axes-skew). After each full rebuild, the G-code text without comments is copied to the clipboard.
