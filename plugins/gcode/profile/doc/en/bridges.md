# Bridges

A bridge (tab) is a place where the part you cut out stays attached to the workpiece by a thin tab. Without bridges, a board cut right through along its outline comes loose on the last pass and may get caught by the cutter.

The contour is still one continuous pass. On passes below the top of the tab, the cutter rises to the top of the tab over each bridge and goes straight back down, without stopping the XY feed and without plunging vertically. A short bridge leaves a triangular tab, a long one a trapezoid; each slope of the trapezoid is one cutter diameter long.

Only the profile operation has bridges, and only when milling: they have no effect for a laser.

![Bridges on the board outline](images/profile-bridges.png)

## How to place bridges

1. Select the contours for the bridges on the canvas. Bridges snap **only to selected** objects.
2. Choose the tool and the **Align** option in the form: the track of the cutter around a bridge depends on them.
3. Set **Length:** and **Height:**.
4. Choose a placement method in the list and, if needed, set **Value:**.
5. Press **Add Bridge**.
6. Press **Create**.

## Length
<!-- help-widget: Profile::Form/dsbxBridgeLenght Profile::Form/label_4 -->

**Length:** is the length of the tab along the contour: how much material remains between the tracks of the cutter. 0.1–10 mm, 1 mm by default.

## Height
<!-- help-widget: Profile::Form/dsbxBridgeHeight Profile::Form/lblBridgeHeight -->

**Height:** is the height of the tab above the bottom of the cut. 0.01–100 mm, 0.5 mm by default.

The top of the tab is the bottom of the cut plus the height, but never above the surface of the workpiece. Passes that run above the top of the tab ignore the bridges.

If the height is not less than the depth of the cut, the tab keeps the full thickness: the cutter rises over it to **Clearance Z** from the [G-code properties](help:gcode/properties.md#g0-properties) and plunges again behind the bridge. This height must be greater than zero, otherwise the toolpath is not saved.

## Placement method
<!-- help-widget: Profile::Form/cbxBridgeAlignType Profile::Form/dsbxBridgeValue Profile::Form/lblBridgeVal Profile::Form/pbAddBridge -->

The list in the **Bridges** group selects how **Add Bridge** places the bridges. The meaning of the **Value:** field (from 1 to 10000) depends on the method:

| Method | Value | Where the bridges go |
|---|---|---|
| **Manually** | Not used | Where you click, see [below](#manually) |
| **Horizontally** | Number of lines | Vertical lines divide the bounding box of each selected object into equal parts across its width. Bridges go where the lines cross the contour |
| **Vertically** | Number of lines | The same, but horizontal lines divide the bounding box along its height |
| **Horizontally and vertically** | Number of lines | Both methods at once |
| **Through the distance** | Spacing, mm | Along each contour at the given spacing, starting from the start of the contour |
| **Evenly around the perimeter** | Number of bridges | The given number of bridges on each contour, at equal distances |
| **Split** | Not used | One bridge in the middle of each contour that consists of a single straight segment |

A bridge tries to take the middle of a straight section that is long enough for it (at least the bridge length plus the cutter diameter): the tab comes out even there. **Horizontally** and **Vertically** move the bridge to the middle of the straight section that the line crosses. **Through the distance** and **Evenly around the perimeter** take the nearest free middle of a straight section if it is no farther than half the spacing; otherwise the bridge goes exactly where it falls, even on an arc.

Two bridges are never placed at the same point.

### Manually

After you press **Add Bridge**, a bridge follows the pointer and snaps to the nearest section of a selected contour.

- A click while the bridge is green puts it in place, and the next one starts to follow the pointer.
- A click while the bridge is red (there is no selected contour nearby) removes it and ends the placement.

## A bridge on the canvas

| Appearance | Meaning |
|---|---|
| Green circle | The bridge is on a contour and will be used in the calculation |
| Red circle | The bridge is not on a contour and will not be used |
| Gray outline around the green one | The track of the cutter over the bridge: where it will rise |

A bridge snaps to a contour that is no farther away than the bridge length. You can drag a bridge along the contour with the mouse. If you drop it where there is no contour, the bridge is deleted. Clicking a placed bridge without dragging starts [manual](#manually) placement: a new bridge follows the pointer.

## Clear
<!-- help-widget: Profile::Form/pbClearBridges -->

**Clear** deletes all bridges from the canvas.

Bridges stay on the canvas after the calculation. **All** the green bridges on the canvas are used in it, so press **Clear** before the next profile that needs no bridges.

## Bridges in a finished toolpath

The positions of the bridges, their length and height are stored in the toolpath and in the project. If you open the toolpath for editing, the bridges return to the canvas. You can change them in the same way as when creating the toolpath, then press **Update**.

On the canvas, the parts of the toolpath under the bridges are highlighted in amber. At a full-thickness bridge, a thin line of the move over it is shown instead of the wide strip of the cut.

If a bridge does not touch any toolpath, the toolpath is not saved, because such a bridge would leave no tab. The program tells you about it; check the positions of the bridges.
