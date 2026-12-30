# All functions and properties

In alphabetical order. The name leads to the description, the class to its page.

## A

| Name | Class | What it is |
|---|---|---|
| [`add(other)`](lines.md#going-through-the-paths) | [Lines](lines.md) | Appends lines to the end, in place |
| [`add(what)`](shape.md#addwhat) | [Shape](shape.md) | Something ready from geo: a region (the boundaries of bodies and holes), lines, a path, or an array of them |
| [`addLine(line)`](file.md#addlineline) | [File](file.md) | Appends a line to the program as it is |
| [`allowance`](tp.md#source-and-job) | [Tp](tp.md) | The allowance of the finishing pass from the form, mm; 0 means there is no finishing pass |
| [`angle`](tool.md#properties) | [Tool](tool.md) | The angle of the engraver cone or the drill tip, degrees; for a thread mill, the diameter for the thread, mm |
| [`appendLines(file, lines)`](common.md) | [common_gcode.js](common.md) | Appends an array of lines to the program |
| [`arc(cx, cy, radius, start, sweep)`](geo.md#building) | [Geo](geo.md) | An arc, an open path. |
| [`arc(cx, cy, radius, startDeg, sweepDeg)`](shape.md#functions) | [Shape](shape.md) | An arc, an open contour. |
| [`arcBulge(x1, y1, x2, y2, bulge)`](shape.md#functions) | [Shape](shape.md) | An arc from the first point to the second by its bulge |
| [`arcC(x1, y1, x2, y2, cx, cy, ccw = true)`](shape.md#functions) | [Shape](shape.md) | An arc from the first point to the second by the center and direction. |
| [`arcCenter(a, b)`](geo.md#arcs-and-angles) | [Geo](geo.md) | The center of the arc that goes from the point a of a path to the next point b |
| [`arcs`](post.md#fields) | [Post](post.md) | Arcs: "ij" — G2/G3 X Y I J, I and J are relative to the start of the arc, a full circle is one block; "r" — G2/G3 X Y R, arcs of 180° or more are split in two; "linear" — each arc is replaced with G1 chords |
| [`arcTo(x, y, bulge)`](builder.md#functions) | [Builder](builder.md) | An arc to the point by its bulge |
| [`arcToC(x, y, cx, cy, ccw = true)`](builder.md#functions) | [Builder](builder.md) | An arc to the point by the center and direction |
| [`arcTolerance`](post.md#fields) | [Post](post.md) | Maximum deviation of a chord from the arc for "linear", mm |
| [`arcToR(x, y, r, large = false)`](builder.md#arctorx-y-r-large) | [Builder](builder.md) | An arc to the point by the radius. |
| [`arcTurns`](file.md#output) | [File](file.md) | The post accepts several turns of a helix in one line, with the P word |
| [`area`](path.md#properties) | [Path](path.md) | The area inside a closed path, mm²; greater than zero means counterclockwise. |
| [`area`](region.md#properties-and-data) | [Region](region.md) | The area, mm² |
| [`area(region)`](tp.md#result) | [Tp](tp.md) | What is cleared: the region is filled on the canvas, and the pocket strategy links loops at depth only inside it |

## B

| Name | Class | What it is |
|---|---|---|
| [`begin(x, y)`](shape.md#functions) | [Shape](shape.md) | Starts a contour at a point and returns its builder |
| [`boardThickness`](properties.md#properties) | [Properties](properties.md) | The board thickness, mm |
| [`bodies()`](region.md#form) | [Region](region.md) | The bodies one by one |
| [`bottom`](path.md#bounds) | [Bounds](path.md#bounds) | The smallest and the largest Y: the Y axis points up, but top is less than bottom |
| [`bounds`](lines.md#properties-and-data) | [Lines](lines.md) | The bounding box of all the paths |
| [`bounds`](path.md#properties) | [Path](path.md) | The bounding box |
| [`bounds`](region.md#properties-and-data) | [Region](region.md) | The bounding box |
| [`bridge`](bridges.md#piece) | [Piece](bridges.md#piece) | The piece lies on a bridge |
| [`bulge(x1, y1, x2, y2, cx, cy, ccw = true)`](geo.md#arcs-and-angles) | [Geo](geo.md) | The bulge of an arc from the first point to the second around the center; ccw is counterclockwise |
| [`bulge`](path.md#point) | [Point](path.md#point) | The bulge of the segment that starts at this vertex: 0 is a straight one, otherwise an arc |

## C

| Name | Class | What it is |
|---|---|---|
| [`chain(path)`](bridges.md#functions) | [Bridges](bridges.md) | The pieces of a path in the order of travel. |
| [`chamfer`](file.md#drilling-and-threading) | [File](file.md) | Threading: cut a chamfer with the thread mill |
| [`circle`](file.md#drilling-and-threading) | [File](file.md) | Threading: a full circle at the bottom |
| [`circle(cx, cy, diameter)`](geo.md#building) | [Geo](geo.md) | A circle by its center and diameter |
| [`circle(cx, cy, diameter)`](shape.md#functions) | [Shape](shape.md) | A circle by its center and diameter, counterclockwise. |
| [`clearance`](properties.md#properties) | [Properties](properties.md) | Clearance Z: moves between toolpaths |
| [`climb`](file.md#drilling-and-threading) | [File](file.md) | Threading: climb milling |
| [`close()`](builder.md#close) | [Builder](builder.md) | Closes the contour |
| [`closed`](path.md#properties) | [Path](path.md) | The path is closed: a segment goes from the last vertex to the first |
| [`comment(text)`](file.md#output) | [File](file.md) | A comment in the style of the post |
| [`comment`](post.md#fields) | [Post](post.md) | Comment style: ; or () |
| [`contains(x, y)`](region.md#form) | [Region](region.md) | Whether the point is inside the region. |
| [`contours()`](region.md#form) | [Region](region.md) | The boundary: outer contours and holes |
| [`copperThickness`](properties.md#properties) | [Properties](properties.md) | The copper thickness, mm |
| [`count`](lines.md#properties-and-data) | [Lines](lines.md) | The number of paths |
| [`count`](region.md#properties-and-data) | [Region](region.md) | The number of bodies |
| [`cut(lines, depth)`](tp.md#result) | [Tp](tp.md) | One plunge group: the tool goes down once and passes all these lines |
| [`cutEach(lines, depth)`](tp.md#result) | [Tp](tp.md) | Every line is a plunge group of its own |
| [`cutouts(margin, frame)`](region.md#operation-steps) | [Region](region.md) | The cutouts: what is left of the bounding frame with the field margin after the region is subtracted. |
| [`cuttingSpeed`](tool.md#properties) | [Tool](tool.md) | The cutting speed, m/min; 0 means the spindle speed is set by hand |

## D

| Name | Class | What it is |
|---|---|---|
| [`decimals`](option.md#fields) | [Option](option.md) | The number of decimal places for "number". |
| [`default`](option.md#fields) | [Option](option.md) | The default value. |
| [`deg2rad(deg)`](geo.md#arcs-and-angles) | [Geo](geo.md) | Degrees to radians |
| [`depth`](tp.md#source-and-job) | [Tp](tp.md) | The depth from the form, mm |
| [`depths`](ctx.md#holes) | [Holes](ctx.md#holes) | Z of the passes, the last one is the bottom |
| [`depthsOf(depths, i)`](common.md) | [common_gcode.js](common.md) | The depths of group i: depths is one list for all groups or a function of the number |
| [`description`](post.md#fields) | [Post](post.md) | Description below the list |
| [`diameter`](tool.md#properties) | [Tool](tool.md) | The diameter at the depth of cut, mm. |
| [`diameterAt(height)`](tool.md#functions) | [Tool](tool.md) | The diameter at the height height above the tip, mm |
| [`direction()`](lines.md#operation-steps) | [Lines](lines.md) | Turns the lines according to the direction from the form: conventional means reversed |
| [`direction`](tp.md#source-and-job) | [Tp](tp.md) | The direction from the form: "climb" or "conventional" |
| [`dogBones(convent)`](lines.md#operation-steps) | [Lines](lines.md) | Dives along the bisector in inner right angles, the built-in “corner trimming” of a profile. |
| [`down`](bridges.md#hump) | [Hump](bridges.md#hump) | The descent |
| [`drill()`](post.md#drillctx-holes) | [Post](post.md) | Drilling cycles: the function returns the lines of the cycle. |
| [`drillCycle(points, depths, fullRetract)`](file.md#output) | [File](file.md) | Writes the holes with the cycle of the post. |

## E

| Name | Class | What it is |
|---|---|---|
| [`each()`](lines.md#operation-steps) | [Lines](lines.md) | Every line separately |
| [`empty`](lines.md#properties-and-data) | [Lines](lines.md) | There are no paths |
| [`empty`](region.md#properties-and-data) | [Region](region.md) | The region is empty |
| [`end()`](builder.md#functions) | [Builder](builder.md) | Leaves the contour open. |
| [`endPath()`](file.md#output) | [File](file.md) | The exit with a rise to the clearance height |
| [`error(text)`](tp.md#progress-and-errors) | [Tp](tp.md) | Stops the calculation with this message |
| [`exclude(a, b, …)`](geo.md#boolean-operations) | [Geo](geo.md) | Exclusion: what is in only one of the two |
| [`exclude(other, …)`](region.md#boolean-operations) | [Region](region.md) | Exclusion: what is in only one of the two |
| [`ext`](file.md#toolpaths-and-depths) | [File](file.md) | An additional object of the operation; a profile has bridges, the others have none |
| [`extension`](post.md#fields) | [Post](post.md) | Extension of the G-code file |

## F

| Name | Class | What it is |
|---|---|---|
| [`feed`](ctx.md#holes) | [Holes](ctx.md#holes) | The feed rate |
| [`feedPerTurn`](tool.md#properties) | [Tool](tool.md) | The feed per revolution, mm |
| [`feedRate`](ctx.md#properties) | [Ctx](ctx.md) | The feed rate, mm/min |
| [`feedRate`](file.md#tool-and-program) | [File](file.md) | The feed rate, mm/min |
| [`feedRate`](tool.md#properties) | [Tool](tool.md) | The feed rate, mm/min |
| [`fillArea(forbidden, minFeature)`](region.md#operation-steps) | [Region](region.md) | The area for the center of the cutter: the bodies shrunk by the radius, without the region forbidden and pieces smaller than minFeature |
| [`filter(fn)`](lines.md#going-through-the-paths) | [Lines](lines.md) | Only the paths for which the function returned true |
| [`finish(lines)`](tp.md#result) | [Tp](tp.md) | A finishing pass along these lines |
| [`finishFrom`](file.md#toolpaths-and-depths) | [File](file.md) | The number of the first finishing group; without a finishing pass, the number of all groups |
| [`finishingTile(file, pathss, from)`](common.md) | [common_gcode.js](common.md) | Finishing pass: the groups starting with from |
| [`flat`](bridges.md#hump) | [Hump](bridges.md#hump) | The flat; null means there is none |
| [`flatten(tolerance = 0.005)`](lines.md#form) | [Lines](lines.md) | Arcs as chords that deviate by no more than tolerance |
| [`flutes`](tool.md#properties) | [Tool](tool.md) | The number of flutes |
| [`fmtF(feed)`](file.md#words-of-a-block) | [File](file.md) | The F word with a number: the feed rate |
| [`fmtI(i)`](file.md#words-of-a-block) | [File](file.md) | The I word with a number: the arc center along X from its start |
| [`fmtJ(j)`](file.md#words-of-a-block) | [File](file.md) | The J word with a number: the arc center along Y from its start |
| [`fmtS(speed)`](file.md#words-of-a-block) | [File](file.md) | The S word with a number: the speed or the power |
| [`fmtX(x)`](file.md#words-of-a-block) | [File](file.md) | The X word with a number |
| [`fmtY(y)`](file.md#words-of-a-block) | [File](file.md) | The Y word with a number |
| [`fmtZ(z)`](file.md#words-of-a-block) | [File](file.md) | The Z word with a number |
| [`footer()`](post.md#fields) | [Post](post.md) | Footer of the program |
| [`forEach(fn)`](lines.md#going-through-the-paths) | [Lines](lines.md) | Calls the function for every path; the lines do not change |
| [`forEachTile(file, callback, finishCallback)`](common.md) | [common_gcode.js](common.md) | Goes through the layout copies: callback(file, pathss) is called for each one, pathss are its roughing groups. |
| [`format`](post.md#fields) | [Post](post.md) | Block format. |
| [`formatted(words)`](file.md#formattedwords) | [File](file.md) | A block from an array of words: removes repeated values, writes arcs as the post requires, applies the skew compensation |
| [`fullRetract`](ctx.md#holes) | [Holes](ctx.md#holes) | Between the passes the drill has to leave the hole completely |

## G

| Name | Class | What it is |
|---|---|---|
| [`g0()`](file.md#words-of-a-block) | [File](file.md) | The G0 word: a rapid move |
| [`g1()`](file.md#words-of-a-block) | [File](file.md) | The G1 word: a straight move at the feed rate |
| [`g2()`](file.md#words-of-a-block) | [File](file.md) | The G2 word: a clockwise arc |
| [`g3()`](file.md#words-of-a-block) | [File](file.md) | The G3 word: a counterclockwise arc |
| [`getDepths()`](file.md#toolpaths-and-depths) | [File](file.md) | Z of the depth passes, from the top one to the bottom: numbers below zero |
| [`getDepthsTo(depth)`](file.md#toolpaths-and-depths) | [File](file.md) | The same down to a depth of your own, a positive one, from the surface |
| [`getFinishDepths()`](file.md#toolpaths-and-depths) | [File](file.md) | Z of the finishing pass |
| [`getToolPaths(ox, oy)`](file.md#toolpaths-and-depths) | [File](file.md) | The toolpaths shifted by ox, oy for a layout copy: an array of groups, each one of paths. |
| [`glue`](properties.md#properties) | [Properties](properties.md) | The glue, mm: the ends of lines this far apart are joined |
| [`glue`](tp.md#source-and-job) | [Tp](tp.md) | The glue of the project, mm: the ends of lines this far apart are joined |
| [`group`](option.md#fields) | [Option](option.md) | This is not an option but a group: here is its title, a string or labels by language |

## H

| Name | Class | What it is |
|---|---|---|
| [`hasBridges`](bridges.md#properties) | [Bridges](bridges.md) | This program has bridges |
| [`header()`](post.md#fields) | [Post](post.md) | Header of the program |
| [`height`](path.md#bounds) | [Bounds](path.md#bounds) | The width and the height |
| [`helix`](post.md#fields) | [Post](post.md) | How much of a helix the controller takes in one command: "half", "turn", "turns". |
| [`holes`](region.md#body) | [Body](region.md#body) | The holes |
| [`home`](properties.md#properties) | [Properties](properties.md) | The Home marker |

## I

| Name | Class | What it is |
|---|---|---|
| [`id`](tool.md#properties) | [Tool](tool.md) | The number in the tool database |
| [`idle`](path.md#properties) | [Path](path.md) | An idle move: the run-up of a fast laser raster, written with S0. |
| [`index`](tool.md#properties) | [Tool](tool.md) | Which of the selected tools it is, from zero. |
| [`innerLoops(limit)`](region.md#operation-steps) | [Region](region.md) | Loops inward from the wall, the first one a cutter radius away from it, with the step of the tool. |
| [`inside`](file.md#drilling-and-threading) | [File](file.md) | An internal thread, in a hole; otherwise an external one |
| [`intersect(a, b, …)`](geo.md#boolean-operations) | [Geo](geo.md) | Intersection: what is both in the first one and in the others |
| [`intersect(region, …)`](lines.md#form) | [Lines](lines.md) | Cut: what is inside the region |
| [`intersect(other, …)`](region.md#boolean-operations) | [Region](region.md) | Intersection with other regions |

## K

| Name | Class | What it is |
|---|---|---|
| [`keepOut`](region.md#outline) | [Outline](region.md#outline) | Where the cutter must not go any farther |

## L

| Name | Class | What it is |
|---|---|---|
| [`label`](option.md#fields) | [Option](option.md) | The label: a string, or labels by language { en: "…", ru: "…" }. |
| [`laser`](ctx.md#properties) | [Ctx](ctx.md) | The program is for a laser |
| [`laser`](file.md#tool-and-program) | [File](file.md) | The tool is a laser |
| [`laser`](tp.md#source-and-job) | [Tp](tp.md) | The tool is a laser |
| [`laserOff()`](file.md#output) | [File](file.md) | The lines of the post: laser off |
| [`laserOff()`](post.md#fields) | [Post](post.md) | Laser off |
| [`laserOn(dynamic)`](file.md#output) | [File](file.md) | The lines of the post: laser on; dynamic means dynamic power |
| [`laserOn()`](post.md#fields) | [Post](post.md) | Laser on; the second parameter of the function, dynamic, means dynamic power |
| [`laserTile(file, pathss)`](common.md) | [common_gcode.js](common.md) | Laser: every curve is one pass |
| [`left`](path.md#bounds) | [Bounds](path.md#bounds) | The smallest and the largest X |
| [`leftHand`](file.md#drilling-and-threading) | [File](file.md) | A left-hand thread |
| [`length`](lines.md#properties-and-data) | [Lines](lines.md) | The total length, mm |
| [`length`](path.md#properties) | [Path](path.md) | The length, mm |
| [`length`](tool.md#properties) | [Tool](tool.md) | The length of the cutting edge, mm |
| [`line(x1, y1, x2, y2)`](shape.md#functions) | [Shape](shape.md) | A segment, an open contour of two points |
| [`lineNumbers`](post.md#fields) | [Post](post.md) | Block numbering: false or { start: 10, step: 10 } |
| [`lines(data)`](geo.md#building) | [Geo](geo.md) | Lines from a path, a region or an array of paths. |
| [`lineTo(x, y)`](builder.md#functions) | [Builder](builder.md) | A segment to the point |
| [`linkIsFree(i, x1, y1, x2, y2)`](file.md#toolpaths-and-depths) | [File](file.md) | Whether a straight move at depth from point to point cuts nothing extra: the whole strip of the tool lies inside what the toolpaths of group i clear. |
| [`loops`](region.md#outline) | [Outline](region.md#outline) | The loops of the lap |
| [`loops(step, limit, base)`](region.md#operation-steps) | [Region](region.md) | Concentric loops with the distance step between them: step < 0 goes inward while there is room, step > 0 goes outward, limit of them. |

## M

| Name | Class | What it is |
|---|---|---|
| [`map(fn)`](lines.md#mapfn) | [Lines](lines.md) | Passes every path through your function: path → path, an array of paths, or null (drop it) |
| [`materialLeft`](tp.md#source-and-job) | [Tp](tp.md) | For contours after order(): the part is on the left of travel |
| [`max`](option.md#fields) | [Option](option.md) | The upper limit for "number". |
| [`merge(glue, loops)`](lines.md#operation-steps) | [Lines](lines.md) | Joins the lines whose ends are no farther apart than glue; loops = true closes those that meet |
| [`message(text)`](tp.md#progress-and-errors) | [Tp](tp.md) | The caption of the progress of the calculation |
| [`millingPocketTile(file, pathss, levels)`](common.md) | [common_gcode.js](common.md) | Pocket: the loops of one group are linked at depth where the link cuts nothing extra |
| [`millingProfileTile(file, pathss, levels)`](common.md) | [common_gcode.js](common.md) | Profile: a closed contour is a spiral or a plunge on every pass, an open one goes back and forth |
| [`millingRasterTile(file, pathss, levels)`](common.md) | [common_gcode.js](common.md) | Raster: every stroke is a pass of its own at every depth |
| [`min`](option.md#fields) | [Option](option.md) | The lower limit for "number". |

## N

| Name | Class | What it is |
|---|---|---|
| [`name`](ctx.md#properties) | [Ctx](ctx.md) | The name of the G-code file |
| [`name`](file.md#tool-and-program) | [File](file.md) | The name of the G-code file |
| [`name`](option.md#fields) | [Option](option.md) | The name: the value comes to the script and is stored under it |
| [`name`](post.md#fields) | [Post](post.md) | Name in the list. |
| [`name`](tool.md#properties) | [Tool](tool.md) | The name |
| [`nearest(point)`](lines.md#operation-steps) | [Lines](lines.md) | From the nearest one to the nearest, starting at point, usually tp.start |
| [`note`](tool.md#properties) | [Tool](tool.md) | The note |
| [`notTile`](file.md#toolpaths-and-depths) | [File](file.md) | Do not lay out copies even if the layout is on |

## O

| Name | Class | What it is |
|---|---|---|
| [`offset(delta)`](lines.md#offsetdelta) | [Lines](lines.md) | A strip of the width delta around the lines |
| [`offset(delta)`](region.md#offsetdelta) | [Region](region.md) | The region inflated (delta > 0) or shrunk (delta < 0). |
| [`open()`](tp.md#source-and-job) | [Tp](tp.md) | The selected open lines |
| [`options`](ctx.md#properties) | [Ctx](ctx.md) | The values of the options of the post by name |
| [`options`](file.md#toolpaths-and-depths) | [File](file.md) | Values of the options the script declared in options: file.options.retract |
| [`options`](option.md#fields) | [Option](option.md) | The options and nested groups of this group |
| [`options`](post.md#fields) | [Post](post.md) | Options of the post. |
| [`order(mode)`](lines.md#operation-steps) | [Lines](lines.md) | The contours of a profile in the order of travel (from inside out), turned according to the side and direction from the form. |
| [`outer`](region.md#body) | [Body](region.md#body) | The outer contour |
| [`outline()`](region.md#operation-steps) | [Region](region.md) | A lap around the part, a radius away from the silhouette |

## P

| Name | Class | What it is |
|---|---|---|
| [`param(name)`](file.md#toolpaths-and-depths) | [File](file.md) | A parameter of the toolpath by its name; undefined if there is none |
| [`passDepth`](tool.md#properties) | [Tool](tool.md) | The depth pass, mm; for a thread mill, the thread pitch |
| [`passes()`](tp.md#result) | [Tp](tp.md) | The groups handed over so far |
| [`path(points, closed = true)`](geo.md#pathpoints-closed) | [Geo](geo.md) | A path from a list of points |
| [`path`](bridges.md#piece) | [Piece](bridges.md#piece) | The piece of the path |
| [`pathLines(path, depth)`](file.md#pathlinespath-depth) | [File](file.md) | The G-code lines of a path. |
| [`peck`](ctx.md#holes) | [Holes](ctx.md#holes) | The step of a pass (the Q word) |
| [`pins`](properties.md#properties) | [Properties](properties.md) | The four pins |
| [`pinsPlaced`](properties.md#properties) | [Properties](properties.md) | The pins have been placed |
| [`pinsUsed`](properties.md#properties) | [Properties](properties.md) | Which of the pins are on |
| [`plunge`](properties.md#properties) | [Properties](properties.md) | Plunge Z: the tool goes down to it fast |
| [`plungeRate`](ctx.md#properties) | [Ctx](ctx.md) | The plunge rate, mm/min |
| [`plungeRate`](file.md#tool-and-program) | [File](file.md) | The plunge rate, mm/min |
| [`plungeRate`](tool.md#properties) | [Tool](tool.md) | The plunge rate, mm/min |
| [`plungeTo(file, depth)`](common.md) | [common_gcode.js](common.md) | A plunge on the spot to Z depth |
| [`pocketBodies(side)`](region.md#operation-steps) | [Region](region.md) | What a pocket clears from the side side: inside, the bodies themselves; outside, everything they do not occupy |
| [`points`](ctx.md#holes) | [Holes](ctx.md#holes) | The holes in order: { x, y } |
| [`points`](path.md#properties) | [Path](path.md) | The vertices in order |
| [`polar(radius, deg)`](geo.md#arcs-and-angles) | [Geo](geo.md) | A point on a circle around (0, 0) |
| [`polyline(points, closed = false)`](shape.md#polylinepoints-closed) | [Shape](shape.md) | A contour from an array of points [x, y], [x, y, bulge] or { x, y, bulge } |
| [`profileGenerate(file)`](common.md) | [common_gcode.js](common.md) | A whole operation of the profile kind: a laser or a cutter |
| [`programName`](ctx.md#properties) | [Ctx](ctx.md) | The name of the program |
| [`programName`](file.md#tool-and-program) | [File](file.md) | The name of the program |
| [`progress(value, max)`](tp.md#progress-and-errors) | [Tp](tp.md) | The progress bar: value of max is done |
| [`properties`](ctx.md#properties) | [Ctx](ctx.md) | The project properties: heights, layout, markers |
| [`properties`](file.md#tool-and-program) | [File](file.md) | The project properties |

## R

| Name | Class | What it is |
|---|---|---|
| [`rad2deg(rad)`](geo.md#arcs-and-angles) | [Geo](geo.md) | Radians to degrees |
| [`rectangle(cx, cy, width, height, angle = 0)`](geo.md#building) | [Geo](geo.md) | A rectangle by its center and dimensions, rotated around the center |
| [`rectangle(cx, cy, width, height, angleDeg = 0)`](shape.md#functions) | [Shape](shape.md) | A rectangle by its center and dimensions, rotated by angleDeg around the center. |
| [`region(data)`](geo.md#regiondata) | [Geo](geo.md) | A region from paths, lines or an array of { outer, holes }. |
| [`removeSmall(size)`](region.md#form) | [Region](region.md) | Without small bits: pieces smaller than a circle of the radius size |
| [`retract`](ctx.md#holes) | [Holes](ctx.md#holes) | Plunge Z: the drill goes down to it fast (the R word) |
| [`reversed(on = true)`](lines.md#form) | [Lines](lines.md) | Every line backwards; on = false leaves them as they are |
| [`reversed()`](path.md#functions) | [Path](path.md) | The same path backwards |
| [`right`](path.md#bounds) | [Bounds](path.md#bounds) | The smallest and the largest X |

## S

| Name | Class | What it is |
|---|---|---|
| [`safeZ`](properties.md#properties) | [Properties](properties.md) | Safe Z: the rise at the start and at the end of the program |
| [`setPasses(groups, depths)`](tp.md#result) | [Tp](tp.md) | Replaces the groups: groups is an array of lines, for example from lines.stack() |
| [`side`](tp.md#source-and-job) | [Tp](tp.md) | The side from the form: "outer", "inner", "on" |
| [`slotMilling`](file.md#drilling-and-threading) | [File](file.md) | Drilling: the toolpaths are slots to mill and not hole centers |
| [`solid()`](region.md#form) | [Region](region.md) | The silhouette: the same bodies without holes |
| [`solidLines()`](lines.md#operation-steps) | [Lines](lines.md) | Without lines of fewer than two vertices |
| [`sortBy(fn)`](lines.md#going-through-the-paths) | [Lines](lines.md) | In ascending order of the number the function returned for a path |
| [`source()`](tp.md#source-and-job) | [Tp](tp.md) | The selected closed contours |
| [`spacingX`](properties.md#properties) | [Properties](properties.md) | The gap between copies along X, mm |
| [`spacingY`](properties.md#properties) | [Properties](properties.md) | The gap between copies along Y, mm |
| [`spindleOff()`](file.md#output) | [File](file.md) | The lines of the post: spindle off |
| [`spindleOff()`](post.md#fields) | [Post](post.md) | Spindle off |
| [`spindleOn()`](file.md#output) | [File](file.md) | The lines of the post: spindle on |
| [`spindleOn()`](post.md#fields) | [Post](post.md) | Spindle on |
| [`spindleSpeed`](ctx.md#properties) | [Ctx](ctx.md) | The spindle speed; for a laser, the power |
| [`spindleSpeed`](file.md#tool-and-program) | [File](file.md) | The spindle speed, rpm |
| [`spindleSpeed`](tool.md#properties) | [Tool](tool.md) | The spindle speed, rpm; for a laser, the power |
| [`spiralRamp`](file.md#toolpaths-and-depths) | [File](file.md) | Ramp down along the contour instead of plunging |
| [`split(path)`](bridges.md#functions) | [Bridges](bridges.md) | The hump over a bridge: the rise, the flat and the descent |
| [`stack()`](lines.md#operation-steps) | [Lines](lines.md) | The loops by plunge groups: nested ones no farther apart than the diameter go in one chain from inside out |
| [`start`](tp.md#source-and-job) | [Tp](tp.md) | The point to count “the nearest” from: the tool comes there before the program |
| [`startPath(x, y)`](file.md#output) | [File](file.md) | The approach to the start of a toolpath: a rapid move and the descent to the surface |
| [`starts`](file.md#drilling-and-threading) | [File](file.md) | The number of thread starts |
| [`step`](option.md#fields) | [Option](option.md) | The step of the field for "number". |
| [`stepOver`](tool.md#properties) | [Tool](tool.md) | The step between passes, mm |
| [`stepsX`](properties.md#properties) | [Properties](properties.md) | Copies along X |
| [`stepsY`](properties.md#properties) | [Properties](properties.md) | Copies along Y |
| [`strategy`](tp.md#result) | [Tp](tp.md) | The output strategy: "profile", "pocket", "raster" |
| [`strFeed`](file.md#words-of-a-block) | [File](file.md) | The ready F word with the feed rate |
| [`strPlungeFeed`](file.md#words-of-a-block) | [File](file.md) | The ready F word with the plunge rate |
| [`strSpindle`](file.md#words-of-a-block) | [File](file.md) | The ready S word with the spindle speed |
| [`subtract(a, b, …)`](geo.md#boolean-operations) | [Geo](geo.md) | Difference: the first one without all the others |
| [`subtract(region, …)`](lines.md#subtractregion) | [Lines](lines.md) | Cut: what is outside the region |
| [`subtract(other, …)`](region.md#boolean-operations) | [Region](region.md) | Difference: without the other regions |
| [`swept()`](lines.md#operation-steps) | [Lines](lines.md) | The strip the tool removes going along the lines |
| [`swept`](region.md#outline) | [Outline](region.md#outline) | The strip these loops remove |

## T

| Name | Class | What it is |
|---|---|---|
| [`tabTop`](bridges.md#properties) | [Bridges](bridges.md) | Z of the top of a bridge; 0 means a bridge of the full depth of cut |
| [`threadHoleDiam`](file.md#drilling-and-threading) | [File](file.md) | The diameter of the hole or rod for the thread, mm |
| [`threadPitch`](file.md#drilling-and-threading) | [File](file.md) | The thread pitch, mm |
| [`tiling`](properties.md#properties) | [Properties](properties.md) | The layout of copies |
| [`tip`](option.md#fields) | [Option](option.md) | The explanation for the tooltip: a string or { en: "…", ru: "…" } |
| [`toArray()`](lines.md#properties-and-data) | [Lines](lines.md) | The paths as a plain array |
| [`toArray()`](region.md#properties-and-data) | [Region](region.md) | The bodies as plain JavaScript objects |
| [`tool`](ctx.md#properties) | [Ctx](ctx.md) | The tool |
| [`tool`](file.md#tool-and-program) | [File](file.md) | The tool; diameter is at the depth of cut |
| [`tool`](tp.md#source-and-job) | [Tp](tp.md) | The tool of the calculation |
| [`toolCount`](tp.md#source-and-job) | [Tp](tp.md) | How many tools are selected |
| [`top`](path.md#bounds) | [Bounds](path.md#bounds) | The smallest and the largest Y: the Y axis points up, but top is less than bottom |
| [`trimEnds()`](lines.md#operation-steps) | [Lines](lines.md) | Open lines shortened by the radius at each end; those shorter than the diameter are removed |
| [`type`](option.md#fields) | [Option](option.md) | "bool" — a checkbox, "number" — a number, "choice" — a list, "text" — several lines of text. |
| [`type`](tool.md#properties) | [Tool](tool.md) | The kind: "drill", "endMill", "engraver", "laser", "threadMill" |

## U

| Name | Class | What it is |
|---|---|---|
| [`unite(a, b, …)`](geo.md#unitea-b) | [Geo](geo.md) | Union |
| [`unite(other, …)`](region.md#boolean-operations) | [Region](region.md) | Union with other regions |
| [`up`](bridges.md#hump) | [Hump](bridges.md#hump) | The rise |

## V

| Name | Class | What it is |
|---|---|---|
| [`values`](option.md#fields) | [Option](option.md) | The choices for "choice": strings or { value, label }, see Labels of choices. |
| [`view`](tp.md#result) | [Tp](tp.md) | The view on the canvas |
| [`viewRect`](properties.md#properties) | [Properties](properties.md) | The visible part of the canvas |

## W

| Name | Class | What it is |
|---|---|---|
| [`weld`](tp.md#source-and-job) | [Tp](tp.md) | The tolerance for welding the ends of strokes, mm: closer ends count as one point |
| [`width`](path.md#bounds) | [Bounds](path.md#bounds) | The width and the height |
| [`workRect`](properties.md#properties) | [Properties](properties.md) | The work area |

## X

| Name | Class | What it is |
|---|---|---|
| [`x`](path.md#point) | [Point](path.md#point) | The coordinates, mm |

## Y

| Name | Class | What it is |
|---|---|---|
| [`y`](path.md#point) | [Point](path.md#point) | The coordinates, mm |

## Z

| Name | Class | What it is |
|---|---|---|
| [`z`](file.md#output) | [File](file.md) | The current depth. |
| [`zero`](properties.md#properties) | [Properties](properties.md) | The Zero marker |
| [`zigzag(step, angle)`](region.md#operation-steps) | [Region](region.md) | A zigzag: strokes with the step step at the angle angle (degrees, clockwise), linked along the walls |
