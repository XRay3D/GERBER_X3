# Path

One path: a closed contour or an open line. It is a plain JavaScript object: a script can read and change its points directly.

**Available in:** [G-code generation](generate.md), [toolpath scripts](toolpaths.md), [hook scripts](hooks.md), [shapes](shapes.md).

**How to get it:** `file.getToolPaths(…)`, `lines.toArray()`, `lines.map(…)`, [`geo.path(…)`, `geo.circle(…)`](geo.md#building).

```js
var path = geo.path([[0, 0], [10, 0], [10, 5]]);
path.points[2].y = 8;
console.log(path.length, path.area);              // recalculated from the new points
```

## Properties

<!-- script-api: Path -->
| | What it is | Type |
|---|---|---|
| `path.points` | The vertices in order | array of [Point](#point) |
| `path.closed` | The path is closed: a segment goes from the last vertex to the first | `true` or `false` |
| `path.length` | The length, mm | number |
| `path.area` | The area inside a closed path, mm²; greater than zero means counterclockwise. For an open path it is 0 | number |
| `path.bounds` | The bounding box | [Bounds](#bounds) |
| `path.idle` | An idle move: the run-up of a fast laser raster, written with `S0`. Only paths from `file.getToolPaths()` have it | `true` or `false` |

`length`, `area` and `bounds` are calculated from the points on every access. In a long loop, keep the value in a variable.

## Functions

<!-- script-api: Path -->
| Function | What it does | Returns |
|---|---|---|
| `path.reversed()` | The same path backwards | Path |

## Details

### Closed path

The first vertex of a closed path is **not repeated** at the end. The last segment goes from `points[points.length - 1]` to `points[0]`, and its bulge belongs to the last vertex. So the segments are walked like this:

```js
var count = path.points.length;
for (var i = 0; i < (path.closed ? count : count - 1); ++i) {
    var from = path.points[i], to = path.points[(i + 1) % count];
    // from.bulge is the bulge of the segment from → to
}
```

### Point

A vertex of a path. Extra fields do no harm; without `bulge` the segment is straight.

<!-- script-api: Point -->
| | What it is | Type |
|---|---|---|
| `point.x`, `point.y` | The coordinates, mm | number |
| `point.bulge` | The bulge of the segment that **starts** at this vertex: 0 is a straight one, otherwise an arc | number |

The bulge is as in DXF: `tan(θ / 4)`, where θ is the central angle of the arc. Greater than zero is counterclockwise, less than zero is clockwise, 1 is a semicircle. You do not have to calculate it by hand: there is [`geo.bulge()`](geo.md#arcs-and-angles), and `geo.arcCenter(from, to)` gives the center of an arc.

### Bounds

The bounding box of a path, lines or a region, mm.

<!-- script-api: Bounds -->
| | What it is | Type |
|---|---|---|
| `bounds.left`, `bounds.right` | The smallest and the largest X | number |
| `bounds.top`, `bounds.bottom` | The smallest and the largest Y: the Y axis points up, but `top` is less than `bottom` | number |
| `bounds.width`, `bounds.height` | The width and the height | number |

## See also

- [Lines](lines.md): many paths at once
- [Geo](geo.md): build a path
- [`file.pathLines()`](file.md#pathlinespath-depth): write a path to the program
