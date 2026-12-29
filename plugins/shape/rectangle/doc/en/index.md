# Rectangle
<!-- help-widget: ShRect::Editor -->

A rectangle with sides along the X and Y axes is defined by two opposite corners. It is a closed contour, handy for drawing a board outline or cutting a rectangular window.

The button on the **Graphics Items** toolbar is **Rectangle**. In the project tree the shape is called “Rectangle”. For what all shapes have in common, see [Shapes: general](help:shape/index.md).

## Drawing

1. Press **Rectangle** on the **Graphics Items** toolbar.
2. Click the first corner.
3. Move the cursor: the opposite corner follows it.
4. Click again: the rectangle is finished.

A right click instead of the second click leaves the opposite corner under the cursor and turns drawing off.

## Handles

| Handle | What it does |
|---|---|
| Red, in the center | Moves the rectangle; the dimensions do not change |
| Green, in the corners | Change the dimensions: the opposite corner stays in place, and the two adjacent corners follow the handle |

The handles are visible on a selected editable shape, see [Editing shapes](help:shape/editing.md#editable-shapes).

## Editor
![The rectangle editor panel](images/shrectangle-editor.png)

| Row | What it sets | Limits |
|---|---|---|
| **Center** | X and Y coordinates of the center, mm. Moves the rectangle | ±10,000 |
| **Point 1** … **Point 4** | X and Y coordinates of the corners, mm. **Point 1** and **Point 3** are opposite corners (the first and second click when drawing). Changing a corner works like dragging its handle | ±10,000 |
| **Width** | Width (along X), mm | 0–10,000 |
| **Height** | Height (along Y), mm | 0–10,000 |

Zero width and height are not accepted. A new value is applied to all selected rectangles at once.

### Size anchor

The grid of nine **Anchor** radio buttons above the table sets which point of the rectangle stays in place when you change **Width** and **Height**:

- left column: the left side stays in place and the rectangle grows to the right; right column: it grows to the left; middle column: it grows both ways from the center;
- bottom row: the bottom side stays in place and the rectangle grows up; top row: it grows down; middle row: it grows both ways.

The default is the bottom left corner. Each rectangle remembers its own anchor: the radio buttons change the anchor of the selected rectangles, and when you select a rectangle they show its anchor. The choice of anchor does not affect the rectangle itself until you change its size.

The **Apply**, **Add New** and **Close** buttons are described in [Shapes: general](help:shape/index.md#editor-buttons).
