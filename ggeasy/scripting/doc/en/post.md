# Post

Describes a G-code dialect: the words of a block, the arcs, the header, the footer and the spindle codes. The moves are written by the program.

**Available in:** [postprocessors](postprocessor.md).

**How to get it:** the file of a post declares the global object `var post = { … }`.

```js
var post = {
    name: "My grbl",
    extension: "nc",
    comment: ";",
    arcs: "ij",
    format: { milling: { linear: "G?X?Y?Z?F?S?", arc: "G?X?Y?I+J+Z?F?S?" } },
    header: function(ctx) { return ["G21 G17 G90", "M3 S" + ctx.spindleSpeed]; },
    footer: ["M5", "M30"],
};
```

## Fields

<!-- script-api: Post -->
| Field | What it sets |
|---|---|
| `name` | Name in the list. If missing, the file name is shown |
| `description` | Description below the list |
| `extension` | Extension of the G-code file |
| `comment` | Comment style: `;` or `()` |
| `arcs` | Arcs: `"ij"` — `G2/G3 X Y I J`, I and J are relative to the start of the arc, a full circle is one block; `"r"` — `G2/G3 X Y R`, arcs of 180° or more are split in two; `"linear"` — each arc is replaced with G1 chords |
| `arcTolerance` | Maximum deviation of a chord from the arc for `"linear"`, mm |
| `format` | [Block format](#format). Separate for milling and laser; without `laser`, the milling format is used |
| `lineNumbers` | Block numbering: `false` or `{ start: 10, step: 10 }` |
| `header` | Header of the program |
| `footer` | Footer of the program |
| `spindleOn` | Spindle on |
| `spindleOff` | Spindle off |
| `laserOn` | Laser on; the second parameter of the function, `dynamic`, means dynamic power |
| `laserOff` | Laser off |
| `options` | [Options of the post](option.md). Without it there is no group in the settings |
| `helix` | How much of a [helix](#helix) the controller takes in one command: `"half"`, `"turn"`, `"turns"`. Without it, half a turn |
| `drill` | [Drilling cycles](#drillctx-holes): the function returns the lines of the cycle. Without it, holes are written as ordinary blocks |

The text fields (`header`, `footer` and the spindle and laser codes) are a string, an array of strings, or a function that returns a string or an array. If empty, nothing is written.

## Details

### format

A string of the letters G X Y Z I J R S F, each with a sign:

- `?` — write the word only if the value has changed. The exception is a full circle: X and Y are always written in its block, otherwise GRBL stops with error 26;
- `+` — always write;
- a space after the word — there will be a space after it in the G-code too;
- the letter is not in the string — the word is never written.

`linear` is for G0/G1 blocks, `arc` is for G2/G3.

N numbers are added to all blocks except comments, lines with `%` and lines that already have N or O.

### helix

`helix` tells how much of a helix the controller takes in one `G2`/`G3` command. It is a string, or a function of `ctx` that returns it:

| Value | What is written |
|---|---|
| `"half"` | A turn of a spiral plunge is two halves. This is the default: any controller accepts a helix in this form |
| `"turn"` | A turn is one line |
| `"turns"` | A turn is one line, and several turns of a [thread](help:gcthread/index.md) are one line with the `P` word, the number of turns. Only with `"ij"` arcs and without the skew correction |

### drill(ctx, holes)

`drill(ctx, holes)` writes [drilling](help:gcdrill/index.md) with the cycles of the machine. GGEasy itself brings the drill to the first hole and lowers it to **Clearance Z**, and the function returns the lines of the cycle. [`holes`](ctx.md#holes) holds numbers ready to be written.

If the function returns `null` or an empty list, these holes are written with ordinary `G0` and `G1`. This is how a post declines a case its cycles do not cover. See `grblhal.js` for an example.

## See also

- [Ctx](ctx.md): what the functions of a post see
- [Option](option.md): options of a post
- [Example: your own post](examples.md#your-own-post)
