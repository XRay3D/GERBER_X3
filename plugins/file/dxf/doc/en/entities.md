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

- the insertion point, scale, rotation and block base point are taken into
  account, along Z as well;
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

A silhouette is a closed contour with holes. Each side has its own layer color.
An empty silhouette gives no layer. The set of sides is taken from the settings
when the file is opened.

If your CAD can save the model as STEP, prefer that format: arcs stay arcs there, and
the holes get into drilling, see [STEP](help:file_step/index.md).

![A DXF file with a 3D mesh](images/dxf-projections.png)

The program suggests the height of the model as the thickness of the workpiece in
the [G-code properties](help:gcode/properties.md#thickness-from-the-open-files).

### Flat areas

The flat areas of the model that face the viewer are separate layers under the
row of their side, one layer for each depth. The layer is named after the depth:
“Depth: 4.500 mm”. The deeper the area, the darker its color.

An area holds only what is visible on it: a deeper pocket or a higher boss
leaves a hole in it. So you can select the floor of a pocket with a click and
pass it to the Pocket Offset operation. Sloped and curved surfaces give no flat
areas.

### Outlines of the model

With the **Paths** type, the layer of a side shows the outlines of the model that
are visible from that side: the creases of its surface and its silhouettes. The
triangulation lines, that is, the diagonals of flat faces and the strips of
rounded surfaces, are left out: an edge where the faces meet at less than 30° is
not an outline. Whatever is covered by a surface is dropped, and an edge that is
covered in part keeps its visible part. The layers of the flat areas show their
borders with this type.

## Depth

The plugin stores a depth for each object: the distance down from the zero of
the drawing. The tooltip shows it when you point at a fill or an outline, and an
operation form takes it by itself if you choose the depth
[**A**](help:gcode/form.md#auto).

The depth of an object is its Z height in the drawing measured down from zero:

- for flat objects and for the top view, zero is the highest point of the
  drawing or Z = 0, see [Depth of objects](index.md#depth-of-objects);
- for the other sides of a 3D model, zero is the point of the model nearest to
  the viewer;
- the silhouette of a 3D model has the depth of its very bottom: it is used to
  cut the part right through.

Sloped lines have no depth, and neither does a drawing where everything lies at
the same height.

If the contours of a layer lie at different heights, each depth gives its own
fill: a smaller contour is cut out of a larger one instead of alternating with
it as usual. Two equal contours one above the other are the upper and the lower
edge of the same wall, and the fill gets the depth of the lower one.

A contour inside a contour of the same height is a hole, as usual. But if a fill
of another depth lies between them, it is a separate floor: a circle at Z = 0
inside a pocket is an island, even if the frame of the part is also at Z = 0, and
the pocket goes around it.

A project saved by an earlier version has no depths: open the drawing again.
