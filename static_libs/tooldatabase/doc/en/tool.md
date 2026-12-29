# Tool parameters
<!-- help-widget: ToolEditForm -->

The form on the right of the **Tool Database** window shows the parameters of the selected tool. The set of fields depends on the tool type. For a group, only **Name** and **Note** are shown.

Press **Apply** (or `Enter`) to apply the changes. If any visible field is zero, it blinks and the changes are not applied. For a laser, the angle may be zero, but the width and height of the spot must be less than 1 mm.

![Parameter form of an end mill](images/tooldatabase-form-endmill.png)

## Tool info
<!-- help-widget: ToolEditForm/grbxToolInfo -->

| Field | What it sets |
|---|---|
| Name | The name of the tool. The check box next to it turns on the **automatic name** (see below) |
| Tool Type | The type of the tool, see [Tool types](#tool-types) |
| Note | Any text: brand, manufacturer, which machine it is for. It is shown in the **Note** column of the tree and in the tooltip of the tool in an operation form |

**Automatic name.** While the check box next to **Name** is on, the program makes the name from the type and dimensions: “End Mill (Ø1 mm)”, “Drill (Ø0.8 mm)”, “Engrave (30° 0.1 mm tip)”, “Laser (Ø0.1 mm)” or “Laser (0.1×0.3 mm 30°)”, “Thread (Ø3 mm)”. The check box is cleared as soon as you start typing a name yourself.

## Tool types

| Type | Used for | Fields |
|---|---|---|
| End Mill | contours, pockets, slots | Diameter, Length, Depth (Ap), Stepover (Ae), Feed per Tooth, Vc and number of flutes, Spindle Speed, Feed Rate, Plunge Rate |
| Drill | drilling | Diameter, Angle, Length, Pass (Ap), Feed per Tooth, Vc and number of flutes, Spindle Speed, Plunge Rate |
| Engraver | V-shaped cutter: isolating tracks | Diameter, Angle, Major diameter, Depth (Ap), Stepover (Ae), Feed per Tooth, Vc and number of flutes, Spindle Speed, Feed Rate, Plunge Rate |
| Thread Mill | thread milling, see [Thread](help:gcthread/index.md) | Diameter, M, Length, Thread Pitch, Stepover (Ae), Feed per Tooth, Vc and number of flutes, Spindle Speed, Feed Rate, Plunge Rate |
| Laser | burning and photoresist exposure, see [Laser spot](#laser-spot) | Width, Height, Angle, Stepover (Ae), Spindle Speed, Feed Rate |

When you change the type, the fields that the new type also has keep their values. The values of the hidden fields are remembered and come back if you return to the previous type.

## Geometry
<!-- help-widget: ToolEditForm/grbxGeometry -->

| Field | What it sets | Units and limits |
|---|---|---|
| Units | The units of the **Feed Rate** and **Plunge Rate** fields: mm/sec, mm/min, cm/min, m/min. The choice is remembered | — |
| Diameter | The diameter of the tool. For an engraver, the diameter of the tip (the flat at the point of the cone) | mm, up to 100 |
| Angle | For a drill, the point angle, 120° by default; for an engraver, the full angle of the cone, 90° by default | °, up to 180 |
| M | For a thread mill, the nominal thread size it is made for (3 for M3). The [Thread](help:gcthread/index.md) operation uses it to match the mill to a hole | mm, up to 100 |
| Width, Height, Angle | For a laser only: the size of the spot and its rotation on the machine, see [below](#laser-spot) | mm, less than 1; °, from 0 to 180 |
| Major diameter | Engraver only: the diameter of the cone at its widest — usually the shank, 3.175 mm by default. Together with the tip diameter and the angle it gives the length of the cutting edge: (major diameter − tip diameter) / (2·tan(angle/2)). The length then serves as it does for the other cutters | mm, up to 100 |
| Length: | For a cutter, the length of the cutting edge. The [finishing pass](help:gcode/form.md#finishing-pass) uses it to decide how many laps the wall needs: replace the default value of 1 mm with the real one. It is passed to the G-code scripts and to the postprocessor | mm |

![An engraver in the tool editor](images/tooldatabase-form-engraver.png)

**The cutting width of an engraver** grows with depth: at depth *h* it is the tip diameter plus 2·*h*·tan(angle/2). Operations use it to work out how much the engraver removes at the given depth.

## Laser spot
<!-- help-widget: ToolEditForm/dsbxSpotHeight ToolEditForm/lblSpotHeight ToolEditForm/dsbxSpotAngle ToolEditForm/lblSpotAngle -->

The spot of many laser modules is not round but elongated: a rectangle or an oval. On small shapes this is noticeable: if such a spot is treated as a circle, the edge of the photoresist exposure goes beyond the contour. This is why a laser has three dimensions:

| Field | What it sets |
|---|---|
| Width | The size of the spot along X when the angle is 0° |
| Height | The size of the spot along Y when the angle is 0° |
| Angle | The rotation of the spot on the machine, counterclockwise, from 0 to 180° |

![Parameter form of a laser with an elongated spot](images/tooldatabase-form-laser.png)

**Round spot**: the height equals the width. While they are equal, the height follows the width, so for a round laser you only need to set the width. The angle has no effect in this case.

**How to find the size and the angle.** Turn the beam on for a short time while the head stands still, so that it leaves a mark on the material. Measure the long and the short side of the mark, and the angle between the X axis of the machine and the side you entered in **Width**. Make the mark with the same focus and power that you use for the job.

**What changes in the program.** The toolpath is the path of the center of the spot. Profile, pockets, raster, HLDI, crosshatch and thermal relief move it away from the contour so that the elongated spot, at the given angle, touches the contour and does not go beyond it. The offset is therefore larger along the long side of the spot than across it. A profile set to **On** and Voronoi follow the lines themselves, so the shape of the spot does not change them.

- Set the angle as you see the spot on the machine. For the bottom side of the board, the program itself takes into account that the toolpath is mirrored.
- The spot is treated as a strip with rounded ends. The sharp corners of a rectangular spot can go beyond the contour by no more than 0.2 of the shorter side.
- The beam does not enter places where the elongated spot does not fit. An unexposed area remains in the inner corners of a contour: the longer the spot, the larger the area.

**If the edge is still overexposed.** Light scatters in the photoresist and reflects from the copper, so the exposed strip can be wider than the spot itself: this is stray exposure. Enter a width and a height slightly larger than measured, for example by 0.01–0.02 mm each: the toolpath moves away from the contour by half of the increase. **Stepover** grows together with the size, because it is stored as a percentage. If the rows were laid edge to edge, set the previous stepover again by hand so that no gaps appear between them. If, on the contrary, the shapes come out smaller than on the drawing, reduce the sizes.

**Lasers from earlier versions.** They had no height, and the program treats such a tool as invalid until the height is set: open the tool and enter the height; for a round spot, make it equal to the width. The same applies to tools chosen in the operation forms.

## Cutting parameters
<!-- help-widget: ToolEditForm/grbxCuttingParameters -->

| Field | What it sets | Units and limits |
|---|---|---|
| Depth (Ap) | The greatest depth of one pass. A deeper operation is done in several passes | mm, up to 10 |
| Pass (Ap) | For a drill, the depth of one pass | mm, up to 10 |
| Thread Pitch | For a thread mill, the pitch of the thread | mm, up to 10 |
| Stepover (Ae) | The offset between neighboring passes, for example in a pocket. The second field is the same value as a percentage of the diameter, or of the shorter side of the spot for a laser | mm, not more than the diameter or the shorter side of the spot; % |
| Feed per Tooth (Fz) | The feed per flute of the cutter in one revolution. The second field is a percentage of the diameter | mm, not more than the diameter; % |
| Cutting Speed (Vc), Flutes | The cutting speed and the number of flutes *z*. If Vc is set, the spindle speed is calculated from it: *n* = 1000·Vc/(π·D). **Off** (0) means that you set the spindle speed by hand. A laser does not have this row | m/min, up to 5000; *z* from 1 to 20 |

- When the diameter changes (for a laser, the shorter side of the spot), **Stepover** and **Feed per Tooth** are recalculated so that the percentages stay the same. By default they are 50% and 10% of the diameter.
- A red icon appears next to **Stepover (Ae)** if the stepover is more than half of the diameter (for a laser, of the shorter side of the spot): “If the offset value is more than 50%, unmilled areas are possible. These errors do not appear in the visualization.”

## Feed speeds
<!-- help-widget: ToolEditForm/grbxFeedSpeeds -->

| Field | What it sets | Units and limits |
|---|---|---|
| Spindle Speed (N) | The rotation speed of the spindle, written to the program | rpm, up to 100,000 |
| Feed Rate (Vf) | The feed rate when cutting | in the selected **Units** |
| Plunge Rate | The feed rate when plunging along the Z axis | in the selected **Units** |

The **Feed Rate (Vf)** and **Plunge Rate** check boxes turn on automatic calculation: feed = **Feed per Tooth** × *z* × **Spindle Speed**. While the check box is on, the value is recalculated when the diameter, the feed per tooth, the number of flutes or the spindle speed changes.

If **Cutting Speed (Vc)** is set, the spindle speed is recalculated when the diameter changes: the cutting speed stays the same, and a smaller cutter gets a higher spindle speed. If you change the spindle speed by hand, Vc is recalculated. Tools from earlier versions get Vc **Off** and one flute, so their feed rates do not change.

The database stores feed rates in mm/min; the choice of **Units** only changes how they are shown.

## Required parameters

A tool is suitable for an operation if:

- the diameter is not zero, and for a laser the width and height of the spot are greater than zero and less than 1 mm;
- the depth per pass is not zero (except for a laser);
- the feed rate and the stepover are not zero (except for a drill);
- the plunge rate is not zero (except for a laser).

Otherwise the program shows the “Invalid tool” message when you choose the tool.
