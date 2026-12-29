# Text
<!-- help-widget: ShTxt::Editor -->

Text made of the letter outlines of the chosen font, for engraving on a board or an enclosure. The letter outlines are closed: operations use text as an area, the “holes” in letters (O, B, 8) stay holes, and overlapping letters are merged.

The button on the **Graphics Items** toolbar is **Text**. In the project tree, a text row shows the text itself and a number, for example “GGEasy (ID: 4)”. For what all shapes have in common, see [Shapes: general](help:shape/index.md).

## Drawing

1. Press **Text** on the **Graphics Items** toolbar.
2. Click the canvas: the text appears and follows the cursor.
3. Click again to put the text in place.

New text gets the wording and settings that were last remembered with the **Apply** button; on the very first run these are “Shape” and a height of 10 mm.

Text has one handle, the red one, at the [anchor point](#anchor-point). Dragging the handle moves the text. The handle is visible on a selected editable shape, see [Editing shapes](help:shape/editing.md#editable-shapes).

## Editor
![The text editor panel](images/shtext-editor.png)

The text editor is a form, not a table. The field values are applied to all selected text shapes at once.

| Field | What it sets | Units and limits |
|---|---|---|
| Text field (at the top) | The text. It can have several lines; they go from top to bottom | — |
| **Align** | Anchor point, see [below](#anchor-point) | 9 positions |
| **Font** | Font. Only scalable fonts are listed | — |
| **Bold** | Bold type | — |
| **Italic** | Italic type | — |
| **Angle** | Rotation of the text around the anchor point | degrees, 0–360, whole numbers |
| **Height** | Height of the capital letters of the font | mm, 0–100 |
| **X/Y** | Horizontal stretch: 100% is as in the font, 50% is half as wide | %, 0.001–1000 |
| **Pos. X**, **Pos. Y** | Coordinates of the anchor point | mm, ±1000 |
| **Side** | Board side: **Top** or **Bottom**. Text for the bottom is mirrored, and a toolpath made from it gets the “Bottom” side | — |

### Anchor point

The grid of nine **Align** radio buttons sets where the anchor point of the text is: the red handle, the **Pos. X** and **Pos. Y** coordinates and the center of rotation. When you change the anchor, the point stays in place and the text moves around it.

- Horizontally: the left edge, the middle or the right edge of the text.
- Vertically: bottom is the baseline of the first line; middle is half the height of the capital letters; top is the top of the capital letters of the first line.

For text with several lines, the vertical anchor is based on the first line and the horizontal one on the widest line.

### Apply and Close

Changes take effect right away and do not need to be confirmed; to get the previous look back, use **Undo** (see [Undo](help:shape/editing.md#undo)).

- **Apply** remembers the wording and settings of the selected text; new text is created with them. As in the other editors, the button finishes the shape being drawn and turns drawing off.
- **Close** closes the panel; the changes you have made stay.
- **Add New** adds new text at the point (0, 0).

You can also edit text in the project tree: press F2 on the text row to change the text (in one line), or double-click the side column to choose **Top** or **Bottom**.
