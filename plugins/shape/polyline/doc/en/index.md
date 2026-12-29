# Polyline
<!-- help-widget: ShPoly::Editor -->

A polyline is a chain of segments through the given vertices. Individual segments can be bent into arcs. A polyline can be open (a line) or closed (a contour): operations use an open one as a line and a closed one as an area.

The button on the **Graphics Items** toolbar is **Line**. In the project tree the shape is called “Line”. For what all shapes have in common, see [Shapes: general](help:shape/index.md).

## Drawing

1. Press **Line** on the **Graphics Items** toolbar.
2. Click the first vertex.
3. Click the next vertices with the left button. The segment from the last placed vertex follows the cursor.
4. Click the last vertex with the **right** button: the vertex is placed under the cursor, the polyline is finished and drawing is turned off.

The polyline ends at the point where the cursor was when you right-clicked. If you have already placed the last vertex with a left click, a right click at the same point just finishes the polyline. Clicking again on the vertex you have just placed (a double-click, for example) does not add a new vertex.

To close the contour, click exactly on the first vertex when at least three vertices have been placed (before that, clicking the first vertex does nothing). The polyline is closed and finished, and drawing stays on. The easiest way to hit the vertex exactly is with [snap to grid](help:shape/index.md#snap-to-grid). You can close or open a finished polyline with the **Closed** button in the editor.

## Handles
![An editable polyline with handles](images/shpolyline-handles.png)

| Handle | What it does |
|---|---|
| Green | Vertices. Dragging moves the vertex, and the adjacent segments follow it |
| Yellow, at the midpoints of segments | Split the segment or bend it into an arc, depending on the mode set in the editor, see [below](#middle-handles) |
| Magenta | Center of an arc segment. Moves only along the perpendicular bisector of the chord: the closer to the chord, the more curved the arc |
| Red | Center of the bounding box of the polyline. Dragging moves the whole polyline |

The handles are visible on a selected editable shape, see [Editing shapes](help:shape/editing.md#editable-shapes).

### Deleting a vertex

Put a vertex exactly on an adjacent one, and the two vertices merge into one. The most precise way is to use snap to grid or numbers in the table. An open polyline always keeps at least one segment, and a closed one at least a triangle.

### Middle handles

What a yellow handle does is set by two toggle buttons in the editor:

- **Drag middle handle: split segment** (default): drag a yellow handle, and a new vertex appears in the segment where you release it. This is how you add vertices.
- **Drag middle handle: bend segment into arc**: the yellow handle becomes the magenta center of an arc, and the segment bends. The arc is never larger than a semicircle: when the center reaches the chord, it is exactly a semicircle.

The mode is shared by all polylines and affects only the yellow handles: segments that are already bent stay arcs in either mode.

### Tangent arc

Double-clicking a magenta handle fits the arc so that it is tangent to the adjacent segments. If there are two neighbors, the arc is halfway between the one tangent to the first and the one tangent to the second: an arc with fixed ends cannot be exactly tangent to both at once. If the tangent arc turns out almost straight, the segment is straightened and the handle becomes yellow again.

## Editor
![The polyline editor panel](images/shpolyline-editor.png)

| Item | What it does |
|---|---|
| **Closed** | Closes the selected polylines with a segment from the last vertex to the first, or opens them. The button shows whether the selected polyline is closed |
| **Drag middle handle: split segment** | Yellow handle mode: split the segment |
| **Drag middle handle: bend segment into arc** | Yellow handle mode: arc |
| Table | X and Y coordinates of all handles, mm, ±10,000 |

The table rows are numbered and follow the order of the handles: 1 is the center of the bounding box, 2 the first vertex, 3 the midpoint of the first segment, 4 the second vertex and so on. For a closed polyline, the last row is the midpoint of the closing segment. Only the vertex rows can be edited; the others are recalculated automatically.

If you give a vertex of an editable polyline the same coordinates as an adjacent vertex, the two merge and there are fewer rows.

The **Apply**, **Add New** and **Close** buttons are described in [Shapes: general](help:shape/index.md#editor-buttons).
