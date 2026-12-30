# Postprocessors

A postprocessor (post) describes the G-code dialect of a particular CNC controller: how words are written, how arcs are expressed, what goes into the header and footer of the program, and which commands turn on the spindle or the laser. The post does not decide what to cut and in what order: that is the job of the operation. The post only chooses the words.

You choose the post in **Service → Settings**, the **G-Code** tab → **Common Settings**, the **Postprocessor (CNC controller dialect):** list. The description of the post and the file extension are shown below the list. The selected post applies to all toolpaths in the project: after **OK** their G-code text is built again.

![List of postprocessors in the settings](images/gcode-post.png)

## Postprocessor options
<!-- help-widget: SettingsDialog/grbxPostOptions -->

A post can have its own options — things that depend on the machine, not on the controller: whether there is coolant, whether the spindle needs a pause to start, whether drilling is written with cycles. They are shown in the **Postprocessor options** group below the description of the post. A post without options has no such group.

The options form a tree with two columns, **Option** and **Value**. Its rows and groups are up to the post: the program builds the tree from the description the post gives.

- A click on a row opens the value field: a number, a list of choices or several lines of text. A number and a text are accepted with **Enter** or **Tab** and when you go to another row, a choice from the list — at once.
- A checkbox is toggled by a click on it or on its label.
- A value that differs from the default of the post is shown in bold.
- The tooltip of a row shows the explanation, if the post gives one, and the name of the option. The value comes to the post and is written in the `post` command under this name.

Each post has its own values, and they are remembered with the other settings. After **OK** the G-code text of all toolpaths is built again.

