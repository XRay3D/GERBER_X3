# File tree
<!-- help-widget: MainWindow/treeView MainWindow/treeDockWidget -->

The **Files** window on the left shows everything in the project, in folders by kind:

- **Gerber Files**, **Excellon**, **Dxf Files**, **STEP Models** — the open board files (the folder names are set by the file plugins);
- **GCode** — the created toolpaths. Several toolpaths of one program are collected in a nested folder;
- **Shapes** — the shapes you have drawn.

A folder appears when its first item is added. A new item is selected in the tree right away.

![The Files tree with Gerber folders](images/ggeasy-filetree.png)

## Columns

| Column | Contents |
|---|---|
| Name | Color icon, visibility check box and name. The tooltip of the name shows the full path to the file |
| Side | Board side: **Top** or **Bottom** |
| Type | How the objects of the file are shown and processed. The options come from the file plugin; the tooltip of each option explains it |

- The **check box** in the **Name** column shows or hides the item on the canvas. Hidden toolpaths are not included in **File → Save Selected Tool Paths...** when no toolpath is selected in the tree.
- To change **Side** or **Type**, click the cell: a list opens.
- Selecting the row of a Gerber file in the tree brings its objects on the canvas in front of the others.

## Double-clicking a name

- A **toolpath** — opens its form in the right panel with the settings it was created with. You can change the settings and create the toolpath again, see [G-code](help:gcode/index.md).
- A **board file** or a **shape** — leaves only this item on the canvas and hides the other items of the same folder (the same as **Hide other**).
- A **folder** — expands or collapses it.

## Context menu

Right-click to open the menu. Its items depend on what you clicked.

### Folder

| Folder | Items |
|---|---|
| Board files | **Close All Files** — removes all files of the folder from the project (asks “Really?” first) |
| GCode | **Delete All Toolpaths** (asks for confirmation), **Save Selected Tool Paths...** — the same as **File → Save Selected Tool Paths...** |
| Shapes | **Delete All Shapes** (asks for confirmation) |

### Item

Each kind of item has its own menu. The most common items are:

- **Hide other** — leave only this item of its folder visible;
- **Show source** — the text of the file or the toolpath in a separate window;
- **Change color** — the color of the file on the canvas;
- **Close** — remove the file from the project;
- **Save Toolpath**, **Delete Toolpath** — for toolpaths.

The full list is in the help for each kind of item: [Gerber](help:file_gerber/index.md), [Excellon](help:file_excellon/index.md), [DXF](help:file_dxf/index.md), [STEP](help:file_step/index.md), [toolpaths](help:gcode/index.md), [shapes](help:shape/index.md).

If several rows are selected, the menu also has **Delete Selected**, which removes all selected items from the project. If the selection includes board files, it also has **Transform**.

## Transform
<!-- help-widget: TransformDialog -->

**Transform** rotates, moves and scales the board files selected in the tree (or the file you clicked). The **Affine Transform** window:

| Field | What it sets | Limits |
|---|---|---|
| Angle: | Rotation | −360…360° |
| Translate X:, Translate Y: | Shift | −1000…1000 mm |
| Scale X:, Scale Y: | Scale along the axes, up to 5 decimal places (for unit conversion: inches — 25.4, mils — 0.0254); a negative value mirrors the file | −1000…1000 |

- Changes are visible on the canvas at once, while the window is open.
- The window first shows the values of the first selected file; new values are applied to all selected files.
- You cannot accept the window with a zero scale.
- Canceling the window returns the files to their previous position.

![The Affine Transform window](images/ggeasy-transform.png)

## Loading files
<!-- help-widget: LoadProgressDialog -->

Files are parsed in the background, so the program stays responsive. If loading takes longer than a fraction of a second, the **Loading files** window appears:

- one row per file: the name (full path in the tooltip), the progress and a cancel button;
- at the bottom, the overall progress “Done: N of M” and the **Cancel all** button;
- closing the window cancels all loading.

The same window shows a `*.g2g` project being opened: one row per file of the project. The files of a project are read one after another: the bar runs for the one being read, it is half full for the ones already read, and a row goes away when its file is on the canvas. Cancel in any row stops the whole opening: the program finishes the current file, and the project stays empty. While a project is being opened, the other windows of the program do not react to the mouse and the keyboard.

The window hides by itself when all files are loaded. Loading errors are shown in the **Logging** window, see [Log](window.md#log).

You can also open files by dragging them onto the canvas. If a file is already in the project, the program offers to reload it. If a board file has changed on disk, the program offers to read it again, see [Files changed on disk](project.md#files-changed-on-disk).

<!-- screenshot: ggeasy-loading.png — the “Loading files” window with two files being loaded -->
