# Geo

The `geo` object builds regions, lines and paths and performs boolean operations on them. Arcs stay arcs: a circle minus a rectangle is an arc and a segment, not a polyline.

**Available in:** [G-code generation](generate.md), [toolpath scripts](toolpaths.md), [hook scripts](hooks.md), [shapes](shapes.md). [Postprocessors](postprocessor.md) do not have it: a post sees only `ctx`.

**How to get it:** the global name `geo`.

```js
var plate = geo.region(geo.rectangle(0, 0, 60, 40));
var holes = [geo.circle(-20, 0, 6), geo.circle(20, 0, 6)];
var part  = plate.subtract(holes).unite(geo.circle(0, 20, 12));
```

The units are millimeters, the angles are degrees, counterclockwise from the X axis.

## Building

<!-- script-api: Geo -->
| Function | What it does | Returns |
|---|---|---|
| `geo.region(data)` | A region from paths, lines or an array of `{ outer, holes }`. Without a parameter it is empty | [Region](region.md) |
| `geo.lines(data)` | Lines from a path, a region or an array of paths. Without a parameter they are empty | [Lines](lines.md) |
| `geo.path(points, closed = true)` | A path from a list of points | [Path](path.md) |
| `geo.circle(cx, cy, diameter)` | A circle by its center and **diameter** | [Path](path.md) |
| `geo.rectangle(cx, cy, width, height, angle = 0)` | A rectangle by its center and dimensions, rotated around the center | [Path](path.md) |
| `geo.arc(cx, cy, radius, start, sweep)` | An arc, an open path. `sweep` greater than zero is counterclockwise, less than zero is clockwise | [Path](path.md) |

## Boolean operations

<!-- script-api: Geo -->
| Function | What it does | Returns |
|---|---|---|
| `geo.unite(a, b, …)` | Union | [Region](region.md) |
| `geo.subtract(a, b, …)` | Difference: the first one without all the others | [Region](region.md) |
| `geo.intersect(a, b, …)` | Intersection: what is both in the first one and in the others | [Region](region.md) |
| `geo.exclude(a, b, …)` | Exclusion: what is in only one of the two | [Region](region.md) |

## Arcs and angles

<!-- script-api: Geo -->
| Function | What it does | Returns |
|---|---|---|
| `geo.polar(radius, deg)` | A point on a circle around (0, 0) | `{ x, y }` |
| `geo.bulge(x1, y1, x2, y2, cx, cy, ccw = true)` | The [bulge](path.md#point) of an arc from the first point to the second around the center; `ccw` is counterclockwise | number |
| `geo.arcCenter(a, b)` | The center of the arc that goes from the point `a` of a path to the next point `b` | `{ x, y }`, `null` for a segment |
| `geo.deg2rad(deg)` | Degrees to radians | number |
| `geo.rad2deg(rad)` | Radians to degrees | number |

## Details

### region(data)

The parameter is a path, lines, a region, an array of them, or an array of `{ outer, holes }` as [`region.toArray()`](region.md#properties-and-data) gives. The contours are assembled the same way as what is selected on the canvas: tiny gaps are healed, a nested contour becomes a hole, one nested in it becomes an island.

```js
var ring = geo.region([geo.circle(0, 0, 20), geo.circle(0, 0, 10)]);   // a ring
```

An open path is an error: it does not bound an area. A strip around it is made by [`lines.offset()`](lines.md#offsetdelta).

### path(points, closed)

A point is `{ x, y, bulge }` or an array `[x, y]`, `[x, y, bulge]`; `bulge` can be left out. The path is closed unless the second parameter says otherwise; you do not need to repeat the first point at the end.

```js
var slot = geo.path([[-5, -2], [5, -2, 1], [5, 2], [-5, 2, 1]]);       // a slot with rounded ends
```

### unite(a, b)

An operand of any of the four operations is a region, a closed path, lines of closed paths, or an array. The elements of an array add up: `geo.subtract(plate, holes)` subtracts all the holes even if they overlap. There can be any number of operands.

To unite many bodies, pass them in one call, `geo.unite(list)`. This is much faster than `unite` in a loop.

`geo.unite(a, b)` and `a.unite(b)` are the same thing. The function is handy when `a` is a path: a path has no `unite` method.

## See also

- [Region](region.md), [Lines](lines.md), [Path](path.md)
- [Examples](examples.md)
