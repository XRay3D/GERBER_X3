# GGEasy

GGEasy prepares G-code programs for making printed circuit boards on a CNC mill or a laser. It works from the files that PCB CAD exports: Gerber (copper layers, board outline, solder mask) and Excellon (drilling), as well as from DXF drawings and STEP 3D models.

What the program does:

- opens Gerber, Excellon, DXF and STEP files and shows them on one canvas;
- builds toolpaths: profiles, pockets, drilling, thermal reliefs, Voronoi track isolation, crosshatching, thread milling;
- keeps a tool database: end mills, drills, engravers, lasers;
- draws additional shapes: circles, rectangles, polylines, arcs, text;
- writes G-code files through a postprocessor for the dialect of your machine;
- saves all your work in a project file, `*.g2g`.

![Main window with an open project](images/ggeasy-main.png)

## Workflow

1. Open the board files: **File → Open...** (`Ctrl+O`), or drag them onto the canvas with the mouse. More about the formats: [Gerber](help:file_gerber/index.md), [Excellon](help:file_excellon/index.md), [DXF](help:file_dxf/index.md), [STEP](help:file_step/index.md).
2. Check the files in the **Files** tree: turn on the ones you need, turn off the rest, and set the side to **Bottom** for bottom layers. See [File tree](files.md).
3. Set the work area and the reference points. Select the board outline on the canvas and choose **Service → Autoplace All Refpoints**: the program places the **G-Code Zero Point** and **G-Code Home Point** markers and the pins around the selected objects. The workpiece and clearance height settings are in **Service → G-Code Properties** (`Ctrl+Shift+G`), see [G-code](help:gcode/index.md).
4. Set up your tools in **Service → Tool Base**, see [Tool database](help:tooldatabase/index.md).
5. Create the toolpaths. Choose an operation in the **Toolpaths** menu or on the toolbar: [Profile](help:gcprofile/index.md), [Pocket Offset](help:gcpocketoffset/index.md), [Pocket Raster](help:gcpocketraster/index.md), [Drill](help:gcdrill/index.md), [Thermal](help:gcthermal/index.md), [Crosshatch](help:gchatching/index.md), [Voronoi](help:gcvoroni/index.md), [Thread](help:gcthread/index.md). In the form on the right, choose the tool and the settings, select objects on the canvas and click **Create**. The fields that all forms share are described in [G-code](help:gcode/index.md).
6. Check the toolpaths on the canvas. Finished toolpaths appear in the tree, in the **GCode** folder.
7. Save the toolpaths to files: right-click a toolpath in the tree → **Save Toolpath**, or **File → Save Selected Tool Paths...** (see [File menu](window.md#file-menu)).
8. Save the project: **File → Save project** (`Ctrl+S`). See [Project](project.md).

Additional shapes (circle, rectangle, text and others) are drawn with the buttons of the **Graphics Items** toolbar, see [Shapes](help:shape/index.md).

## Help topics

- [Main window](window.md) — menus, toolbars, status bar, log.
- [File tree](files.md) — columns, visibility, side, context menus.
- [Canvas](view.md) — zoom, scrolling, selection, grid, snapping, rulers and measuring.
- [Project](project.md) — the `.g2g` file, recent files, reloading changed files.
- [Settings](settings.md) — the **Settings** window.
- [Keys](keys.md) — all keyboard shortcuts.
- [Help window](help.md) — contents, search, help on a control (`F1`, `Shift+F1`).
- [Updates and About](updates.md).
- [GGEasy on Mac](macos.md) — installation, first start, differences.
- [Command line](cli.md).

## Help on a control

Press `F1` to open help on the control that has the focus, or press `Shift+F1` and click any part of the window: a form field, a button, a menu item, an object on the canvas. More in [Help window](help.md).
