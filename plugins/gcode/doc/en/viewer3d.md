# G-code viewer
<!-- help-widget: GCode::Dialog -->

The viewer window shows the G-code text and its toolpath in 3D. To open it: context menu of a toolpath in the tree → **Show source**.

<!-- снимок: gcode-viewer.png — the viewer window: highlighted text with line numbers on the left, 3D view with a highlighted segment on the right -->

The window title is the name of the toolpath or, after saving, the path to the file. Each toolpath has one window; choosing **Show source** again brings up the window that is already open. The window updates itself when the toolpath is recalculated, when its side changes or when the G-code properties change, and it closes when the toolpath is deleted. The position in the text and the view of the toolpath are kept; the view is fitted again only if the toolpath has moved to another place, for example if it was mirrored for the bottom side. The size and position of the window are remembered.

## Text

On the left is the G-code text with line numbers. Commands, address letters, numbers and comments are colored, and the colors of X, Y and Z match the axis colors in the 3D view. You can change the colors in the [settings](help:ggeasy/settings.md#colors).

You can move the cursor through the text and select lines with the mouse and the keyboard. Ctrl+F finds text, F3 goes to the next match, and Ctrl+wheel changes the font size.

## Editing the text

Press **Edit** above the text and change it as in any editor: Ctrl+Z undoes, Ctrl+H finds and replaces. The path in 3D and the [machining preview](machining.md) are updated as you type.

The edited text is stored in the project and is written to the file instead of the calculated one. “Edited by hand” appears above the text, and the toolpath is marked `[edited]` in the project tree.

| Button | What it does |
|---|---|
| **Edit** | Allows and forbids changing the text. An edit you have already made stays |
| **Calculated** | Drops the edit and returns the calculated text |
| **Keep** | Shown only for an outdated edit: consider it right for the current settings |

An edit becomes **outdated** if you then change something the text depends on: the board side, the zero point, the heights, the postprocessor or the scripts. The text stays yours, but the label changes to “The edit is outdated”: the coordinates in it are the old ones. Return the settings, check the text and press **Keep**, or take the calculated one. Before writing such a toolpath to a file, GGEasy asks what to do with the edit.

If you recalculate the toolpath with the **Update** button of the operation form, the new text replaces the edited one. GGEasy warns you about this too.

## 3D view

On the right is the toolpath in space:

- cutting moves and rapid moves (G0) in different colors. Drilling cycles `G73`, `G81`–`G83` and arcs of several turns with the `P` word are shown too;
- a grid in the Z0 plane;
- the bounding box of the toolpath;
- arrows of the X, Y and Z axes at the origin of the program.

The colors are taken from the color settings of GGEasy, see [GGEasy](help:ggeasy/index.md).

### Navigation

| Action | How |
|---|---|
| Rotate | Drag with the left mouse button |
| Pan | Drag with the right or middle button |
| Zoom in and out | Mouse wheel |
| Fit the toolpath in the window | Double-click or the **Fit** button |
| Select a line of text | Click a segment of the toolpath |

### Buttons

| Button | What it does |
|---|---|
| **Fit** | The whole toolpath in the window |
| **Iso** | Isometric view |
| **Top** | Top view |
| **Front** | Front view |
| **Left** | Left view |
| **Rapids** | Show rapid moves (G0) |
| **Perspective** | Perspective view; when off, parallel projection |

The **Rapids** and **Perspective** check boxes are remembered.

The **Machining** button opens the [machining preview](machining.md) with this one toolpath: what it leaves of the stock.

## How the text and the 3D view are linked

- The line under the cursor is highlighted in 3D, and the view moves smoothly to it. If you select several lines, all of them are highlighted in 3D at once.
- A small cross on a post marks the tool position at the start of the highlighted segment.
- Clicking a segment in 3D selects its line in the text.

## If 3D is not available

The 3D view needs working OpenGL. Without it, the message “3D preview is unavailable.” appears instead of the view, with a hint on how to enable it. The G-code text is shown as usual.
