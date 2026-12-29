# Arc
<!-- help-widget: ShArc::Editor -->

A circular arc is defined by its start, end and center. It is an open line: operations use it as a line, without area. Of the two arcs between the start and the end, the smaller one is always taken, so an arc is never larger than a semicircle.

The button on the **Graphics Items** toolbar is **CircleArc**. In the project tree the shape is called “CircleArc”. For what all shapes have in common, see [Shapes: general](help:shape/index.md).

## Drawing
![Drawing an arc](images/shcirclearc-drawing.png)

1. Press **CircleArc** on the **Graphics Items** toolbar.
2. Click the **start** of the arc.
3. Move the cursor: the **end** of the arc follows it. Click to place the end.
4. Move the cursor: now the **center** follows it. The center moves only along the perpendicular bisector of the chord (the segment from start to end): it is on the same side of the chord as the cursor and at the same distance from it. The farther the cursor is from the chord, the larger the radius and the flatter the arc; with the cursor on the chord you get a semicircle.
5. Click: the arc is finished.

While you move the end (step 3), the radius does not decrease: at first it is 1 mm, and when the chord becomes longer than the diameter, the radius grows to half the chord and the arc is a semicircle.

A right click at any step leaves the arc as it is and turns drawing off.

## Handles

| Handle | What it does |
|---|---|
| Green, at the ends | Move the start or the end. The radius is kept; the center is recalculated and stays on the same side of the chord. If you move the ends farther apart than the diameter, the radius grows to half the chord |
| Red, in the center | Moves along the perpendicular bisector of the chord, as in drawing step 4. The ends stay in place and the radius changes |

The handles are visible on a selected editable shape, see [Editing shapes](help:shape/editing.md#editable-shapes).

## Editor
![The arc editor panel](images/shcirclearc-editor.png)

| Row | What it sets | Limits |
|---|---|---|
| **Point 1** | Start of the arc, X and Y, mm | ±10,000 |
| **Point 2** | End of the arc, X and Y, mm | ±10,000 |
| **Center** | Center, X and Y, mm | ±10,000 |
| **Radius** | Radius, mm | 0–10,000 |
| **Diameter** | Diameter, mm | 0–10,000 |
| **Angle 1** | Start angle, degrees | 0–360 |
| **Angle 2** | End angle, degrees | 0–360 |

- **Point 1**, **Point 2** work like dragging a green handle: the radius is kept and the center is recalculated.
- **Center**: the center is placed on the perpendicular bisector of the chord, at the same distance from the chord as the point you entered. This means the entered coordinates may be corrected: the center cannot be placed freely, because the ends of the arc do not move.
- **Radius**, **Diameter**: the center stays in place, and both ends move along their rays from the center to the new radius. Zero is not accepted.
- **Angle 1**, **Angle 2**: the angle of an end relative to the center, measured counterclockwise from the X axis: 0° is right, 90° is up, 180° is left, 270° is down. The end moves along the circle; the radius and center do not change. The smaller arc between the ends is always drawn: angles 0° and 270° give a quarter circle through 315°.

A new value is applied to all selected arcs at once.

The **Apply**, **Add New** and **Close** buttons are described in [Shapes: general](help:shape/index.md#editor-buttons).
