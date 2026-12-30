# All classes

In alphabetical order. The ready functions for generation scripts are apart, in [common_gcode.js](common.md).

| Class | What it is | Available in |
|---|---|---|
| [Body](region.md#body) | A body from `region.toArray()`. | [G-code generation](generate.md), [hook scripts](hooks.md), [toolpath scripts](toolpaths.md), [shapes](shapes.md) |
| [Bounds](path.md#bounds) | The bounding box of a path, lines or a region, mm. | [G-code generation](generate.md), [hook scripts](hooks.md), [toolpath scripts](toolpaths.md), [shapes](shapes.md) |
| [Bridges](bridges.md) | The bridges of a profile. | [G-code generation](generate.md) |
| [Builder](builder.md) | The builder of a shape contour: it leads a line from point to point. | [shapes](shapes.md) |
| [Ctx](ctx.md) | What a postprocessor sees: the data of a program. | [postprocessors](postprocessor.md) |
| [File](file.md) | The object of a generation script: the toolpaths, the depths, the output of G-code lines and everything about this program. | [G-code generation](generate.md) |
| [Geo](geo.md) | The `geo` object builds regions, lines and paths and performs boolean operations on them. | [G-code generation](generate.md), [hook scripts](hooks.md), [toolpath scripts](toolpaths.md), [shapes](shapes.md) |
| [Holes](ctx.md#holes) | The holes for [`post.drill(ctx, holes)`](post.md#drillctx-holes). | [postprocessors](postprocessor.md) |
| [Hump](bridges.md#hump) | The path over a bridge in three pieces, returned by `ext.split()`. | [G-code generation](generate.md) |
| [Lines](lines.md) | A set of paths, closed contours and open lines, in order. | [G-code generation](generate.md), [hook scripts](hooks.md), [toolpath scripts](toolpaths.md), [shapes](shapes.md) |
| [Option](option.md) | An option of a script. | [G-code generation](generate.md), [postprocessors](postprocessor.md), [hook scripts](hooks.md), [toolpath scripts](toolpaths.md), [shapes](shapes.md) |
| [Outline](region.md#outline) | What `region.outline()` returns. | [hook scripts](hooks.md), [toolpath scripts](toolpaths.md) |
| [Path](path.md) | One path: a closed contour or an open line. | [G-code generation](generate.md), [hook scripts](hooks.md), [toolpath scripts](toolpaths.md), [shapes](shapes.md) |
| [Piece](bridges.md#piece) | A piece of a path between the edges of bridges or on a bridge itself: an element of the array that `ext.chain()` returns. | [G-code generation](generate.md) |
| [Point](path.md#point) | A vertex of a path. | [G-code generation](generate.md), [hook scripts](hooks.md), [toolpath scripts](toolpaths.md), [shapes](shapes.md) |
| [Post](post.md) | Describes a G-code dialect: the words of a block, the arcs, the header, the footer and the spindle codes. | [postprocessors](postprocessor.md) |
| [Properties](properties.md) | The project properties, that is, what is set on the [G-Code Properties](help:gcode/properties.md) panel. | [G-code generation](generate.md), [postprocessors](postprocessor.md) |
| [Region](region.md) | An area: one or more bodies with holes and islands. | [G-code generation](generate.md), [hook scripts](hooks.md), [toolpath scripts](toolpaths.md), [shapes](shapes.md) |
| [Shape](shape.md) | Builds a shape: each call adds a contour. | [shapes](shapes.md) |
| [Tool](tool.md) | A tool from the [tool database](help:tooldatabase/index.md). | [G-code generation](generate.md), [postprocessors](postprocessor.md), [hook scripts](hooks.md), [toolpath scripts](toolpaths.md) |
| [Tp](tp.md) | The calculation of a toolpath: what is selected, what cuts it and how deep, and where to hand over the result. | [hook scripts](hooks.md), [toolpath scripts](toolpaths.md) |
