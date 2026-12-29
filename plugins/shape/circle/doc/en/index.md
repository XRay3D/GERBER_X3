# Circle
<!-- help-widget: ShCirc::Editor -->

A circle is defined by its center and radius. It is a closed contour: in operations it gives a round area or a hole in another area, and in [Drilling](help:gcdrill/index.md) and [Thread](help:gcthread/index.md) circles serve as a source of holes.

The button on the **Graphics Items** toolbar is **Circle**. In the project tree the shape is called “Circle”. For what all shapes have in common, see [Shapes: general](help:shape/index.md).

## Drawing

1. Press **Circle** on the **Graphics Items** toolbar.
2. Click the center of the circle.
3. Move the cursor: the circle passes through it.
4. Click again to set the radius.

A right click instead of the second click leaves the circle with its radius up to the cursor and turns drawing off.

## Handles

| Handle | What it does |
|---|---|
| Red, in the center | Moves the circle; the radius does not change. The green handle then moves to the right of the center |
| Green, on the circle | Changes the radius |

The handles are visible on a selected editable shape, see [Editing shapes](help:shape/editing.md#editable-shapes).

## Editor
![The circle editor panel](images/shcircle-editor.png)

| Row | What it sets | Limits |
|---|---|---|
| **Center** | X and Y coordinates of the center, mm | ±10,000 |
| **Point 1** | X and Y coordinates of the green handle, mm. Changes the radius | ±10,000 |
| **Radius** | Radius, mm | 0–10,000 |
| **Diameter** | Diameter, mm | 0–10,000 |

A zero radius or diameter is not accepted; the previous value is kept. A new value is applied to all selected circles at once.

The **Apply**, **Add New** and **Close** buttons are described in [Shapes: general](help:shape/index.md#editor-buttons).
