# Drawing entities

What gets from a DXF file onto the canvas, and how. The plugin reads the
`HEADER`, `TABLES` (layers, text styles), `BLOCKS` and `ENTITIES` sections;
other sections are skipped.

An entity that could not be read or built is skipped with an entry in the
log, and the rest of the drawing opens. Entities in paper space and invisible
entities are not drawn.

## Geometry

| Entity | How it is built |
|---|---|
| `LINE` | A segment, outline only |
| `ARC` | An arc drawn counterclockwise from the start angle to the end angle, outline only |
| `CIRCLE` | A circle, outline and filled disk |
| `ELLIPSE` | An ellipse or an elliptical arc |
| `SPLINE` | A NURBS spline (from control points, knots and weights) |
| `LWPOLYLINE` | A polyline with arc segments (bulge). A closed one is solid; with width, there is also a band of that width along the contour. An open one with width is a band of that width. The width is constant (code 43); variable width (codes 40/41 on vertices) is for now drawn with the largest of the widths, with a warning in the log |
| `POLYLINE` | A 2D polyline with arc segments. The width works as in `LWPOLYLINE`: the 40/41 widths of the polyline apply to vertices without their own. Polyface and polygon meshes go into the [3D model](#3d-model-and-projections) |
| `SOLID`, `TRACE` | A filled quadrilateral |
| `3DFACE` | A flat face (all Z values are zero) is a filled quadrilateral; a face in 3D goes into the [3D model](#3d-model-and-projections) |
| `POINT` | A cross or a filled circle, depending on the [setting](index.md#points). The size is `$PDSIZE` of the drawing if it is set as a number, otherwise 1 mm. The filled circle is a stamp and can be drilled |
| `HATCH` | A solid fill of the hatch boundaries; the pattern is not drawn. A boundary is a polyline with arc segments or a chain of edges: lines, arcs, elliptical arcs, splines. Nested boundaries are holes (even–odd) |
| `TEXT`, `MTEXT` | Text is converted to filled letter outlines, see [Text](#text) |
| `INSERT` | A block reference, see [Blocks](#blocks) |
| `DIMENSION` | The ready-made dimension block that the CAD program saves with the dimension is drawn |

What is solid and what is a hole is decided by the nesting of closed contours
within the layer, not by their direction: a contour inside a contour is a hole,
and inside a hole it is solid again.

Entities with a negative extrusion direction (drawn “from below”, with the
normal along −Z) are mirrored so that they look as they are seen from above.

### What is not drawn

`ATTRIB`, `ATTDEF`, `RAY`, `XLINE`, `MLINE`, `LEADER`, `MLEADER`,
`TABLE`, `TOLERANCE`, `IMAGE`, `WIPEOUT`, `REGION`, `BODY`, `SURFACE`,
`MESH`, `HELIX`, `SHAPE`, `VIEWPORT`, `UNDERLAY`, OLE objects, `LIGHT`,
`SUN`, `SECTION`, proxy objects and entities of unknown types are read without
an error, but they do not appear on the canvas.
If you need such an entity, explode it into lines and arcs in the CAD
program.

## Layers

Each entity goes to its own layer (code 8). The layer color comes from the
layer table. A layer that is off (negative color number) or frozen is hidden
when the file is opened. Layers in which no entity was built are not shown in
the file tree.

## Blocks

`INSERT` inserts a block from the `BLOCKS` section:

- the insertion point, X and Y scale, rotation and block base point are taken
  into account;
- an insert array (number of rows and columns, spacing) is expanded into
  copies;
- blocks can be nested; a block that inserts itself is skipped with a
  warning;
- a block entity on layer `0` goes to the layer of the insert, the others go
  to their own layers.

Entities from a block definition are not drawn by themselves, only through
its inserts.

## Text

`TEXT` and `MTEXT` are drawn with the font from the text style of the drawing
if that font is installed in the system. Otherwise the default font from the
settings is used, see [Settings](index.md#settings).

Height, justification, rotation, width factor (`TEXT`) and stretching between
two points (the Align and Fit justifications) are taken into account.

Special characters and codes:

- `%%d` is °, `%%p` is ±, `%%c` is ⌀, `%%nnn` is the character with code nnn;
- in `MTEXT`: `\P` is a new line, `\U+XXXX` is a Unicode character, `\S` is a
  stacked fraction (written with “/”), `\~` is a non-breaking space;
- formatting codes (font, color, height, underline and so on) are removed from
  `MTEXT`; they do not affect how the text looks.

## 3D model and projections

`POLYLINE` meshes (polyface and polygon) and 3D `3DFACE` faces are not placed
on the layers directly. The plugin collects them into one 3D model and, for each
side checked in the **3D projections** settings, builds a separate layer with
the silhouette of the model as seen from that side:

| Layer | View |
|---|---|
| 3D Top (XY) | From the top, onto the XY plane |
| 3D Bottom (XY) | From the bottom |
| 3D Front (XZ) | From the front, onto the XZ plane |
| 3D Back (XZ) | From the back |
| 3D Right (YZ) | From the right, onto the YZ plane |
| 3D Left (YZ) | From the left |

A silhouette is a closed contour with holes, fill only; it has no lines for the
**Paths** type. Each side has its own layer color. An empty silhouette gives no
layer. The set of sides is taken from the settings when the file is opened.

![A DXF file with a 3D mesh](images/dxf-projections.png)
