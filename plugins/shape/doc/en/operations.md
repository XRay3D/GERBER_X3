# Operations and groups

The operation buttons are on the **Graphics Items** toolbar, right after the shapes. They work with what is selected on the canvas: they merge and cut shapes, use shapes to change the copper of open files, and collect shapes into a group.

| Button | Keys | Action |
|---|---|---|
| Union | — | Merges shapes into one and joins lines into a closed contour |
| Difference | — | Subtracts shapes from the one selected first |
| Exclusion | — | Keeps what is covered an odd number of times |
| Intersection | — | Keeps the common part |
| Group | `Ctrl+G` | Collects the selected shapes into a [group](#groups) |
| Ungroup | `Ctrl+U` | Breaks up a group |

Each press is one [undo](editing.md#undo) step. If an operation cannot be done, the shapes stay as they were and the reason appears in the status bar.

## Operations on shapes

1. Select the shapes: click the first one, `Ctrl` + click the others, or use a selection box or `Ctrl+A`.
2. Press an operation button.

The original shapes are replaced with [polylines](help:shpolyline/index.md); arcs stay arcs. The result is selected. A shape that the operation did not change stays what it was: a circle does not turn into a polyline if nothing was cut from it.

| Operation | Closed shapes | Open lines |
|---|---|---|
| Union | Overlapping shapes are merged | Joined end to end, see [below](#building-a-contour-from-lines) |
| Difference | The others are subtracted from the first one | If a line is selected first, the other shapes trim it |
| Exclusion | The overlap disappears | Not used |
| Intersection | The common part of all shapes remains | If a line is selected first, its part inside the others remains |

**Which shape is first.** “Difference” starts from the shape you clicked first. A selection box and `Ctrl+A` have no order, so in that case the others are subtracted from the shape with the largest area.

**Holes.** A result made of several contours, such as a plate with a hole or a shape cut into pieces, becomes a [group](#groups) right away: the holes are selected together with the outer contour, and an operation sees the whole plate.

**A group** takes part in an operation as one shape. If only a group is selected, “Union” merges the shapes inside it.

An empty result (“Intersection” of shapes that do not touch each other) deletes the original shapes. You can bring them back with undo.

### Building a contour from lines

“Union” assembles a contour drawn in parts: polylines, arcs, open script paths. The order and direction of the parts do not matter.

- Ends closer than the **Glue** tolerance from the [project properties](help:gcode/properties.md) (0.05 mm by default) are joined.
- If the lines form a ring, the result is one closed polyline. Operations see it as an area, not as a line.
- If there is a gap somewhere, the result is one open polyline from gap to gap.

## Editing copper

If file items (Gerber or DXF fills) are selected together with shapes, the operation changes the file items and the shapes stay in place. This is how you cut a track, cut a window in a copper pour or connect pads with a jumper.

1. Draw a closed shape where you want to make the change.
2. Select it and the copper items.
3. Press **Union** to add copper, **Difference** to remove it, **Intersection** to keep only what is inside the shape, or **Exclusion**.

The selection order does not matter here: it is always the copper that changes. Pads connected by a jumper become one item. The change can be undone (`Ctrl+Z`) and is saved in the project file; the Gerber or DXF file itself does not change.

Where the change has no effect:

- **A file reloaded from disk** opens without the changes, and this cannot be undone.
- [Thermal reliefs](help:gcthermal/index.md) and the clearance check take the copper from the file as it was before the change. [Profile](help:gcprofile/index.md) and [Pocket](help:gcpocketoffset/index.md) use the changed copper.

If there are no shapes in the selection, the copper is cut by the selected closed outlines. An outline that matches the border of the copper itself does not count.

## Editing outlines

The operations take the outlines of files too: DXF lines, STEP outlines and sketches, everything shown with the **Paths** type.

- **Outlines alone** are combined with each other, like [shapes](#operations-on-shapes). The first one is the outline that was clicked first. **Union** likewise builds a closed outline from separate lines and arcs.
- **Outlines together with shapes**: the outlines change, the shapes only cut them and stay in place. This is how to cut a window in a drawing or to remove a piece of a line.

The result stays in the file, in the layer of the original outline, with its color and depth. Outlines that became a part of another one disappear. The edit can be undone and is kept in the project just like an edit of the copper.

## Groups
![A group of shapes in the project tree](images/shape-group.png)

A group is several shapes that are selected and moved together. Each shape stays what it is: a circle is still a circle, text is still text, with its own editor and its own handles.

- **Group:** select at least two shapes and press `Ctrl+G`. Shapes from other groups move to the new one.
- **Ungroup:** select a group and press `Ctrl+U`.
- **Select:** clicking any shape of a group selects the whole group; `Ctrl` + click adds the group to the selection or removes it. A selection box only needs to touch one shape.
- **Move:** drag any shape of the group by its body. Only [editable](editing.md#editable-shapes) shapes will move.
- **Edit one shape:** drag its handle or select its row in the tree.

A group is filled the way operations see it: a contour inside a contour is a hole, and a contour inside a hole is an island. If shapes of a group partly overlap, their common part is empty too. A click in a hole goes through; a click on the line of the hole selects the group.

In the tree, a group is a folder named **Group 1**, **Group 2** and so on inside the **Shapes** folder.

- Clicking the group row selects all its shapes; clicking a shape row selects only that shape.
- The check box next to the name and the **Editable** check box apply to the whole group. If they differ between the shapes, the box is shown filled.
- The context menu has **Ungroup** and **Delete Group**.

Groups are saved in the project. Grouping can be undone like any other change.

## What operations cannot do

- The result is on the “Top” side, even if the text was on the “Bottom” side.
- After an operation, text, a scripted shape and a circle become polylines: they no longer have text or a radius. The only way to get them back is undo.
