# Properties

The project properties, that is, what is set on the [G-Code Properties](help:gcode/properties.md) panel. Read-only.

**Available in:** [G-code generation](generate.md), [postprocessors](postprocessor.md).

**How to get it:** `file.properties`, `ctx.properties`.

## Properties

<!-- script-api: Properties, properties.tiling: Properties.tiling -->
| | What it is | Type |
|---|---|---|
| `properties.safeZ` | **Safe Z**: the rise at the start and at the end of the program | number |
| `properties.clearance` | **Clearance Z**: moves between toolpaths | number |
| `properties.plunge` | **Plunge Z**: the tool goes down to it fast | number |
| `properties.boardThickness` | The board thickness, mm | number |
| `properties.copperThickness` | The copper thickness, mm | number |
| `properties.glue` | The glue, mm: the ends of lines this far apart are joined | number |
| `properties.home` | The Home marker | `{ x, y }` |
| `properties.zero` | The Zero marker | `{ x, y }` |
| `properties.pins` | The four pins | array of `{ x, y }` |
| `properties.pinsUsed` | Which of the pins are on | array |
| `properties.pinsPlaced` | The pins have been placed | `true` or `false` |
| `properties.workRect` | The work area | `{ x, y, width, height }` |
| `properties.viewRect` | The visible part of the canvas | `{ x, y, width, height }` |
| `properties.tiling` | The layout of copies | object |
| `properties.tiling.stepsX` | Copies along X | number |
| `properties.tiling.stepsY` | Copies along Y | number |
| `properties.tiling.spacingX` | The gap between copies along X, mm | number |
| `properties.tiling.spacingY` | The gap between copies along Y, mm | number |

## See also

- [File](file.md), [Ctx](ctx.md)
