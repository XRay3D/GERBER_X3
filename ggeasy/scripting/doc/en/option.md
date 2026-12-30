# Option

An option of a script. The program builds the fields in a form or in the settings from the `options` list and gives the values to the script by name.

**Available in:** [toolpath scripts](toolpaths.md), [hook scripts](hooks.md), [postprocessors](postprocessor.md), [shapes](shapes.md), [G-code generation](generate.md).

**How to declare:** `var options = [ … ]`, and in a postprocessor the `post.options` field.

```js
var options = [
    { name: "walls", type: "choice", values: ["off", "first", "last"], default: "last",
      label: { en: "Pass along the walls", ru: "Обход по контуру" } },
    { group: { en: "More", ru: "Ещё" }, options: [
        { name: "angle", type: "number", min: -180, max: 180, step: 5, decimals: 1, default: 45,
          label: { en: "Angle, °", ru: "Угол, °" },
          tip: { en: "Clockwise from the X axis.", ru: "По часовой от оси X." } },
    ] },
];
```

The values come in the parameter `p`, as `p.walls` and `p.angle`, in a post as `ctx.options.walls`, and in a generation script as `file.options.walls`.

## Fields

<!-- script-api: Option -->
| Field | What it sets |
|---|---|
| `name` | The name: the value comes to the script and is stored under it |
| `type` | `"bool"` — a checkbox, `"number"` — a number, `"choice"` — a list, `"text"` — several lines of text. Without it, `"bool"` |
| `default` | The default value. Without it: off, `min`, the first choice, empty |
| `values` | The choices for `"choice"`: strings or `{ value, label }`, see [Labels of choices](#labels-of-choices). The `"off"` choice is shown in the list as “no” |
| `min` | The lower limit for `"number"`. Without it, 0 |
| `max` | The upper limit for `"number"`. Without it, 1 000 000 |
| `step` | The step of the field for `"number"`. Without it, 1 |
| `decimals` | The number of decimal places for `"number"`. Without it, 3 |
| `label` | The label: a string, or labels by language `{ en: "…", ru: "…" }`. Without it, the name of the option |
| `tip` | The explanation for the tooltip: a string or `{ en: "…", ru: "…" }` |
| `group` | This is not an option but a group: here is its title, a string or labels by language |
| `options` | The options and nested groups of this group |

## Details

### Labels of choices

A choice is a string or an object: the script gets `value`, the user sees `label`.

```js
{ name: "retract", type: "choice", default: "full",
  values: [
      { value: "full", label: { en: "full retract", ru: "полный вывод" } },
      { value: "short", label: { en: "short retract", ru: "короткий отскок" } },
  ],
  label: { en: "Between passes", ru: "Между проходами" } },
```

`default` and the commands take the `value`.

### Groups

Groups can be nested to any depth. A group without options is not shown, neighbouring groups with the same title merge. A group is only the layout: the value comes as `p.<name>` wherever the option is, so the names must not repeat across the groups either. An option can be moved to another group, the saved value stays with it.

### Options of shapes

[Shapes](shapes.md) take only `"number"` and `"bool"`: a project stores an option of a shape as a number. The groups of a shape are not shown, the options go in one list.

### Errors in the description

An option without a name, with a name already taken, of an unknown type, or a list without choices is skipped, and a warning is written to the log.

### Command line

The name is written with hyphens: `stepOver` — `step-over=0.3`. See [Command line](help:ggeasy/cli.md).

## See also

- [Options fitted to the tool](toolpaths.md#options-fitted-to-the-tool)
