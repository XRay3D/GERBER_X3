# G-code postprocessors

A postprocessor describes the *dialect* of a CNC controller: how words are
written, how arcs are expressed, what the program header/footer and the
spindle/laser codes look like. It does **not** decide what to cut -- that is the
job of the plugin scripts (`scripts/<plugin>.js`) and the C++ core; the post only
supplies the words.

Every `scripts/posts/<id>.js` file defines a global object `post`. The file name
without `.js` is the post id (stored in the settings), `post.name` is what the
combobox in *Settings -> G-Code -> Postprocessor* shows. The list is rebuilt from
the folder each time the settings dialog opens, so dropping a new file in is
enough. `generic.js` is the default.

```js
var post = {
    name: "grbl 1.1",                  // shown in the combobox
    description: "…",                  // shown under the combobox
    extension: "nc",                   // output file extension (without the dot)
    comment: ";",                      // ";" or "()"
    arcs: "ij",                        // "ij" | "r" | "linear"
    arcTolerance: 0.01,                // chord deviation for "linear", mm

    // Word format, one string per line kind: linear (G0/G1) and arc (G2/G3),
    // separately for milling and laser (laser inherits milling when omitted).
    //   ?  write the word only if its value changed (X and Y of a full circle
    //      are always written: GRBL rejects an arc without axis words)
    //   +  always write the word
    //   a space after a word puts a space into the output
    //   a letter that is missing is never written
    // Letters: G X Y Z I J R S F.
    format: {
        milling: { linear: "G?X?Y?Z?F?S?", arc: "G?X?Y?I+J+Z?F?S?" },
        laser:   { linear: "G?X?Y?F?S?",   arc: "G?X?Y?I+J+F?S?" },
    },

    lineNumbers: false,                // or { start: 10, step: 10 } -> "N10 …"

    // Text fields may be a string, an array of strings, or a function(ctx)
    // returning either. Empty -> nothing is written.
    header:     function(ctx) { return ["G21 G17 G90", "M3 S" + ctx.spindleSpeed]; },
    footer:     ["M5", "M30"],
    spindleOn:  function(ctx) { return "M3 S" + ctx.spindleSpeed; },
    spindleOff: "M5",
    laserOn:    function(ctx, dynamic) { return dynamic ? "M4" : "M3"; },
    laserOff:   "M5",

    // Optional, see below.
    options:    [ … ],
    helix:      "half",
    drill:      function(ctx, holes) { … },
};
```

`ctx` is `{laser, name, programName, spindleSpeed, feedRate, plungeRate, tool, properties, options}`;
`tool` is the tool snapshot, `properties` -- the project properties (safeZ,
clearence, plunge, workRect, tailing, home, zero, …), `options` -- the values of
the post options by name.

## Options

`options` lists what the user can set for this post in *Settings -> G-Code ->
Postprocessor options* and with the `post` command of the command line:

```js
options: [
    { name: "coolant", type: "choice", values: ["off", "M7", "M8"], default: "off",
      label: { en: "Coolant", ru: "Охлаждение" } },
    { group: { en: "Spindle", ru: "Шпиндель" }, options: [
        { name: "spindlePause", type: "number", min: 0, max: 60, step: 0.5, decimals: 1, default: 0,
          label: "Pause for the start, s", tip: "G4 after the spindle is turned on" },
    ] },
],
```

The settings show the options as a tree built from this list; the program has
no row of its own for any post. An item with `group` (the title) and its own
`options` is a group, and groups nest to any depth. A group is only the layout:
a value comes as `ctx.options.<name>` whatever group it is in, so a name must
not repeat anywhere in the list.

`type` is `"bool"` (default), `"number"` (`min`, `max`, `step`, `decimals`),
`"choice"` (`values`; `"off"` is shown as "no") or `"text"` (several lines).
`label`, `tip` (the tooltip) and `group` are strings or `{en, ru}`. The values come to the functions as `ctx.options.<name>`; on the
command line the name is written with hyphens (`spindle-pause`). Only the values
that differ from `default` are stored in the settings. An option without a
name, with a name already taken, with an unknown type or a choice without values
is skipped with a warning.

## Helix and drilling cycles

`helix` tells how much of a helix goes into one G2/G3: `"half"` (default) -- a
turn of a spiral plunge is two halves; `"turn"` -- one line per turn; `"turns"`
-- also several turns of a thread in one line with the `P` word (only with
`"ij"` arcs and without the axes skew correction). A string or `function(ctx)`.

`drill(ctx, holes)` writes the holes of a drilling toolpath with the cycles of
the controller. The core moves to the first hole and down to the clearance
height, then appends the returned lines. `holes` is `{points: [{x, y}], depths,
retract, peck, feed, fullRetract}` -- strings ready to be written, the skew
correction already applied; `depths` are the Z of the passes (the last one is
the bottom), `retract` is the plunge height (the R word), `peck` the step of a
pass (Q). Return `null` to decline a case: the holes are then written with
plain G0/G1. See `grblhal.js`.

What the core always writes itself, regardless of the post: the rapid to the
safe height right after the header, the coordinate moves of the tool path, and
the rapid to the safe height (milling) or laser-off + rapid home (laser) right
before the footer.

Arcs: `"ij"` writes `G2/G3 X Y I J` (I/J relative to the arc start, a full
circle as one block); `"r"` writes `G2/G3 X Y R` (arcs of 180° and more are
split in two); `"linear"` replaces every arc with G1 chords within
`arcTolerance`.

Arcs that a script writes itself through `file.formatted([...])` (the helices of
`threading.js`) follow the same setting: written with `I J` or `R`, they are
converted when the post asks for something else.

Industrial controller posts (Fanuc, Haas, Sinumerik, Heidenhain ISO) are
reasonable templates, not certified posts -- check the header/footer against
your machine before running.