Of the built-in posts, [grblHAL](#grblhal) has options. You can give options to [your own post](#options-of-your-own-post) too. In a [command line script](help:ggeasy/cli.md#script-commands) the post and its options are set by the `post` command.

## Built-in posts

| In the list | CNC controller | Extension | Comments | Arcs | Line numbers |
|---|---|---|---|---|---|
| Generic ISO | Plain ISO G-code, the default | `tap` | `;` | I/J | — |
| grbl 1.1 | grbl 1.1 (Arduino, CNC and laser) | `nc` | `;` | I/J | — |
| grblHAL | grblHAL (32-bit grbl) | `nc` | `;` | I/J | — |
| FluidNC | FluidNC (ESP32, grbl-compatible) | `nc` | `;` | I/J | — |
| LinuxCNC | LinuxCNC (RS274NGC) | `ngc` | `( )` | I/J | — |
| Mach3 | Mach3 | `tap` | `( )` | I/J | N10, N20… |
| Mach4 | Mach4 | `tap` | `( )` | I/J | N10, N20… |
| UCCNC | UCCNC (UC100/UC300/UC400) | `tap` | `( )` | I/J | N10, N20… |
| PlanetCNC | PlanetCNC TNG | `nc` | `( )` | I/J | — |
| Smoothieware | Smoothieboard | `gcode` | `;` | I/J | — |
| RepRapFirmware (Duet) | RepRapFirmware 3 | `gcode` | `;` | I/J | — |
| Marlin (3D printer) | Marlin | `gcode` | `;` | I/J | — |
| Klipper (3D printer) | Klipper | `gcode` | `;` | G1 chords | — |
| Fanuc | Fanuc 0i/30i and compatibles | `nc` | `( )` | I/J | N10, N20… |
| Haas | Haas NGC | `nc` | `( )` | I/J | N10, N20… |
| Siemens Sinumerik | Sinumerik 802D/828D/840D | `mpf` | `;` | I/J | N10, N20… |
| Heidenhain ISO | Heidenhain TNC in ISO mode | `i` | `;` | R | N10, N20… |

For details, see the description of the post below the list. For example:

- **Marlin**: G2/G3 arcs need ARC_SUPPORT (on by default); the laser power S is 0–255 by default, so set the spindle speed of the tool to match.
- **Klipper**: arcs are written as chords, because G2/G3 need `[gcode_arcs]` in `printer.cfg`; the M3/M4/M5 commands have to be defined as macros in `printer.cfg`.
- **grbl 1.1**: M3 is constant laser power, M4 is dynamic, S is the power (`$30` sets the maximum).
- **grblHAL**: drilling cycles, turns of a helix in one line, coolant and the rest by options, see [below](#grblhal).

> The Fanuc, Haas, Sinumerik and Heidenhain ISO posts are reasonable templates, not tested posts. Check the header and footer against your machine before you run a program.

## grblHAL

The grblHAL post uses what grbl 1.1 does not have. Its header starts by resetting the modes that the previous program or commands from the console could have left: `G40 G49 G80 G91.1` — no cutter radius and tool length compensation, no cycle, I and J relative to the start of the arc.

| Option | Default | What it does |
|---|---|---|
| **Controller features** | | |
| **Drilling cycles G81, G73** | on | [Drilling](help:gcdrill/index.md) is written with cycles: a hole in one pass — `G81`, several passes with a short retract — `G73`. The first hole is a line with all the words of the cycle, each next one is only `X Y`, and `G80` ends the cycle |
| **Turns of a helix in one line** | on | A turn of a spiral plunge is one `G2`/`G3` line, and several turns of a [thread](help:gcthread/index.md) are one line with the `P` word, the number of turns |
| **Spindle** | | |
| **Rotation** | `M3` | `M3` or `M4` |
| **Pause for the start, s** | 0 | `G4 P…` after the spindle is turned on, up to 60 s |
| **Coolant and air assist** | | |
| **Coolant (mill)** | no | `M7`, `M8` or both after the spindle is turned on, and `M9` in the footer |
| **Air assist (laser)** | no | `M7` or `M8` in the header of a laser program, and `M9` in the footer |
| **Program** | | |
| **Work offset** | no | `G54`…`G59.3` in the header |
| **Tool change T… M6** | off | `T<number> M6` in the header of a milling program; the number is taken from the tool database. Tool change has to be set up in the controller itself |
| **Parking at the end** | no | `G28` or `G30`: first up along Z, then along X and Y |
| **Lines at the start**, **Lines at the end** | empty | Your own lines: in the header before the spindle is turned on, and in the footer before `M2` |

What you should know about the cycles and the turns:

- A cycle is written with the `G98` return: between the holes the drill moves at **Clearance Z**, as it does without cycles. The rapid approach goes down to **Plunge Z** (the `R` word).
- In `G73` grblHAL sets the retract height itself, with the `$28` setting, usually 0.1 mm.
- If the full retract of the drill between passes is chosen in the [drilling](help:gcdrill/index.md) settings, no cycle is used: the holes are written with ordinary `G0` and `G1`. The `G83` cycle does not suit here — after each retract grblHAL returns the drill into the hole at the working feed, not rapidly.
- A line with `P` is written only when there is no [skew correction](settings.md#machine-axes-skew): with the correction a turn is not a circle.
- The [G-code viewer](viewer3d.md) understands both the cycles and `P`.

The post does not use the other things grblHAL can do:

| grblHAL feature | Why it is not used |
|---|---|
| Splines `G5`, `G5.1` | The toolpaths consist of lines and arcs, and `G1`–`G3` render them exactly. About the skew, see below |
| Cycles `G82`, `G85`, `G86`, `G89`, the `G99` return | The operations set no dwell at the bottom and no boring |
| `G33`, `G76`, `G95`, `G96`/`G97`, `G7`/`G8` | Lathe modes: threading with a cutter, feed per revolution, constant surface speed. GGEasy cuts a thread with a thread mill along a helix |
| Probe `G38.x`, tool length `G43`, `G43.1` | Measuring is the job of the operator and of the machine control program, not of a finished G-code program |
| Scaling `G50`/`G51`, feed `G93`, offsets `G92` and `G10` | The coordinates and the feeds in the program are already final |
| Macros `G65`, outputs `M62`–`M68` | Write your own commands into **Lines at the start** and **Lines at the end** |

### Axes skew with arcs, not splines

With the [skew correction](settings.md#machine-axes-skew) a circle becomes slightly elongated, and one arc cannot describe it. The `G5` spline does not help here: in grblHAL it works only in the XY plane and allows no motion along Z, so neither a spiral plunge nor the turns of a thread can be written with it. So an elongated arc is written as several `G2`/`G3` arcs with a deviation of at most 0.005 mm — the same way for every post. grblHAL has no skew correction of its own.

## What GGEasy writes itself

Whatever the post, GGEasy always writes:

- a rise to **Safe Z** right after the header;
- all moves along the toolpath;
- for milling, a rise to **Safe Z** before the footer; for a laser, switching the beam off and moving to the **Home** point.

The heights are set in the [G-code properties](properties.md#g0-properties).

Arcs that the operation script writes itself (the turns of a [thread](help:gcthread/index.md)) also follow the post: with I and J, with R, or as chords. For a thread with R or chords, one turn takes several lines, and the descent is spread evenly over them.

## Where the posts are

The posts are the files `posts/<name>.js` in the [scripts folder](scripts.md#where-they-are). The settings store the file name without `.js`, and the list shows the name from inside the file. The **Open scripts folder** button in the settings opens the folder.

The list is rebuilt each time you open the settings window, so to add a post, just put a file in the folder. **Generic ISO** is always first.

GGEasy updates the built-in posts [by the same rules](scripts.md#where-they-are) as the scripts: your edits are not lost. The [script editor](editor.md) restores an original post.

GGEasy reads a post file again if it has changed on disk: your edits take effect the next time the G-code text is rebuilt, without a restart.

## Your own postprocessor

The easiest way is to copy a similar post under a new name and edit it: the [script editor](editor.md) does this. The file declares a global object `post`:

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

<!-- script-api: Post -->
| Field | What it sets |
|---|---|
| `name` | Name in the list. If missing, the file name is shown |
| `description` | Description below the list |
| `extension` | Extension of the G-code file |
| `comment` | Comment style: `;` or `()` |
| `arcs` | Arcs: `"ij"` — `G2/G3 X Y I J`, I and J are relative to the start of the arc, a full circle is one block; `"r"` — `G2/G3 X Y R`, arcs of 180° or more are split in two; `"linear"` — each arc is replaced with G1 chords |
| `arcTolerance` | Maximum deviation of a chord from the arc for `"linear"`, mm |
| `format` | Block format, see below. Separate for milling and laser; without `laser`, the milling format is used |
| `lineNumbers` | Block numbering: `false` or `{ start: 10, step: 10 }` |
| `header` | Header of the program |
| `footer` | Footer of the program |
| `spindleOn` | Spindle on |
| `spindleOff` | Spindle off |
| `laserOn` | Laser on; the second parameter of the function, `dynamic`, means dynamic power |
| `laserOff` | Laser off |
| `options` | [Options of the post](#options-of-your-own-post). Without it there is no group in the settings |
| `helix` | How much of a [helix](#helix-and-drilling-cycles) the controller takes in one command: `"half"`, `"turn"`, `"turns"`. Without it, half a turn |
| `drill` | [Drilling cycles](#helix-and-drilling-cycles): the function returns the lines of the cycle. Without it, holes are written as ordinary blocks |

The text fields (`header`, `footer` and the spindle and laser codes) are a string, an array of strings, or a function that returns a string or an array. If empty, nothing is written.

### Block format

A string of the letters G X Y Z I J R S F, each with a sign:

- `?` — write the word only if the value has changed. The exception is a full circle: X and Y are always written in its block, otherwise GRBL stops with error 26;
- `+` — always write;
- a space after the word — there will be a space after it in the G-code too;
- the letter is not in the string — the word is never written.

`linear` is for G0/G1 blocks, `arc` is for G2/G3.

N numbers are added to all blocks except comments, lines with `%` and lines that already have N or O.

### What the functions receive

The functions receive the `ctx` object:

<!-- script-api: Ctx -->
| Field | What it is |
|---|---|
| `laser` | The program is for a laser |
| `name` | Name of the G-code file |
| `programName` | Name of the program |
| `spindleSpeed` | Spindle speed (for a laser, the power) |
| `feedRate` | Feed rate, mm/min |
| `plungeRate` | Plunge rate, mm/min |
| `tool` | [Tool parameters](scripts.md#tool) |
| `properties` | [G-code properties](scripts.md#project-properties): safe heights, work area, layout, markers, etc. |
| `options` | Values of the [options of the post](#options-of-your-own-post) by their names |

### Options of your own post

The `options` field is the list of the options the post shows in the settings. The tree of options is built from this list: the program itself has no row that belongs to a particular post. The functions receive the values in `ctx.options`:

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

<!-- script-api: Option -->
| Field of an option | What it sets |
|---|---|
| `name` | Name: the value is kept under it in `ctx.options` and in the settings. In a script it is written with hyphens: `spindlePause` — `spindle-pause` |
| `type` | `"bool"` — a checkbox, `"number"` — a number, `"choice"` — a list, `"text"` — several lines of text. Without it, `"bool"` |
| `default` | Default value. Without it: off, `min`, the first choice, empty |
| `values` | Choices for `"choice"`. The `"off"` choice is shown in the list as “no” |
| `min` | Lower limit for `"number"`. Without it, 0 |
| `max` | Upper limit for `"number"`. Without it, 1 000 000 |
| `step` | Step of the field for `"number"`. Without it, 1 |
| `decimals` | Number of decimal places for `"number"`. Without it, 3 |
| `label` | Label: a string, or labels by language `{ en: "…", ru: "…" }`. Without it, the name of the option |
| `tip` | Explanation for the tooltip: a string or `{ en: "…", ru: "…" }` |
| `group` | This is not an option but a group: here is its title, a string or labels by language |
| `options` | The options and nested groups of this group |

An item of the list with a `group` field is a group: `group` sets its title (a string or labels by language), and its own `options` field lists the options and nested groups. Groups can be nested to any depth; a group without options is not shown, and neighbouring groups with the same title merge into one. A group is only the layout of the window: a value comes as `ctx.options.<name>` whatever group the option is in, so the names must not repeat across the groups either. The options can be moved to another group — the saved values stay with them.

An option described incorrectly (no name, a name already taken, unknown type, a list without choices) is skipped, and a warning is written to the log. Only the values that differ from the defaults are kept in the settings: if a new version of the post changes a default, it changes for everyone who has not chosen their own.

### Helix and drilling cycles

`helix` tells how much of a helix the controller takes in one `G2`/`G3` command. It is a string, or a function of `ctx` that returns it:

| Value | What is written |
|---|---|
| `"half"` | A turn of a spiral plunge is two halves. This is the default: any controller accepts a helix in this form |
| `"turn"` | A turn is one line |
| `"turns"` | A turn is one line, and several turns of a [thread](help:gcthread/index.md) are one line with the `P` word, the number of turns. Only with `"ij"` arcs and without the skew correction |

`drill(ctx, holes)` writes [drilling](help:gcdrill/index.md) with the cycles of the machine. GGEasy itself brings the drill to the first hole and lowers it to **Clearance Z**, and the function returns the lines of the cycle. `holes` holds numbers ready to be written:

<!-- script-api: Holes -->
| Field | What it is |
|---|---|
| `points` | The holes in order: `{ x, y }`, with the skew correction already applied |
| `depths` | Z of the passes, the last one is the bottom |
| `retract` | **Plunge Z** — the drill goes rapidly down to it (the `R` word) |
| `peck` | Step of a pass (the `Q` word) |
| `feed` | Feed rate |
| `fullRetract` | Between the passes the drill has to leave the hole completely |

If the function returns `null` or an empty list, these holes are written with ordinary `G0` and `G1`. This is how a post declines a case its cycles do not cover. See `grblhal.js` for an example.

## Errors in a post

If the post failed to load (a syntax error, no `post` object), GGEasy uses the built-in Generic ISO defaults. If one of the functions of the post failed, its lines are missing from the program.

In both cases the first line of the program is the comment `ERROR: post-processor …` with the file name and line number, and you cannot save such a program to a file: the message “Error in the post-processor script:” appears. Correct the post, and GGEasy will read it again by itself.
