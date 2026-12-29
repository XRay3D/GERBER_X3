# Postprocessors

A postprocessor (post) describes the G-code dialect of a particular CNC controller: how words are written, how arcs are expressed, what goes into the header and footer of the program, and which commands turn on the spindle or the laser. The post does not decide what to cut and in what order: that is the job of the operation. The post only chooses the words.

You choose the post in **Service → Settings**, the **G-Code** tab → **Common Settings**, the **Postprocessor (CNC controller dialect):** list. The description of the post and the file extension are shown below the list. The selected post applies to all toolpaths in the project: their G-code text uses it the next time it is rebuilt, for example when you save it to a file.

![List of postprocessors in the settings](images/gcode-post.png)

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

> The Fanuc, Haas, Sinumerik and Heidenhain ISO posts are reasonable templates, not tested posts. Check the header and footer against your machine before you run a program.

## What GGEasy writes itself

Whatever the post, GGEasy always writes:

- a rise to **Safe Z** right after the header;
- all moves along the toolpath;
- for milling, a rise to **Safe Z** before the footer; for a laser, switching the beam off and moving to the **Home** point.

The heights are set in the [G-code properties](properties.md#g0-properties).

Arcs that the operation script writes itself (the turns of a [thread](help:gcthread/index.md)) also follow the post: with I and J, with R, or as chords. For a thread with R or chords, one turn takes several lines, and the descent is spread evenly over them.

## Where the posts are

The posts are the files `scripts/posts/<name>.js` in the program folder; on macOS they are [in the settings folder](help:ggeasy/macos.md#differences-from-windows-and-linux). The settings store the file name without `.js`, and the list shows the name from inside the file. The **Open scripts folder** button in the settings opens the folder.

The list is rebuilt each time you open the settings window, so to add a post, just put a file in the folder. **Generic ISO** is always first.

The built-in posts are unpacked into the folder when GGEasy starts, if they are not there yet. A new version of GGEasy updates them too, but only the files you have not changed: your edits are not lost. To restore an original post, delete the file and restart GGEasy.

GGEasy reads a post file again if it has changed on disk: your edits take effect the next time the G-code text is rebuilt, without a restart.

## Your own postprocessor

The easiest way is to copy a similar post under a new name and edit it. The file declares a global object `post`:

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
};
```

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
| `header`, `footer` | Header and footer of the program |
| `spindleOn`, `spindleOff` | Spindle on and off |
| `laserOn`, `laserOff` | Laser on and off; `dynamic` means dynamic power |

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

| Field | What it is |
|---|---|
| `laser` | The program is for a laser |
| `name` | Name of the G-code file |
| `programName` | Name of the program |
| `spindleSpeed` | Spindle speed (for a laser, the power) |
| `feedRate`, `plungeRate` | Feed rate and plunge rate |
| `tool` | Tool parameters |
| `properties` | [G-code properties](properties.md): safe heights, work area, layout, markers, etc. |

## Errors in a post

If the post failed to load (a syntax error, no `post` object), GGEasy uses the built-in Generic ISO defaults. If one of the functions of the post failed, its lines are missing from the program.

In both cases the first line of the program is the comment `ERROR: post-processor …` with the file name and line number, and you cannot save such a program to a file: the message “Error in the post-processor script:” appears. Correct the post, and GGEasy will read it again by itself.
