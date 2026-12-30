# Machining preview
<!-- help-widget: GCode::SimDialog -->

The window runs the toolpaths of the project on a stock and shows what is left of it: isolation grooves, holes, threads, the board cutout. The machining can be played back in time, at the speed of the machine or faster.

To open it: **Service → Machining Preview** (`Ctrl+Shift+M`) or the same button on the **Service** toolbar. The **Machining** button in the [G-code viewer](viewer3d.md) opens it with that one toolpath.

![Machining preview window](images/gcode-machining.png)

What runs is the G-code text, the very text the machine gets: with the postprocessor, board panelization, drilling cycles and the [axes skew compensation](settings.md#machine-axes-skew). There is one window per program; it updates by itself when a toolpath is recalculated, added or deleted and when the [G-code properties](properties.md) change. The view is kept.

## Stock

- The outline is the board frame from the [G-code properties](properties.md). If there is no frame, the stock is built around all toolpaths with a small margin.
- The board thickness and the copper thickness come from the same place. Copper is shown as a layer of its thickness on the top and on the bottom, with laminate under it. If you machine a sheet of metal or plastic and not a board, check **No copper** and choose the color of the stock.
- Toolpaths of the top and of the bottom side cut the same stock: you can turn it and look from below. Where the cuts from the top and from the bottom meet, there is a through hole.

The tool shape comes from the [tool database](help:tooldatabase/index.md): an end mill has a flat end, an engraver has a cone, a drill has a point cone. A laser removes no material and leaves a trace as wide as its spot.

A thread mill removes the hole at the major diameter of the thread, and the turns themselves are drawn on the wall: their pitch and hand are taken from the moves of the program. The pitch and the number of holes are written in the **Tool** column.

A rapid move (G0) through the material cuts too, and its trace is painted red: a crash is visible at once.

A large set of programs is not cut at once but in parts, frame by frame: after the window opens, after a seek or a change of detail the stock keeps being cut for a few seconds before your eyes. The window stays responsive meanwhile, and the view can be rotated.

## Program list
<!-- help-widget: GCode::SimDialog/treePrograms GCode::SimDialog/pbAll GCode::SimDialog/pbOnly -->

On the left are the toolpaths of the project in the order they run, from top to bottom.

| Column | What it holds |
|---|---|
| **Program** | Check box, colour and name of the toolpath. An unchecked program does not run |
| **Side** | Top or bottom of the board |
| **Tool** | The tool; for a thread also the pitch and the number of holes |
| **Time** | Running time of the program |

- Drag a row to change the order. The order applies to this window only and lets you see what another sequence gives.
- A click on a row moves the time to the start of the program.
- **Only this** leaves the check on the one selected program, **All** brings all of them back.
- A click on a toolpath in the 3D view selects its program in the list.

## View
<!-- help-widget: GCode::SimDialog/chbxPaths GCode::SimDialog/chbxByProgram GCode::SimDialog/cbxDetail GCode::SimDialog/chbxNoCopper GCode::SimDialog/pbStockColor -->

The view is rotated, panned and zoomed the same way as in the [G-code viewer](viewer3d.md#navigation); the view buttons and the **Rapids** and **Perspective** check boxes are the same.

| Control | What it does |
|---|---|
| **Toolpaths** | Show the tool trajectories over the stock |
| **By program** | Paint what is cut with the colour of the program that cut it, to see which toolpath did what |
| **Coarse** / **Normal** / **Fine** | Detail of the stock: the long side of the board is divided into 2048, 4096 or 8192 cells. Finer detail needs more video memory and takes longer to cut |
| **No copper** | Below the program list. The whole stock is of one material, without copper layers |
| Color button | Color of the stock without copper; available when **No copper** is checked. The stock changes its color while you are choosing |

The wireframe tool shows where the tool is at the current moment of time.

## Playback
<!-- help-widget: GCode::SimDialog/tbStart GCode::SimDialog/tbPlay GCode::SimDialog/tbEnd GCode::SimDialog/sliderTime GCode::SimDialog/tbSlower GCode::SimDialog/tbFaster GCode::SimDialog/dsbxRapid -->

When the window opens, it shows the result: the stock after all programs.

| Control | What it does |
|---|---|
| "To the start" button | The whole stock, time 0 |
| "Play / pause" button | Starts and stops the playback. Play at the very end starts over |
| "To the end" button | The result of the machining |
| Slider | Time: it can be dragged both ways |
| Time | Elapsed / total |
| **−** and **+** | Playback speed from ×0.25 to ×1000. ×1 is the real speed of the machine |
| **Rapids:** | Speed of rapid moves, mm/min. The program does not say it, the machine decides; it only affects the time |

The time is counted from the feeds in the program, `G4` dwells included. It is an estimate: acceleration and braking of the machine are not taken into account, so the real machining takes somewhat longer.

The speed, the rapid speed, the check boxes, the detail and the window size are remembered.

## If the stock is not shown

The stock needs OpenGL 3.3 or OpenGL ES 3.0. On a video card with OpenGL 4.0 or OpenGL ES 3.2 the walls and floors of the cuts are drawn in more detail. If the video card gives neither of the first two, the window says so and shows only the toolpaths.
