# Postprocessor

A postprocessor (post) describes a G-code dialect: how words and arcs are written, what is in the header and the footer, which commands switch the spindle or the laser on. What to cut and in what order is not its business but that of the [generation script](generate.md). How to choose a ready post and its options is on the [Postprocessors](help:gcode/posts.md) page.

## Structure of a post

The easiest way is to copy a similar post under a new name and edit it: the [script editor](editor.md) does this. The file declares the global object [`post`](post.md):

```js
var post = {
    name: "grbl 1.1",                  // name in the list
    description: "…",                  // description below the list
    extension: "nc",                   // file extension, without the dot
    comment: ";",                      // ";" or "()"
    arcs: "ij",                        // "ij" | "r" | "linear"
    arcTolerance: 0.01,                // chord deviation for "linear", mm

    format: {
        milling: { linear: "G?X?Y?Z?F?S?", arc: "G?X?Y?I+J+Z?F?S?" },
        laser:   { linear: "G?X?Y?F?S?",   arc: "G?X?Y?I+J+F?S?" },
    },

    lineNumbers: false,                // or { start: 10, step: 10 } -> "N10 …"

    header:     function(ctx) { return ["G21 G17 G90", "M3 S" + ctx.spindleSpeed]; },
    footer:     ["M5", "M30"],
    spindleOn:  function(ctx) { return "M3 S" + ctx.spindleSpeed; },
    spindleOff: "M5",
    laserOn:    function(ctx, dynamic) { return dynamic ? "M4" : "M3"; },
    laserOff:   "M5",

    options:    [ … ],                 // options of the post, see below
    helix:      "half",                // "half" | "turn" | "turns"
    drill:      function(ctx, holes) { … },   // drilling cycles
};
```

A post sees only [`ctx`](ctx.md) — the data of the program and the tool. It does not see the moves: the program writes them itself from the `format` and `arcs` fields. The exception is the function [`drill(ctx, holes)`](post.md#drillctx-holes): it receives the holes and returns the lines of a cycle. There is no `geo` object in a post.

## Options of a post

The `options` field is the list of the options the post shows in the settings. The fields and groups are described on the [Option](option.md) page. The functions receive the values in `ctx.options`:

```js
options: [
    { name: "coolant", type: "choice", values: ["off", "M7", "M8"], default: "off",
      label: { en: "Coolant", ru: "Охлаждение" } },
    { group: { en: "Spindle", ru: "Шпиндель" }, options: [
        { name: "spindlePause", type: "number", min: 0, max: 60, step: 0.5, decimals: 1, default: 0,
          label: { en: "Pause for the start, s", ru: "Пауза на разгон, с" },
          tip: { en: "G4 after the spindle is turned on", ru: "G4 после включения шпинделя" } },
    ] },
],

header: function(ctx) {
    var lines = ["G21 G17 G90", "M3 S" + ctx.spindleSpeed];
    if (ctx.options.spindlePause > 0) lines.push("G4 P" + ctx.options.spindlePause);
    if (ctx.options.coolant !== "off") lines.push(ctx.options.coolant);
    return lines;
},
```

Only the values that differ from the defaults are kept in the settings: if a new version of the post changes a default, it changes for everyone who has not chosen their own.

## Where they are

The files `posts/<name>.js` in the [scripts folder](index.md#where-the-scripts-are). To add a post, just put a file there: the list is rebuilt each time the settings window is opened. The settings store the file name, and the list shows `post.name`.

A changed file is read again the next time the G-code text is rebuilt.

## Errors in a post

If the post failed to load (a syntax error, no `post` object), GGEasy uses the built-in Generic ISO defaults. If one of the functions of the post failed, its lines are missing from the program.

In both cases the first line of the program is the comment `ERROR: post-processor …` with the file name and line number, and you cannot save such a program to a file: the message “Error in the post-processor script:” appears. Correct the post, and GGEasy will read it again by itself.

## See also

- [Post](post.md), [Ctx](ctx.md), [Option](option.md)
- [Example: your own post](examples.md#your-own-post)
