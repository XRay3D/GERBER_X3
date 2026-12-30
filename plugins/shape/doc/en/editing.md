# Editing shapes

There are two ways to edit a finished shape: with numbers in the [editor panel](index.md#the-editor-panel), and with the mouse, by dragging handles on the canvas. This page covers mouse editing, the context menu, the project tree, deleting and undo.

## Editable shapes

You can edit a shape with the mouse only when it is **editable**. A shape that is not editable can be selected and changed with numbers in the editor, but it has no handles and the mouse does not move it. New shapes are editable if the **New shapes are editable** check box is on in the [settings](help:ggeasy/settings.md#viewer) (it is on by default). To turn mouse editing on or off for a shape, use:

- the **Editable** check box in the shape row in the project tree;
- or the **Editable "…"** item in the context menu of the shape.

An editable shape has a small cross in its center. Editable shapes lie above file items, so they are easier to reach with the mouse.

## Handles
![A selected editable polyline](images/shape-handles.png)

Handles are small circles at the points of a shape. They are visible on a **selected editable** shape. Drag a handle to change the shape; what each handle does is described on the page of that shape.

| Color | Handle |
|---|---|
| Red | Center of the shape |
| Green | Corner, vertex, point on a circle |
| Yellow | Midpoint of a polyline segment |
| Magenta | Center of an arc in a polyline |
| Cyan | The handle being dragged; its X and Y coordinates are shown next to it |

A dragged handle [snaps to the grid](index.md#snap-to-grid) if snapping is on. If other items are selected together with the shape, the handle [snaps to their vertices and borders](index.md#snap-to-the-selection). The size of the handles does not depend on the canvas zoom.

### Handle coordinates

Right-clicking a handle opens a small window next to it with the **X:** and **Y:** fields (mm, from −1000 to +1000). The shape changes as you type. The window closes as soon as the cursor leaves it.

## Moving

Drag a shape by its body (not by a handle): all selected visible editable shapes move with it. Shapes of one [group](operations.md#groups) are selected and moved together.

## Undo

**Edit → Undo** (Ctrl+Z) and **Edit → Redo** undo and redo:

- creating a shape (with the mouse or the **Add New** button);
- deleting: one shape, the shapes selected in the tree, or all shapes at once, in one step;
- dragging a handle and moving shapes;
- changing numbers in the editor and in the handle coordinates window, the **Closed** button, the rectangle anchor, the text and its parameters, script parameters and the choice of script;
- changing the text and side of a text shape in the project tree;
- [operations on shapes and copper, grouping](operations.md), each in one step.

Consecutive changes of one field — typing text, digits in a table cell or in the coordinates window, clicks on spin box arrows — are undone in one step. If you leave the field and come back, a new step begins.

Ctrl+Z also works when the cursor is in an editor field: the change to the shape is undone, and the numbers and text in the fields follow it.

Undo does not affect visibility, selection or the **Editable** check box. Closing the project clears the undo history.

### Undo while drawing

While a shape is being drawn, Ctrl+Z removes the last placed point of a polyline or an arc; when the first point is removed, the shape disappears too. A circle, a rectangle, text and a scripted shape disappear at once. Drawing stays on: the next click places a point or starts a new shape. Earlier changes to other shapes are not affected, and **Redo** is not available during this time.

A finished shape is undone as a whole, in one step.

## Shape context menu
![Context menu of a circle on the canvas](images/shape-context-menu.png)

Right-click a shape (not a handle) to open the menu. The same menu is available in the project tree, on the shape row.

| Item | Action |
|---|---|
| Delete "*name*" | Deletes the shape |
| Visible "*name*" | Shows or hides the shape (check mark) |
| Hide | Hides all selected shapes |
| Editable "*name*" | Turns mouse editing on and off (check mark) |
| Edit Selected | Opens the [editor](index.md#the-editor-panel) for shapes of this type |

To show a hidden shape again, use its visibility check box in the project tree.

## Shapes in the project tree
![The “Shapes” folder in the project tree](images/shape-tree.png)

All shapes of the project are collected in the **Shapes** folder of the tree. A shape row shows the name and number, for example “Circle (3)”; a text shape shows its text instead of a name.

- The check box next to the name is the visibility of the shape.
- The **Editable** check box turns on mouse editing, see [above](#editable-shapes).
- The shapes of a [group](operations.md#groups) are in their own folder: “Group 1”, “Group 2” and so on.
- The context menu of a row is the same as for the shape on the canvas. If several rows are selected in the tree, the menu also has **Delete Selected**.
- The context menu of the **Shapes** folder has **Delete All Shapes**, which asks “Really?”.

## Deleting

To delete one shape, use **Delete "…"** in its context menu on the canvas or in the tree. To delete several, use **Delete Selected** in the tree. To delete all of them, use **Delete All Shapes** on the **Shapes** folder. Deleting can be undone (Ctrl+Z).
