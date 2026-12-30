# Thread
<!-- help-widget: Threading::Form -->

The **Thread** operation mills threads with a thread mill along a helix: internal threads in holes and external threads on rods. The holes are taken from a file in the same way as in [Drilling](help:gcdrill/index.md): the program collects them in a table, and you assign thread mills to the rows.

To open the form, use **Toolpaths → Thread**, the **Thread** button on the toolbar or **Ctrl+Shift+H**.

The fields common to all operations (**Depth**, the **Create** and **Close** buttons) are described in the [Operations](help:gcode/index.md) section. Here **Depth** is how far down the thread goes, see [Depth](#depth).

![The thread form](images/gcthread-form.png)

## How to use it

1. Add a thread mill (type **Thread Mill**) to the tool database: the cutter diameter, **M** (the nominal thread diameter), **Thread Pitch** and **Feed per Tooth (Fz)**. See [Tool database](help:tooldatabase/index.md).
2. Choose the file with the holes in the **File:** list.
3. Check the tools and the **Ø hole** column in the table.
4. Choose the thread: right-hand or left-hand, internal or external, and where to start.
5. Set **Depth** and press **Create**.

## File and table
<!-- help-widget: Threading::Form/cbxFile Threading::Form/toolTable -->

The **File:** list, the row check boxes, the context menus of the table, the **Zoom To Selected** check box and the holes on the canvas work in the same way as in drilling, see [Drilling](help:gcdrill/index.md#hole-table). The differences are:

- one row holds all the holes with the same name (an Excellon tool or a Gerber aperture) and depth; slots and holes are not separated;
- threads the program found in a [STEP model](help:file_step/index.md#threads) come first and are labelled with the nominal diameter and the pitch: “M5×0.8”;
- only a thread mill can be assigned: the tool database opens with a filter for this type;
- the menu items are called **Select Tool**, **Remove Tool**, **Choose a Tool for everyone** and **Remove Tool for everyone**; **Select Tool** assigns the mill to all selected rows.

| Column | What it sets | Units and limits |
|---|---|---|
| **Hole** | The calculation check box, the icon and the hole diameter. The hole diameter is taken as the nominal thread diameter, except in the “M5×0.8” rows: their nominal diameter is known, and the file has the hole drilled for the thread | — |
| **Tool** | The thread mill for the row. Red means that its pitch differs from that of the thread in the file | — |
| **Correction** | A correction to the thread diameter: “+” makes the thread wider, “−” narrower. Inside it is added to the nominal diameter, outside to **Ø root** | mm, −1…+1, step 0.01 |
| **Ø hole** / **Ø root** | Inside: the diameter of the pre-drilled hole. Outside: the diameter the rod is cut down to | mm, 0…100 |

This column is filled in by itself when you assign a mill and when you change the **Side**; a value you corrected by hand stays:

- **Inside** — the nominal diameter minus 1.0825 × the thread pitch, which is the minor diameter of a metric thread; in the “M5×0.8” rows, the diameter of the hole in the file;
- **Outside** — the nominal diameter minus 1.299 × the thread pitch: at this depth a tooth with a flat of 1/8 of the pitch, the same as an internal thread needs, gives the right pitch diameter. This size leaves no clearance for the nut; set the clearance with **Correction**, for example −0.05.

To edit **Correction** or the diameter, double-click the cell or press F2.

Slots cannot be threaded: they are skipped in the calculation.

## Pick up tools
<!-- help-widget: Threading::Form/pbPickUpTools -->

**Pick Up Tools** assigns to each row without a tool a thread mill whose **M** matches the hole diameter (to within 0.001 mm). The same happens automatically when you choose a file.

If the file has “M5×0.8” threads, mills are picked only for them: by **M** and by the pitch, the longest one of those that fit. The other holes of such a file stay without a tool.

## Depth

**Depth** is measured from the surface. Besides the usual [ways to set it](help:gcode/form.md#depth) there is **A** — auto: each row has its own depth.

| Row | Depth with **A** |
|---|---|
| A thread from the model, “M5×0.8” | To the end of the thread in the model |
| A hole whose depth the file knows | To the bottom of the hole |
| The rest | The board thickness from the [G-code properties](help:gcode/properties.md) |

Each depth gives a toolpath of its own; if there are several depths, the depth goes into the name.

If an “M5×0.8” thread is longer than the **Length** of the mill, the program warns you after the calculation: the shank would run into the wall. Take a longer mill or set a smaller depth.

## Thread type
<!-- help-widget: Threading::Form/groupBox_3 Threading::Form/groupBox_4 -->

| Group | Option | Meaning |
|---|---|---|
| **Type** | **Right** | Right-hand thread |
| | **Left** | Left-hand thread |
| **Align** | **Inside** | Internal thread in a hole |
| | **Outside** | External thread on a rod whose diameter equals the hole diameter from the file |

For an external thread, the **Ø hole** column is called **Ø root**.

## Where to start
<!-- help-widget: Threading::Form/groupBox_2 -->

**Start from**:

- **Top**: the cutter enters at the surface and goes down along the helix;
- **Bottom**: the cutter goes down to full depth first and then goes up along the helix.

The program chooses the direction of the arcs (G2 or G3) from this setting and the thread type: a right-hand thread goes counterclockwise on the way up and clockwise on the way down; a left-hand thread is the opposite.

Climb milling comes out with **Bottom** for a right-hand internal thread and with **Top** for a right-hand external one; a left-hand thread is the opposite. The form shows what the current choice gives under the switches: **Milling: climb** or **Milling: conventional**. Climb milling leaves a cleaner surface.

## Options
<!-- help-widget: Threading::Form/groupBox_5 -->

**Options**:

| Field | What it does |
|---|---|
| **Circle at bottom** | Adds a full circle without a rise at the bottom of the thread: before the helix when starting from the bottom, after it when starting from the top |
| **Chamfer** | Cuts a chamfer with the same mill after the thread: circular passes at a depth of 0.45 of the thread pitch |
| **Starts (N):** | The number of thread starts, 1…10. The starts are spaced at equal angles, and the lead of the helix is the pitch × the number of starts |

## How the toolpath is built

The thread is cut in several radial passes: from **Ø hole** to the nominal diameter for an internal thread, and from the nominal diameter to **Ø root** for an external one. The number of passes is half the difference between the diameters divided by **Feed per Tooth (Fz)** of the mill and rounded up; if Fz is not set, a step of 0.1 mm is used.

On every pass and for every start, the cutter does the following:

- **Inside**: moves to the axis of the hole, goes down to **Plunge Z** and then to the starting depth, approaches the wall (the last part at 1/10 of the feed rate) and cuts the helix; after each start it returns to the axis;
- **Outside**: rises to **Clearance Z**, approaches from outside until 1 mm remains between the cutter and the rod (or in the middle between the rods if the next rod is closer), goes down to the starting depth, cuts into the rod at 1/10 of the feed rate and cuts the helix; after each start it moves back outward.

The number of turns is the thread length divided by the lead of the helix and rounded up. The pitch is always exact: if the length is not a multiple of the lead, the rest of the turn passes through the air above the surface, and the bottom of the thread stays at the depth you set. With the [grblHAL postprocessor](help:gcode/posts.md#grblhal) all the turns of one start are written as one `G2`/`G3` line with the `P` word.

If the mill does not fit, a line with the reason stands in place of the G-code text (see [Errors](help:scripting/generate.md#errors)):

- internal thread — the mill is larger than **Ø hole**: the cutter goes down along the axis of the hole;
- external thread — the gap between neighbouring rods is smaller than the mill diameter.

Each mill gives one toolpath, or one for each depth with **A**. The program name is taken from the **Name** field (“Internal Thread” or “External Thread”, depending on **Align**), and the name of the mill and the numbers of the table rows are added to it. If you press **Create** again without closing the form, the toolpath for the same file and the same mill is replaced, not added once more. When you edit an existing toolpath, the new one takes its place and is not added next to it.

When you edit an existing toolpath, the form restores **Type**, **Start from**, **Align** and **Options**. You have to choose the file and the table rows again.

## From the command line

The `threading` command builds threads in the holes of a file. Nothing has to be selected, the file is named in `file`:

```
GGEasy --batch board.drl \
  -c "threading file=board.drl depth=4 holes=3 tool.3='thread M3'" \
  -c "save-gcode out post=grblhal"
```

- A thread from a STEP model is named by its nominal diameter: `holes=M5` or, with the pitch, `holes=M5x0.8`. The hole diameter, the mill and, with `depth=auto`, the depth are found automatically:

```
GGEasy --batch plate.stp -c "threading holes=M5 depth=auto start=bottom" -c "save-gcode out"
```

- In other files the diameter of a hole is the nominal diameter of the thread: `holes=3`. Without `holes` all the holes that have a mill are cut.
- Without `tool` the mill is picked automatically by its **M**, and for a thread from a model also by the pitch; `tool.3=` or `tool.M5=` assigns a mill to one diameter, `tool=` — to all of them. A mill with a different pitch is an error for a thread from a model.
- `hole` is the diameter of the drilled hole, or the root diameter with `side=outside`; `correction` is the correction of the thread diameter. If the hole is named by its diameter and `hole` is given, the thread from the model is ignored: the nominal diameter is that of the hole plus `correction`.
- The kind of the thread: `side`, `hand`, `start`, `starts`, `circle`, `chamfer` — like the checkboxes and the switches of the form.

`GGEasy --help threading` prints the full list of parameters with the allowed values. How commands are written and how they end is described in [Command line](help:ggeasy/cli.md#script-commands).
