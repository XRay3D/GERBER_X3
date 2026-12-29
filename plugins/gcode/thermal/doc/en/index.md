# Thermal relief
<!-- help-widget: Thermal::Form -->

The **Thermal** operation cuts a ring around a pad and leaves copper bridges in it — a thermal relief. It separates a pad that is flooded with copper or connected to a large copper pour from that copper, so that heat does not escape into the pour during soldering. The bridges keep the electrical connection.

To open the form, use **Toolpaths → Thermal**, the **Thermal** button on the toolbar, or **Ctrl+Shift+T**.

You do not need to select pads on the canvas: the form collects them from the selected file by object type. The fields common to all operations (**Tool**, **Depth**, **Name**, the **Create** and **Close** buttons) are described in [Operations](help:gcode/index.md). The default toolpath name is “Thermal”.

![Thermal relief form](images/gcthermal-form.png)

## Workflow

1. Select a tool and set the **Depth**.
2. Select a file in the **File:** list.
3. In the group of object types, check the objects that need thermal reliefs.
4. Set the number, width and rotation of the bridges: for all pads at once in the **All** row, or by group.
5. Clear the check boxes of the pads that do not need a thermal relief. Right after you select a file, all pads are checked.
6. Click **Create**.

## File
<!-- help-widget: Thermal::Form/cbxFile -->

The **File:** list contains the project files that have objects of the checked types. If there are no such files, the form is disabled.

Changing the file, the object types or the area range rebuilds the table and the preview; this resets the check boxes of the pads.

## Object types
<!-- help-widget: Thermal::Form/groupBox Thermal::Form/dsbxAreaMin Thermal::Form/dsbxAreaMax -->

| Check box | Which objects are used |
|---|---|
| **Aperture** | Aperture flashes, that is, pads. The area is not checked |
| **Path** | Tracks (lines and polylines) with an area in the given range |
| **Cop. Pour** | Copper pours with an area in the given range |

**Area:** **From** … **To** is the area range in mm² (0…1000) for tracks and pours. A change takes effect when you finish typing in the field.

## Pad table
<!-- help-widget: Thermal::Form/treeView -->

| Column | What it sets | Limits |
|---|---|---|
| **Name** | The check box that includes the row in the calculation, and the row name | — |
| **Angle** | Rotation of the first bridge, degrees. 0° points right, along the X axis | 0…360, step 15 |
| **Thickness** | Width of the copper bridge, mm | 0…10, step 0.05 |
| **Count** | Number of bridges; they are spaced at equal angles | 0…16 |

Table rows:

- **All** is the first row. A value entered here is applied to all groups and all pads; its check box selects or clears all pads. The values of the **All** row are remembered between program runs.
- A group contains objects with the same name, for example one Gerber aperture (`D10|C(Ø1.2)`). A group value is applied to all its pads, and the group check box selects or clears them all. If only some of the pads are checked, the group check box is partially checked.
- A pad is a single object inside a group, labeled with its coordinates `{x,y}`. You can set its values separately.

Click a cell once to edit its value. The preview on the canvas changes at once.

Selecting a row selects its pads on the canvas (a group row selects all pads of the group), and the other way round: selecting a pad on the canvas selects it in the table.

## Ring and bridges

The cutter goes around the object at a distance of the cutter radius from its edge, so it removes copper right up to the pad. The radius is taken at the given **Depth**: for a tapered engraver it depends on the depth.

The ring is interrupted where the bridges are. The break in the path is wider than the bridge by the cutter diameter, so the copper bridge that remains is exactly **Thickness** wide.

If **Count** or **Thickness** is 0, there are no bridges: the ring is cut all the way round and separates the pad completely.

## Neighboring copper
<!-- help-widget: Thermal::Form/chbxIgnoreCopper -->

The ring does not cut copper that the pad does not touch: where it comes closer than the cutter radius to other objects of the same file, the path is interrupted. The preview does not show these breaks; they appear only in the finished toolpath.

Gerber objects with clear polarity (`%LPC*%`) do not count as copper: they cut openings in the pour and do not obstruct the ring.

**Ignore Copper** excludes only copper pours (`G36`/`G37` regions) from this check, so that the ring cuts through the pour around the pad. Tracks and other pads remain obstacles. DXF has no polarity, so with this check box selected neighboring copper is not checked at all.

## Pads on the canvas

While the form is open, the pads of the selected file are shown on the canvas. Checked pads are red, with the future cutter path drawn around them, including the breaks for the bridges. Unchecked pads are gray and have no path.

- Double-click a pad to include it in the calculation or exclude it.
- The context menu of a pad has **Exclude from the calculation** or **Include in the calculation**. It applies to this pad and to all selected ones.

![Pads on the canvas](images/gcthermal-scene.png)

## Result

You get one toolpath for all checked pads. The rings are milled like a profile, in depth passes set by the **Pass (Ap)** of the tool (see [Profile](help:gcprofile/index.md)). The rings are visited in nearest-neighbor order. The form has no choice of milling direction.

When you edit an existing toolpath, the form restores the tool, the file and the **Ignore Copper** check box. The check boxes of the pads are not restored: all pads are checked again.

## From the command line

The `thermal` command builds the thermal relief for the pads of a Gerber file. Nothing has to be selected, the file is named in `file`:

```
GGEasy --batch board-F_Cu.gbr \
  -c "thermal file=board-F_Cu.gbr tool='V 60' depth=copper count=4 thickness=0.5" \
  -c "save-gcode out"
```

Which pads are taken is set by `aperture`, `path`, `pour`, the area limits `area-min` and `area-max` and the aperture names `names`; the spokes — by `count`, `thickness`, `angle`; `ignore-copper` — do not keep away from the other copper. A single pad can be adjusted only in the window.

`GGEasy --help thermal` prints the full list of parameters with the allowed values. How commands are written and how they end is described in [Command line](help:ggeasy/cli.md#script-commands).
