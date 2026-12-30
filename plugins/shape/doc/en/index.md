# Shapes

Shapes are geometry you draw right in GGEasy, without an external file: a circle, a rectangle, a polyline, an arc, text and a scripted shape. A shape is stored in the project and can be a source for operations just like Gerber and DXF items: use it to draw the board outline, define a hole or engrave a label.

| Shape | Toolbar button | Help |
|---|---|---|
| Circle | **Circle** | [Circle](help:shcircle/index.md) |
| Rectangle | **Rectangle** | [Rectangle](help:shrectangle/index.md) |
| Polyline | **Line** | [Polyline](help:shpolyline/index.md) |
| Arc | **CircleArc** | [Arc](help:shcirclearc/index.md) |
| Text | **Text** | [Text](help:shtext/index.md) |
| Script | **Script** | [Script](help:shscript/index.md) |

To learn how to edit finished shapes with the mouse, delete them and undo changes, see [Editing shapes](editing.md). To learn how to merge, subtract and group shapes, see [Operations and groups](operations.md).

## The “Graphics Items” toolbar
<!-- help-widget: MainWindow/GraphicsItemsToolBar -->

![The “Graphics Items” toolbar: shapes, operations and grouping](images/shape-toolbar.png)

The **Graphics Items** toolbar has one button for each shape type: **Circle**, **Rectangle**, **Line**, **CircleArc**, **Text**, **Script**. They are followed by the [operations and grouping](operations.md) buttons: **Union**, **Difference**, **Exclusion**, **Intersection**, **Group**, **Ungroup**. The button names are shown in tooltips.

- A pressed shape button turns on drawing of that shape type and opens the editor panel on the right.
- Only one button can be pressed at a time, counting shapes and operations together. Pressing another such button finishes the shape being drawn.
- To turn drawing off, right-click the canvas or press **Apply** or **Close** in the editor.
- Right-clicking the toolbar itself opens the list of its buttons: clear a check mark to hide a button.

## Drawing
![Drawing a rectangle](images/shape-drawing.png)

1. Press a shape button on the **Graphics Items** toolbar.
2. Click the canvas with the left button: each click places the next point of the shape. Until a point is placed, it follows the cursor and the shape is redrawn as you move.
3. When the last point is placed, the shape is finished and selected. Drawing stays on: the next click starts a new shape of the same type.

A finished shape is editable right away: it has handles. If this gets in your way, clear the **New shapes are editable** check box in the [settings](help:ggeasy/settings.md#viewer).

| Shape | Clicks |
|---|---|
| Circle | center, then a point on the circle |
| Rectangle | corner, then the opposite corner |
| Polyline | vertex after vertex, right-click to finish |
| Arc | start, end, then center |
| Text, script | the first click creates the shape, and it follows the cursor; the second click leaves it in place |

A **right** click finishes the shape as it currently looks on the screen (the point that was following the cursor stays under the cursor) and turns drawing off. The **Apply** button in the editor does the same.

All shape dimensions are in millimeters.

### Snap to grid

Turn it on with the **Snap to grid** toolbar button or with **Service → Snap to grid** in the menu. When snapping is on, shape points and handles snap to the grid nodes. While the Alt key is held down, it reverses the setting: snapping is turned off if it was on, and on if it was off.

The grid step depends on the zoom: it is the smallest power of ten (…, 0.1; 1; 10 mm, …) that takes at least 10 pixels on the screen. Zoom in to get a finer step.

### Snap to the selection

To start or finish a shape exactly on a contour of the board or drawing, select this contour or fill and then press the shape button. Near the selected items the cursor snaps:

- to vertices and circle centers: a square appears around the cross;
- to the border between vertices, arcs included: a diamond appears.

Snapping works within 10 screen pixels, and a vertex takes priority over the border. Everywhere else the cursor snaps to the grid if that is turned on.

Choose the items to snap to before the first point: a click on the canvas already draws. Until the shape is started, you can change them in the file tree. A finished shape also becomes something the next one snaps to.

While the Alt key is held down near the selected items, snapping to them is off.

## Selection

Select a shape by clicking it or with a selection box, like any other item on the canvas (see the [help on the program window](help:ggeasy/index.md)). A selected shape is filled with red. Only closed contours are filled: to select an open polyline or an arc, click next to the line, not inside it. Ctrl+A selects everything, Esc clears the selection. The shapes of a [group](operations.md#groups) are selected together.

The editor shows and changes only the **selected** shapes of its type. The shape being drawn (and a shape created with the **Add New** button) immediately becomes the only selected one, and its numbers in the table follow the cursor.

## The editor panel
![The circle editor panel](images/shape-editor-dock.png)

The shape editor opens on the right when you:

- press a shape button on the toolbar;
- double-click a shape on the canvas;
- choose **Edit Selected** in the context menu of a shape.

A double-click and the menu item only open the editor and highlight the shape button on the toolbar; they do not start drawing a new shape. To start drawing, click the button again.

For most shapes the editor is a table: the rows are points and dimensions, the columns are **X** and **Y**. Dimensions (radius, width and so on) take both cells of the row.

- If several shapes are selected and their values differ, the cell shows all the values separated by “ | ”.
- A new value is applied to all selected shapes of this type at once, as you type; you do not need to leave the field.
- You can type an expression in a field, for example `25.4*2` or `10/3`. The decimal separator is a point or a comma.
- Limits: coordinates ±10,000 mm, dimensions from 0 to 10,000 mm, three decimal places.

A number typed in one cell is undone in one step: Ctrl+Z works right from the cell (see [Undo](editing.md#undo)).

### Editor buttons
<!-- help-widget: ShCirc::Editor/pbAddNew ShCirc::Editor/pbClose ShRect::Editor/pbAddNew ShRect::Editor/pbClose ShPoly::Editor/pbAddNew ShPoly::Editor/pbClose ShArc::Editor/pbAddNew ShArc::Editor/pbClose ShScript::Editor/pbAddNew ShScript::Editor/pbClose ShTxt::Editor/pbClose -->

| Button | Action |
|---|---|
| **Apply** | Finishes the shape being drawn and turns drawing off. For text, it also remembers the settings for new text shapes (see [Text](help:shtext/index.md#apply-and-close)) |
| **Add New** | Finishes the shape being drawn and adds a new one of the same type at the origin (0, 0) with the default dimensions. The new shape is selected right away, and you can set its dimensions in the table |
| **Close** | Closes the editor panel and turns drawing off |

## Shapes in operations

A shape becomes a source for an operation in the same way as a Gerber or DXF item: select it on the canvas and start an operation, for example [Profile](help:gcprofile/index.md) or [Pocket](help:gcpocketoffset/index.md).

- **Closed** contours — a circle, a rectangle, a closed polyline, text, closed script contours — produce areas. Nesting is worked out over the whole selection at once: a contour inside another contour becomes a hole in it. So a rectangular frame selected together with the circles inside it gives a plate with holes.
- **Open** lines — an open polyline, an arc, open script paths — are used as lines, without area.
- Visible circles of the project are offered as a source of holes in [Drilling](help:gcdrill/index.md) and [Thread](help:gcthread/index.md): a **Circle** entry appears in the file list, with the holes grouped by diameter.
- Only text lets you choose the side (“Top” or “Bottom”); all other shapes are treated as lying on the top side.

Shapes are saved in the project file with all their parameters.
