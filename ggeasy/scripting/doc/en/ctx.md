# Ctx

What a postprocessor sees: the data of a program. There are no moves here, GGEasy writes them itself by the [block format](post.md#format).

**Available in:** [postprocessors](postprocessor.md).

**How to get it:** the first parameter of the functions of [`post`](post.md).

## Properties

<!-- script-api: Ctx -->
| | What it is | Type |
|---|---|---|
| `ctx.laser` | The program is for a laser | `true` or `false` |
| `ctx.name` | The name of the G-code file | string |
| `ctx.programName` | The name of the program | string |
| `ctx.spindleSpeed` | The spindle speed; for a laser, the power | number |
| `ctx.feedRate` | The feed rate, mm/min | number |
| `ctx.plungeRate` | The plunge rate, mm/min | number |
| `ctx.tool` | The tool | [Tool](tool.md) |
| `ctx.properties` | The project properties: heights, layout, markers | [Properties](properties.md) |
| `ctx.options` | The values of the [options of the post](option.md) by name | object |

## Holes

The holes for [`post.drill(ctx, holes)`](post.md#drillctx-holes). The numbers here are **strings** ready to be written, with the skew compensation applied.

<!-- script-api: Holes -->
| | What it is | Type |
|---|---|---|
| `holes.points` | The holes in order: `{ x, y }` | array |
| `holes.depths` | Z of the passes, the last one is the bottom | array of strings |
| `holes.retract` | **Plunge Z**: the drill goes down to it fast (the `R` word) | string |
| `holes.peck` | The step of a pass (the `Q` word) | string |
| `holes.feed` | The feed rate | string |
| `holes.fullRetract` | Between the passes the drill has to leave the hole completely | `true` or `false` |

## See also

- [Post](post.md)
