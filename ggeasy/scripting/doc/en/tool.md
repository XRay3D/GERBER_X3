# Tool

A tool from the [tool database](help:tooldatabase/index.md). The fields are the same in all scripts.

**Available in:** everywhere except shapes.

**How to get it:** `file.tool` in [G-code generation](generate.md), `ctx.tool` in a [postprocessor](postprocessor.md), `tp.tool` in a [toolpath script](toolpaths.md) and a [hook script](hooks.md), the second parameter of the function [`adjust(p, tool)`](toolpaths.md#options-fitted-to-the-tool).

## Properties

<!-- script-api: Tool -->
| | What it is | Type |
|---|---|---|
| `tool.name` | The name | string |
| `tool.note` | The note | string |
| `tool.type` | The kind: `"drill"`, `"endMill"`, `"engraver"`, `"laser"`, `"threadMill"` | string |
| `tool.diameter` | The diameter **at the depth of cut**, mm. See [below](#diameter) | number |
| `tool.length` | The length of the cutting edge, mm | number |
| `tool.angle` | The angle of the engraver cone or the drill tip, degrees; for a thread mill, the diameter for the thread, mm | number |
| `tool.flutes` | The number of flutes | number |
| `tool.passDepth` | The depth pass, mm; for a thread mill, the thread pitch | number |
| `tool.stepOver` | The step between passes, mm | number |
| `tool.feedPerTurn` | The feed per revolution, mm | number |
| `tool.feedRate` | The feed rate, mm/min | number |
| `tool.plungeRate` | The plunge rate, mm/min | number |
| `tool.spindleSpeed` | The spindle speed, rpm; for a laser, the power | number |
| `tool.cuttingSpeed` | The cutting speed, m/min; 0 means the spindle speed is set by hand | number |
| `tool.id` | The number in the tool database | number |

<!-- script-api: TpTool -->
| | What it is | Type |
|---|---|---|
| `tool.index` | Which of the selected tools it is, from zero. Only `tp.tool` has it | number |

## Functions

<!-- script-api: Tool -->
| Function | What it does | Returns |
|---|---|---|
| `tool.diameterAt(height)` | The diameter at the height `height` above the tip, mm | number |

## Details

### Diameter

An end mill has one diameter. For an engraver and a drill it depends on the height: `tool.diameter` is the width of the cone at the depth of this operation and not the shank diameter; for a laser it is the width of the trace. For another depth use `tool.diameterAt(depth)`.

In the function `adjust(p, tool)` there is no depth yet, and there `tool.diameter` is the diameter from the database.

## See also

- [File](file.md), [Tp](tp.md), [Ctx](ctx.md)
