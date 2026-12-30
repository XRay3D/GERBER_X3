# Canvas
<!-- help-widget: GraphicsView MainWindow/grView -->

The canvas in the center of the window shows the board: files, toolpaths, shapes and markers. Canvas units are millimeters, and the Y axis points up. There are rulers on the left and at the bottom, and a units button in the lower left corner.

The cursor on the canvas is a crosshair. A red cross follows it; when snapping is on, the cross stands at the snap point rather than exactly under the mouse. The coordinates of the cross are shown in the [status bar](window.md#status-bar).

![Canvas with a board](images/ggeasy-view.png)

Help on an object on the canvas: press `Shift+F1` and click the object to open the help of its plugin, that is, of the file, operation or shape. Clicking an empty place opens this page.

## Zoom

| Action | How |
|---|---|
| Zoom in, zoom out | Mouse wheel while holding `Ctrl` or the right button; `Ctrl++`, `Ctrl+-`; the **Zoom in** and **Zoom out** buttons |
| Fit the work area | **View → Best Fit** (`F11`) |
| Show the selected objects | **View → Zoom to selected** (`F12`) |
| 1:1 scale | **View → 100%** (`Ctrl+0`) — a millimeter on the board is a millimeter on the screen, based on the physical size of the monitor |

The wheel zooms around the point under the cursor. If **Smooth scaling / shearing** is on in the settings, zooming and scrolling are animated, see [Viewer](settings.md#viewer).

## Scrolling

| Action | How |
|---|---|
| Up and down | Mouse wheel |
| Left and right | Mouse wheel while holding `Shift` |
| Drag the canvas | Middle mouse button (the wheel): press and drag |

## Selection

- **Click** an object to select it; click with `Ctrl` to add an object to the selection or remove it.
- **Selection box**: press the left button on an empty place and drag.
  - Drag **from right to left** to select everything the box touches.
  - Drag **from left to right** to select only what is completely inside the box.
- **Edit → Select all** (`Ctrl+A`) selects all visible objects.
- `Esc` clears the selection (if the right panel is closed).

Selected toolpaths can be highlighted with a moving dashed line: turn on **Animated selection for paths** in the settings.

## Grid

The grid is drawn over the canvas. Its step depends on the zoom: it is a power of ten in millimeters (0.01, 0.1, 1, 10 mm …), chosen so that neighboring lines are at least 10 pixels apart on the screen. Every fifth and every tenth line is brighter. The coordinate axes (X = 0 and Y = 0) are reddish.

The grid colors are **Grid 0.1**, **Grid 0.5** and **Grid 1.0** in the settings, see [Colors](settings.md#colors).

## Units

The button in the lower left corner of the canvas switches the units of the grid, the rulers and measuring: **M** — millimeters, **I** — inches. In inches the grid step is a power of ten in inches. Your choice is saved.

The coordinates in the status bar and the fields of the forms stay in millimeters.

## Rulers
<!-- help-widget: Ruler -->

The rulers run along the left and bottom edges of the canvas. A mark on each ruler shows the cursor position.

**Guides.** Press the mouse button on a ruler and drag onto the canvas: a purple guide appears, horizontal from the bottom ruler and vertical from the left one. You can select a guide and move it with the mouse; it moves only across its own direction. Guides are not printed or exported to PDF, and **Select all** and **Zoom to selected** ignore them.

## Snap to grid

**Service → Snap to grid** (also a button on the **Service** toolbar) snaps the cursor to the nodes of the current grid. Snapping works when you draw shapes, drag markers and pins, and measure with the ruler.

Hold `Alt` to switch the mode temporarily: if snapping is on, `Alt` turns it off; if it is off, `Alt` turns it on.

When you draw shapes, the cursor also snaps [to the selected contours and fills](help:shape/index.md#snap-to-the-selection).

## Measuring

**Service → Ruler** turns on measuring with the mouse:

1. Click the start point.
2. Move the mouse: an arrow stretches from the start point, with the dimensions next to it.
3. Click the end point: the measurement stays on the screen. The next click starts a new one.

| Line of the label | Meaning |
|---|---|
| ∆X, ∆Y | Dimensions along the axes |
| ∆/ | Length of the segment |
| Area | Area of the rectangle with sides ∆X and ∆Y |
| Angle | Angle of the segment, degrees |

Dimensions are in millimeters or inches, as set by the [units](#units) button. Snap to grid works here too. Turn **Ruler** off to remove the measurement.

![Canvas with the ruler turned on](images/ggeasy-ruler.png)

## Markers and pins

The canvas always has:

- **G-Code Zero Point** — the origin of the G-code program. The coordinates in the program and the **Zeroed** value in the status bar are measured from it;
- **G-Code Home Point** — the starting point of the machine for the program, see [G-code](help:gcode/index.md);
- four **pins** — alignment holes for a double-sided board, at the corners of the work area;
- the **work area frame** — the bounding box of the board, used to place the markers.

What you can do:

- **Drag** a marker or a pin with the mouse. The pins move symmetrically about the center of the board. After the move, existing toolpaths are recalculated.
- **Double-click** a marker or a pin to put it in its place according to the auto-placement settings (around the selected objects).
- **Right-click** a marker: **Fixed** — prevent dragging; **Settings** — open the **Utils** tab of the settings window.
- **Right-click** a pin: **Create path for Pins** — create a drilling toolpath for the pin holes (you choose a drill or an end mill in the tool database, and the depth); **Fixed** — prevent dragging of all pins; **Used** — include this pin in the toolpath; **Settings**.

The tooltip of a pin shows its number and its coordinates relative to the **G-Code Zero Point**.

To place everything at once, use **Service → Autoplace All Refpoints**, see [Service menu](window.md#service-menu). The offsets and corners are set on the [Utils](settings.md#utils-tab) tab. For how the markers are used in a program, see [G-code](help:gcode/index.md).

## Dragging files

You can drag files onto the canvas from a file manager. They open in the same way as with **File → Open...**, see [Loading files](files.md#loading-files).
