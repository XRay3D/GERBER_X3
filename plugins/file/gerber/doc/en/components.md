# Components

Gerber X3 can carry component data: reference designator, position, pins,
package, value and so on. Usually this is a separate component placement file
that the PCB CAD exports together with the board layers. The plugin builds the
components from attributes:

| What | Source |
|---|---|
| Reference designator | `%TO.C,<designator>*%` |
| Reference point | a flash with an aperture with `%TA.AperFunction,ComponentMain*%` |
| Pins | `%TO.P,<designator>,<number>,<name>*%` and flashes with a `ComponentPin` aperture |
| Body outline | lines drawn with a `ComponentOutline` aperture |
| Properties | `%TO.CRot`, `.CMfr`, `.CMPN`, `.CVal`, `.CMnt`, `.CFtp`, `.CPgN`, `.CPgD`, `.CHgt`, `.CLbN`, `.CLbD` (`.CSup` is read but not stored) |

## Components on the canvas
![Component layer in the Components view](images/gerber-components-scene.png)

If the file has components, the **Components** view (the **Type** column in the
file tree) is selected for it as soon as it is opened. For each component the
canvas shows:

- the body outline in the layer color;
- the reference point: a square with a cross;
- the reference designator in red at the center of the body;
- at high zoom, crosses on the pins and “name(number)” labels.

The labels and markers keep their size on the screen at any zoom. A component
without a reference point is not shown on the canvas, only in the components
window.

The tooltip of a component shows its rotation, value and footprint.

## Components window
<!-- help-widget: Gerber::Comp::Dialog -->
![Components window](images/gerber-components-dialog.png)

Opens with **Show Components** in the context menu of the file in the tree. The
item is present only if the file has components.

On the left is the component table, on the right a layout of the component bodies
on a black background. You can move the splitter between them; the window size,
the splitter position and the column widths are remembered.

The components are grouped by the letter prefix of the designator (`C`, `R`,
`U`…) and sorted by number inside each group: `R2` comes before `R10`.
Designators without a number after the letters are collected in the
**unsorted** group.

| Column | What it shows |
|---|---|
| **Ref Des** | Reference designator (`.C`) |
| **Manufacturer part number** | Part number (`.CMPN`) |
| **Value** | Value (`.CVal`) |
| **Mount type** | **TH**, **SMD**, **Fiducial**, **Other** or **BGA** (`.CMnt`; an unknown value is shown as **Other**) |
| **Footprint name** | Footprint name (`.CFtp`) |
| **Package name** | Package (`.CPgN`) |
| **Package description** | Package description (`.CPgD`) |
| **Height** | Height (`.CHgt`), in file units |

When you select a row:

- on the main canvas the component outline is drawn in red, and the view zooms
  to it;
- in the layout in the window its body is filled with white.

The **OK** and **Cancel** buttons simply close the window: nothing can be edited
in it.
