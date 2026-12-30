# Region

An area: one or more bodies with holes and islands. It is stored exactly, arcs stay arcs.

**Available in:** [G-code generation](generate.md), [toolpath scripts](toolpaths.md), [hook scripts](hooks.md), [shapes](shapes.md).

**How to get it:** `tp.source()`, [`geo.region(…)`](geo.md#building), any boolean operation, `offset()`. In a hook script it is the value of the `source` and `area` points.

Each call returns a new region and does not touch the original one, so calls are written as a chain:

```js
var paths = tp.source().offset(tp.tool.diameter).contours().order();
//          Region      → Region                → Lines     → Lines
```

## Boolean operations

<!-- script-api: Region -->
| Function | What it does | Returns |
|---|---|---|
| `region.unite(other, …)` | Union with other regions | Region |
| `region.subtract(other, …)` | Difference: without the other regions | Region |
| `region.intersect(other, …)` | Intersection with other regions | Region |
| `region.exclude(other, …)` | Exclusion: what is in only one of the two | Region |

An operand is a region, a closed path, lines, or an array of them, see [Geo](geo.md#unitea-b).

## Form

<!-- script-api: Region -->
| Function | What it does | Returns |
|---|---|---|
| `region.offset(delta)` | The region inflated (`delta > 0`) or shrunk (`delta < 0`). `delta` is the **full width**: the boundary moves by half of it | Region |
| `region.solid()` | The silhouette: the same bodies without holes | Region |
| `region.removeSmall(size)` | Without small bits: pieces smaller than a circle of the radius `size` | Region |
| `region.bodies()` | The bodies one by one | array of Region |
| `region.contours()` | The boundary: outer contours and holes | [Lines](lines.md) |
| `region.contains(x, y)` | Whether the point is inside the region. A point can be passed too: `contains({ x, y })` | `true` or `false` |

## Properties and data

<!-- script-api: Region -->
| | What it is | Type |
|---|---|---|
| `region.count` | The number of bodies | number |
| `region.empty` | The region is empty | `true` or `false` |
| `region.area` | The area, mm² | number |
| `region.bounds` | The bounding box | [Bounds](path.md#bounds) |
| `region.toArray()` | The bodies as plain JavaScript objects | array of [Body](#body) |

## Operation steps

These steps know the tool and the job, so only [toolpath scripts](toolpaths.md) and [hook scripts](hooks.md) have them.

<!-- script-api: Region -->
| Function | What it does | Returns |
|---|---|---|
| `region.loops(step, limit, base)` | Concentric loops with the distance `step` between them: `step < 0` goes inward while there is room, `step > 0` goes outward, `limit` of them. `base` is the offset of the first loop (full width) | [Lines](lines.md) |
| `region.innerLoops(limit)` | Loops inward from the wall, the first one a cutter radius away from it, with the step of the tool. No more than `limit` of them, 0 means to the end | [Lines](lines.md) |
| `region.zigzag(step, angle)` | A zigzag: strokes with the step `step` at the angle `angle` (degrees, clockwise), linked along the walls | [Lines](lines.md) |
| `region.fillArea(forbidden, minFeature)` | The area for the center of the cutter: the bodies shrunk by the radius, without the region `forbidden` and pieces smaller than `minFeature` | Region |
| `region.outline()` | A lap around the part, a radius away from the silhouette | [Outline](#outline) |
| `region.cutouts(margin, frame)` | The cutouts: what is left of the bounding frame with the field `margin` after the region is subtracted. The field between the frame and the part does not count as a cutout; `frame = true` keeps it too | array of Region |
| `region.pocketBodies(side)` | What a pocket clears from the side `side`: inside, the bodies themselves; outside, everything they do not occupy | array of Region |

For an array of regions `fillArea` is a free function: `tp.fillArea(bodies, forbidden, minFeature)`.

## Details

### offset(delta)

The center of a cutter that touches the edge of a region from the outside goes along `region.offset(d).contours()`, where `d` is the cutter diameter; from the inside, along `region.offset(-d).contours()`. Outer corners are rounded with arcs.

Shrinking too much gives an empty region. Check `empty` if it matters.

### Body

A body from `region.toArray()`. [`geo.region()`](geo.md#regiondata) assembles an array of such bodies back into a region.

<!-- script-api: Body -->
| | What it is | Type |
|---|---|---|
| `body.outer` | The outer contour | [Path](path.md) |
| `body.holes` | The holes | array of [Path](path.md) |

### Outline

What `region.outline()` returns.

<!-- script-api: Outline -->
| | What it is | Type |
|---|---|---|
| `outline.loops` | The loops of the lap | [Lines](lines.md) |
| `outline.swept` | The strip these loops remove | Region |
| `outline.keepOut` | Where the cutter must not go any farther | Region |

## See also

- [Geo](geo.md): build a region
- [Lines](lines.md): what to do with the contours next
- [Tp](tp.md): hand the result over to the operation
