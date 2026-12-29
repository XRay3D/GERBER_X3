# Format support

This page lists what the plugin understands of the Excellon format. A line that
does not match any command is skipped and recorded in the log.

All dimensions inside the program are in millimeters: a file in inches is
converted. Coordinates farther than one meter from zero are clipped to ±1000 mm.

## Header and number format

| Command | What it does |
|---|---|
| `M48` | Start of the header |
| `%`, `M95` | End of the header |
| `METRIC`, `INCH` | Units. They can be followed, separated by commas, by `LZ` or `TZ` for the zeros and by a number template, for example `METRIC,LZ,000.000`: 3 integer and 3 decimal digits |
| `FMAT,…` | Inches and leading zeros (`LZ`), if the units and zeros were not set earlier by `METRIC`/`INCH` or `M71`/`M72` |
| `M71`, `M72` | Millimeters, inches |
| `;FILE_FORMAT=3:3` | A comment with the number of integer and decimal digits |
| `G90`, `G91` | Absolute and incremental coordinates |

Anything the file does not specify is taken from the settings, see
[Settings](index.md#settings).

## Tools

| Entry | What it does |
|---|---|
| `T01C0.8` | Sets the diameter of tool 1 (in file units) and selects it |
| `T01` | Selects tool 1 |
| `;HOLESIZE 1 = 32 PLATED MILS` | Tool diameter from a comment. The unit is a word in the line: `MILS`/`MIL` (thousandths of an inch), `MM`, `INCH`. Without it, mils in an inch file and millimeters in a metric file. Changing the units in the format window does not change these diameters. The first such tool becomes current at once |
| `M00` | In a file where tools are defined by `HOLESIZE` comments and there are no `T` commands, switches to the next tool by number. Otherwise does nothing |

The plugin does not use the feed and speed (`F`, `S` in the `T` line): cutting
parameters are set in the [tool database](help:tooldatabase/index.md).

## Holes

| Entry | What it does |
|---|---|
| `X…Y…` | A hole with the current tool. An omitted coordinate keeps its previous value |
| `R<n>X…Y…` | n more holes, each offset by X, Y from the previous one |
| `G05` | Drill mode (after routing) |

On the canvas, a hole is a circle with the tool diameter.

## Slots

A slot is a pass of the tool along a path. On the canvas it is a strip as wide
as the tool diameter, with rounded ends.

| Entry | What it does |
|---|---|
| `X…Y…G85X…Y…` | A slot from the first point to the second |
| `G00X…Y…` | Rout mode, move to the point |
| `M15` | Start of a pass at the current point |
| `G01X…Y…` | A straight segment to the point |
| `G02X…Y…A…`, `G03X…Y…A…` | A clockwise / counterclockwise arc with radius `A` to the point |
| `M16`, `M17` | End of the pass: the path becomes a slot |

## Other

| Entry | What it does |
|---|---|
| `;…` | Comment |
| `M30` | End of the program |
| Other `G` and `M` codes | Accepted, change nothing |
