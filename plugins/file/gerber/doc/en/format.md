# Format support

The plugin reads Gerber according to the Ucamco specification: RS-274X with X2
attributes and X3 components. This page describes what it understands of the
format and how. For the full description of the format, see the
[Ucamco](https://www.ucamco.com/en/gerber) website.

All dimensions inside the program are in millimeters: a file in inches is
converted when it is read.

## Text preparation

Before parsing, the file text is converted to one command per line:

- line breaks, tabs and empty lines do not matter;
- several commands on one line (`G01X…Y…D01*G01X…*`) are separated;
- an extended command split over several lines, or a `%…%` block with several
  commands inside, is put together and split at each `*`;
- a single `%` on a line closes the block started on the lines above.

## Coordinate format and units

| Command | What it does |
|---|---|
| `%FS…X..Y..*%` | Coordinate format: the number of integer and decimal digits in X and Y, zero omission (`L` — leading, `T` — trailing, deprecated), notation (`A` — absolute, `I` — incremental, deprecated). Until this command appears: 3 integer and 4 decimal digits, millimeters |
| `%MOMM*%`, `%MOIN*%` | Units: millimeters or inches |
| `G70`, `G71` | Deprecated commands for inches and millimeters; work in the same way |
| `G90`, `G91` | Deprecated commands for absolute and incremental notation; supported |

Coordinates with a decimal point are also read.

## Apertures

`%ADD…*%` defines an aperture. All standard apertures are supported:

| Aperture | Parameters |
|---|---|
| `C` — circle | diameter, hole |
| `R` — rectangle | width, height, hole |
| `O` — obround | width, height, hole |
| `P` — polygon | outer diameter, number of vertices, rotation, hole |
| Macro | macro name and its parameters `$1`, `$2`… |

A block aperture is defined by a separate command, see [Block apertures](#block-apertures).

The hole of an aperture is always subtracted from its flash, with any polarity.

A track drawn with a circular aperture is built exactly, as the trace of a circle
along the path, with arcs. A track drawn with a rectangular aperture is the trace
of a rectangle: on diagonals it is wider than a strip of the same width. For
other aperture types the track width is taken from the aperture size, as for a
circle.

`D10`…`D999` (and the deprecated `G54D…`) selects the current aperture.

## Aperture macros

`%AM…*%` is a macro. Supported primitives:

| Code | Primitive |
|---|---|
| 0 | comment |
| 1 | circle |
| 4 | outline (a polygon defined by points) |
| 5 | polygon (regular), 3…12 vertices |
| 6 | moiré |
| 7 | thermal |
| 20 | vector line (a segment of a given width) |
| 21 | center line (a rectangle defined by its center) |

- The exposure parameter of a primitive is taken into account: 1 adds material,
  0 removes it. Primitives are applied in order.
- `$n` variables and expressions with them (`$3=$1x2`, arithmetic, `x` as
  multiplication) are evaluated.
- The rotation of a primitive (the last parameter) is taken into account.
- An invalid primitive (missing parameters, invalid values, unknown code) is
  skipped and recorded in the log; the others are drawn.

## Drawing

| Command | What it does |
|---|---|
| `D01` | Draw a line or an arc to the point |
| `D02` | Move without drawing |
| `D03` | Flash the current aperture at the point |
| `G01` | Linear interpolation |
| `G02`, `G03` | Clockwise and counterclockwise arc, the center is given by `I`, `J` |
| `G74`, `G75` | Arc mode: single quadrant or multi quadrant (full circle) |
| `G04` | Comment, skipped. The exception is an attribute in a `G04 #@! …` comment, see [X2 attributes](#x2-attributes) |
| `M02` (`M00`, `M01`) | End of file |

The interpolation mode stays in effect until `G01`/`G02`/`G03` changes it
explicitly: selecting an aperture, a comment or `G74`/`G75` in between does not
reset it.

If there was neither `G74` nor `G75` in the file before an arc, the mode is
determined from the arc itself: if the center at the start point plus the signed
`I`, `J` gives equal start and end radii, the mode is multi quadrant (`G75`),
otherwise single quadrant (`G74`). One warning per file is written to the log. In
single quadrant mode (`G74`), an arc for which no suitable center is found is
replaced by a straight segment, also with a warning.

## Regions

`G36` … `G37` is a region (a filled contour). A contour may touch itself (this is
how holes are made in Gerber, with cut-ins): it is split into separate loops, and
nesting determines which of them are solid and which are holes.

## Polarity and transformations

| Command | What it does |
|---|---|
| `%LPD*%`, `%LPC*%` | Polarity of the objects that follow: dark adds copper, clear removes it from what is already drawn |
| `%LMN*%`, `%LMX*%`, `%LMY*%`, `%LMXY*%` | Aperture mirroring for flashes |
| `%LR…*%` | Aperture rotation for flashes, degrees |
| `%LS…*%` | Aperture scaling for flashes and tracks |
| `%IPPOS*%`, `%IPNEG*%` | Deprecated image polarity; treated as `%LPD*%` / `%LPC*%` |

The layer is built in order: consecutive objects of the same polarity are merged,
and clear objects are subtracted from everything accumulated up to that point.

## Step and repeat

`%SRX…Y…I…J…*%` … `%SR*%` repeats a block of objects in an X × Y grid with steps
I, J. A new `%SR…*%` command closes the previous step and repeat. If the file
breaks off without the closing `%SR*%`, the objects accumulated so far are used.
A step and repeat inside a block aperture adds to the block.

## Block apertures

`%ABD…*%` … `%AB*%` is a block aperture: a set of objects that is then flashed as
one aperture. Blocks can be nested.

## X2 attributes

An attribute is also read from a comment of the form `G04 #@! TO.N,GND*`: this is
how KiCad with the X2 format turned off and LibrePCB write them. It means the same
as `%TO.N,GND*%`.

| Command | What is used from it |
|---|---|
| `%TF.FileFunction…*%` | The side of the layer (`Top`, `Bot`), see [Layer side](index.md#layer-side). For `Profile` (board outline) the **Aperture paths** view is set at once |
| `%TA.AperFunction…*%` | Aperture function. `ComponentMain` (component reference point), `ComponentPin` (pin) and `ComponentOutline` (body outline) are used, see [Components](components.md) |
| `%TO.N,…*%` | The net of an object, see [Netlist](netlist.md). An empty name means an object outside any net, several names mean merged nets |
| `%TO.P,…*%` | Component pin: reference designator, number, name |
| `%TO.C,…*%`, `%TO.CRot`, `.CMfr`, `.CMPN`, `.CVal`, `.CMnt`, `.CFtp`, `.CPgN`, `.CPgD`, `.CHgt`, `.CLbN`, `.CLbD`, `.CSup` | A component and its properties |
| `%TD*%`, `%TD.N*%` | Removes the net from the objects that follow |

The other attributes are read without errors but do not affect the image.

## What is skipped

- `%LN…*%` (layer name) is accepted and changes nothing.
- Other extended commands of the form `%XX…*%` (for example, the deprecated `OF`,
  `SF`, `MI`, `IR`, `AS`) are accepted without an error but do not affect the
  image.
- A line that does not match any command is skipped and recorded in the
  log.
