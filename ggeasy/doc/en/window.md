# Main window
<!-- help-widget: MainWindow -->

![The whole main window](images/ggeasy-window.png)

Parts of the window:

- **menu bar** — [File](#file-menu), [View](#view-menu), [Edit](#edit-menu), [Service](#service-menu), [Toolpaths](#toolpaths-menu), [Help](#help-menu);
- **toolbars** — buttons for frequent commands, see [Toolbars](#toolbars);
- **Files** — the tree of project files, on the left, see [File tree](files.md);
- **canvas** — in the center: the board, toolpaths, shapes, grid and rulers, see [Canvas](view.md);
- **right panel** — the form of the selected operation or shape, or the G-code properties, see [Right panel](#right-panel);
- **Logging** — program messages, see [Log](#log);
- **status bar** — cursor coordinates and messages, see [Status bar](#status-bar).

The window title shows the project file name. An asterisk after the name means that the project has unsaved changes.

The window position and size, the layout of the panels and the visibility of toolbar buttons are saved on exit.

## File menu
<!-- help-widget: MainWindow/fileMenu -->

![The open File menu](images/ggeasy-menu-file.png)

| Item | Keys | Action |
|---|---|---|
| New project | `Ctrl+N` | Closes the current project and starts a new, unnamed one |
| Open... | `Ctrl+O` | Opens Gerber, Excellon, DXF or STEP files, or a `*.g2g` project. You can select several files at once |
| Save project | `Ctrl+S` | Saves the project. If it has no name yet, asks for one |
| Save project As... | `Ctrl+Shift+S` | Saves the project under a new name |
| Close project "…" | `Ctrl+W` | Closes the project; the item shows its name |
| Save Selected Tool Paths... | — | Saves to files the toolpaths selected in the tree or, if none are selected, all toolpaths visible on the canvas, see below |
| Export PDF... | — | Saves the visible contents of the canvas to a PDF, see below |
| Recent Files... | — | Recently opened board files, see [Recent files and projects](project.md#recent-files-and-projects) |
| Recent Projects... | — | Recently opened and saved projects |
| Print | `Ctrl+P` | Previews and prints the contents of the canvas |
| Exit | `Ctrl+Q` | Closes the program |

`Ctrl+N`, `Ctrl+O` and similar shortcuts are the standard ones of your system, so they may differ from system to system. The menu shows the actual shortcut next to each item. The full list is on the [Keys](keys.md) page.

**Open...** If a `*.g2g` project is among the selected files, only the project is opened and the other files are not loaded. If a file is already in the project, the program offers to reload it: “Do you want to reload file …?” For loading large files, see [Loading files](files.md#loading-files).

**New project**, **Close project**, **Exit.** If the project has unsaved changes, the program asks “The document has been modified. Do you want to save your changes?” You can save them, discard them or cancel closing. If there are no changes but the project contains files, the program asks “Do you want to close this project?”

**Save Selected Tool Paths...** saves the toolpaths selected in the tree. If none are selected, it saves the ones currently visible on the canvas (turned on in the tree). Toolpaths with the same tool and the same board side are written to one file: the suggested file name comes from the tool, and the beginning of the file lists the toolpaths it contains. Every other toolpath goes to its own file. The program asks for the name of each file. The board side is added to the suggested name: `_TS` for top, `_BS` for bottom. Saved toolpaths are hidden from the canvas, so only unsaved ones stay visible. If there are no selected or visible toolpaths, the program says “No selected toolpath files.” You can also save a single toolpath from the tree: right-click it → **Save Toolpath**. For the G-code file format and postprocessors, see [G-code](help:gcode/index.md).

If the board has changed and the pins have not been placed again since, the program warns you before saving toolpaths: “Board dimensions may have changed…” and asks whether to continue. If you answer no, nothing is saved. To place the pins, use **Service → Autoplace All Refpoints**.

**Export PDF...** and **Print** output what is visible on the canvas: the files, toolpaths and shapes that are turned on in the tree. Guides and markers are not included. The PDF page is the size of the contents plus 10 mm margins, at 1:1 scale.

## View menu
<!-- help-widget: MainWindow/vievMenu -->

| Item | Keys | Action |
|---|---|---|
| Best Fit | `F11` | Shows the whole work area of the board with a small margin |
| 100% | `Ctrl+0` | 1:1 scale: a millimeter on the board is a millimeter on the screen |
| Zoom in | `Ctrl++` | Zooms in |
| Zoom out | `Ctrl+-` | Zooms out |
| Zoom to selected | `F12` | Fits the selected objects in the view |

For more on zooming, see [Canvas](view.md#zoom).

## Edit menu
<!-- help-widget: MainWindow/editMenu -->

| Item | Keys | Action |
|---|---|---|
| Select all | `Ctrl+A` | Selects all visible objects on the canvas. If an operation form is open, selects only the objects of its preview |
| Undo | `Ctrl+Z` | Undoes the last action with shapes |
| Redo | `Ctrl+Shift+Z` | Restores the undone action (on Windows also `Ctrl+Y`) |

You can undo creating, deleting and any editing of [shapes](help:shape/editing.md#undo); while a shape is being drawn, undo removes its last point. Undo does not affect files and toolpaths. `Esc` clears the selection if the right panel is closed.

## Service menu
<!-- help-widget: MainWindow/serviceMenu -->

| Item | Keys | Action |
|---|---|---|
| Settings | — | The **Settings** window, see [Settings](settings.md) |
| Script Editor | — | Editing of toolpath scripts, postprocessors, hooks and shapes, see [Script editor](help:scripting/editor.md) |
| G-Code Properties | `Ctrl+Shift+G` | Opens the G-code properties of the project in the right panel: workpiece, clearance height, marker positions, board panelization. See [G-code](help:gcode/index.md) |
| Machining Preview | `Ctrl+Shift+M` | Runs all toolpaths of the project on the stock and shows what is left of it, see [Machining preview](help:gcode/machining.md) |
| Tool Base | — | The **Tool Database** window, see [Tool database](help:tooldatabase/index.md) |
| Autoplace All Refpoints | — | Places the **G-Code Zero Point** and **G-Code Home Point** markers and the pins around the selected objects, see below |
| Snap to grid | — | Turns cursor snapping to the grid on and off, see [Snap to grid](view.md#snap-to-grid) |
| Ruler | — | Turns measuring with the mouse on and off, see [Measuring](view.md#measuring) |

**Autoplace All Refpoints.** The bounding box of the objects selected on the canvas becomes the work area of the board. The program places the **G-Code Zero Point** and **G-Code Home Point** markers and four pins around it, with the offsets and in the corners set on the **Utils** tab of the settings window (see [Utils](settings.md#utils-tab)). Then the canvas is fitted to the window. If nothing is selected, the program warns you: “There are no selected items to define the border. The old border will be used.” If you answer no, nothing changes; if you answer yes, the markers are placed around the previous work area. For the markers on the canvas, see [Markers and pins](view.md#markers-and-pins).

## Toolpaths menu
<!-- help-widget: MainWindow/pathsMenu -->

This menu lists the operations that create toolpaths. An item opens the operation form in the right panel. The menu is present only if at least one operation plugin is loaded.

| Item | Keys | Operation |
|---|---|---|
| Profile | `Ctrl+Shift+F` | [Cutting along a contour](help:gcprofile/index.md) |
| Pocket Offset | `Ctrl+Shift+P` | [Pocket with offset passes](help:gcpocketoffset/index.md) |
| Pocket Raster | `Ctrl+Shift+R` | [Pocket with raster passes](help:gcpocketraster/index.md) |
| Voronoi | `Ctrl+Shift+V` | [Voronoi isolation](help:gcvoroni/index.md) |
| Thermal | `Ctrl+Shift+T` | [Thermal reliefs](help:gcthermal/index.md) |
| Drill | `Ctrl+Shift+D` | [Drilling](help:gcdrill/index.md) |
| Crosshatch | `Ctrl+Shift+C` | [Crosshatching](help:gchatching/index.md) |
| Thread | `Ctrl+Shift+H` | [Thread milling](help:gcthread/index.md) |

The item names come from the plugins, and their order depends on which plugins are installed. The fields that all operation forms share are described in [G-code](help:gcode/index.md).

## Help menu
<!-- help-widget: MainWindow/helpMenu -->

| Item | Keys | Action |
|---|---|---|
| GGEasy Help | — | Opens the help window on the first page |
| What's This? | `Shift+F1` | Turns on the “?” pointer: click any part of the window to open help on it |
| About | — | The About window: version, build, license, update check, see [About](updates.md#about) |
| About Qt | — | Information about the version of the Qt library |
| About Plugins… | — | The list of loaded plugins, see [About plugins](#about-plugins) |

`F1` opens help on the control that has the focus. More in [Help window](help.md).

## Toolbars
<!-- help-widget: MainWindow/fileToolBar MainWindow/zoomToolBar MainWindow/tbService MainWindow/toolpathToolBar MainWindow/helpToolBar -->

![Close-up of the main window toolbars](images/ggeasy-toolbars.png)

| Toolbar | Buttons |
|---|---|
| File | New project, Open, Save project, Save project As, Close project, Save Selected Tool Paths, Export PDF |
| Zoom ToolBar | Best Fit, 100%, Zoom in, Zoom out, Zoom to selected |
| Service | Redo, Undo, G-Code Properties, Machining Preview, Tool Base, Autoplace All Refpoints, Snap to grid, Ruler |
| Toolpath | Operations, the same as in the [Toolpaths](#toolpaths-menu) menu |
| Graphics Items | Shapes: Circle, Rectangle, Poly Line, Circle Arc, Text, Script Shape, see [Shapes](help:shape/index.md). Union, Difference, Exclusion, Intersection, Group, Ungroup, see [Operations and groups](help:shape/operations.md) |
| Help | GGEasy Help, What's This? (the “?” pointer, see [Help](help.md)) |

A pressed operation or shape button shows which form is open in the right panel. A pressed shape button also means that you can draw this shape on the canvas with the mouse.

**Which buttons to show.** Right-click the **File**, **Zoom ToolBar**, **Help** or **Graphics Items** toolbar to open the list of its buttons, and clear a check box to hide a button. Your choice is saved.

**Which toolbars to show.** Right-click the menu bar or the **Service** or **Toolpath** toolbar to open a list with the toolbars and the **Logging** window; a check box shows or hides each of them. The **Icon size = 24**, **= 48** and **= 72** items in the same menu set the size of the toolbar icons. The **Toolpath** toolbar, the **Files** tree and the right panel cannot be hidden.

You can drag a toolbar by its left edge to any side of the window. If the window is too narrow for all the buttons, the » arrow at the end of the toolbar opens the rest.

## Right panel
<!-- help-widget: MainWindow/dwCreatePath -->

The right panel shows one form at a time:

- an operation form — after you choose an item in the [Toolpaths](#toolpaths-menu) menu or double-click a toolpath in the tree (the form then opens with the settings of that toolpath). The fields are described in the help of each operation, and the shared fields in [G-code](help:gcode/index.md);
- a shape editor — after you click a button on the **Graphics Items** toolbar or double-click a shape on the canvas, see [Shapes](help:shape/index.md);
- **G-Code Properties** — **Service → G-Code Properties**, see [G-code](help:gcode/index.md).

The panel title is the name of the form. Close the form with its close button or with the cross of the panel; its toolbar button is then released. The panel can be docked on the left or on the right.

## Log
<!-- help-widget: MainWindow/loggingDockWidget -->

The **Logging** window shows program messages: debug messages in gray, warnings in orange, errors in red, information in blue. Each message ends with the source file and line of the program, which is useful in a bug report.

If a file cannot be opened, the window appears by itself with the file name and the reason, for example “Unknown file format”: no plugin recognized the format.

At startup the log records whether graphics acceleration (OpenGL) works and, if it does not, how to turn it on. See [OpenGL](settings.md#opengl) and [Command line](cli.md#graphics-mode).

You can close the window with its cross, drag it to any edge of the main window or make it floating. To bring it back, right-click the menu bar and select the **Logging** check box.

## Status bar
<!-- help-widget: MainWindow/statusbar -->

While the cursor is over the canvas, the status bar shows its coordinates in millimeters:

- **Origin** — coordinates on the canvas, measured from the origin of the files;
- **Zeroed** — coordinates relative to the **G-Code Zero Point** marker, that is, in the coordinate system of the G-code program.

If [snap to grid](view.md#snap-to-grid) is on, the coordinates are those of the snap point. The status bar also shows temporary messages, “Ready” and “File saved”, and hints for menu items.

## About plugins
<!-- help-widget: DialogAboutPlugins -->

**Help → About Plugins…** shows the loaded plugins in three groups: **File Plugins**, **Shape Plugins** and **GCode Plugins** (operations). For each plugin you see its icon, **Name**, **Version** and **Author**; the tooltip of the row is the plugin description.

Plugins are stored in the `plugins` folder next to the program and are loaded at startup; the splash screen shows the progress.

![The About Plugins... window with all three groups](images/ggeasy-plugins.png)
