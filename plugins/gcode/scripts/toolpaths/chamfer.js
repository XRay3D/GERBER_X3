// Chamfer on the edge of the selected areas.
//
// A chamfer is given the way a drawing gives it: by its width as seen from above
// and by its angle. The depth in the form is the level of the surface the edge
// lies in: zero for the top of the board, more for the edge of a step that is
// already milled down.
//
// The depth of the cut here is not one number but a surface: the level of the
// edge where the chamfer starts and lower by the height of the chamfer at the
// very edge. A mill cannot follow a slope in one lap, so the script cuts the level
// lines of that surface: lap after lap, each one deeper and closer to the edge.
// tp.cut(lines, depth) and tp.cutEach(lines, depth) give a plunge a depth of its
// own.
//
// A V-bit cuts a chamfer with the side of its cone, so its angle is the angle of
// the chamfer: adjust() puts it into the options when such a tool is picked, and
// makes a level as high as the cutting edge of the tool is long.

var uses = ["side", "direction"];

var options = [
    { name: "shape", type: "choice", values: ["chamfer", "round"], default: "chamfer",
      label: { en: "Edge", ru: "Кромка" },
      tip: { en: "A flat chamfer or an edge rounded by a quarter of a circle.",
             ru: "Плоская фаска или кромка, скруглённая четвертью окружности." } },
    { name: "width", type: "number", min: 0.01, max: 100, step: 0.05, decimals: 3, default: 0.5,
      label: { en: "Width, mm", ru: "Ширина, мм" },
      tip: { en: "As seen from above: how far the chamfer goes from the edge into the part. The radius of a rounded edge.",
             ru: "На виде сверху: насколько фаска заходит от края в деталь. У скруглённой кромки это радиус." } },
    { name: "angle", type: "number", min: 5, max: 85, step: 5, decimals: 1, default: 45,
      label: { en: "Chamfer angle, °", ru: "Угол фаски, °" },
      tip: { en: "Between the chamfer and the surface of the board. A rounded edge does not use it.",
             ru: "Между фаской и поверхностью платы. Для скруглённой кромки не нужен." } },
    { name: "step", type: "number", min: 0.01, max: 100, step: 0.01, decimals: 2, default: 0.1,
      label: { en: "Level height, mm", ru: "Высота ступени, мм" },
      tip: { en: "The smaller it is, the smoother the surface and the more laps.",
             ru: "Чем меньше, тем глаже поверхность и тем больше витков." } },
    { name: "edges", type: "choice", values: ["all", "holes"], default: "all",
      label: { en: "Edges", ru: "Кромки" },
      tip: { en: "All the edges of the selection, or only its holes: at the floor of a pocket the outer edge is a wall.",
             ru: "Все кромки выделенного или только его отверстия: у дна кармана внешний край -- стенка." } },
];

// The form calls this when another tool is picked; what it returns goes into the
// options. tool.diameter here is the one from the tool base, not at the depth.
function adjust(p, tool) {
    var cone = tool.type == "engraver" && tool.angle > 0 && tool.angle < 180;
    if (!cone) return { step: 0.1 };                // an end mill: fine steps
    return {
        shape: "chamfer",
        angle: 90 - tool.angle / 2,                 // the side of the cone is the chamfer
        step: tool.length > 0 ? tool.length : 100,  // a lap per length of the cutting edge
    };
}

// How far down the chamfer goes from the surface the edge lies in.
function heightOf(p) {
    return p.shape == "round" ? p.width : p.width * Math.tan(p.angle * Math.PI / 180);
}

// The surface, written as its level lines: how far from the edge the wall of the
// part stands at this depth, counted down from the surface the edge lies in. Put
// any falling function here, and the same laps cut another edge.
function wallAt(depth, height, p) {
    if (p.shape == "round") {                       // a quarter of a circle, radius = width = height
        var up = height - depth;
        return height - Math.sqrt(height * height - up * up);
    }
    return (height - depth) / Math.tan(p.angle * Math.PI / 180);
}

// Where the axis of the tool stands when its tip is z below that surface, counted
// from the edge into the part: as deep as it gets while no point of the tool is below the surface. The
// tool is probed by height: an end mill touches with the corner of its bottom, a
// cone -- with its side.
var probes = 32;
function axisAt(z, height, p, tp) {
    var axis = Infinity;
    for (var k = 0; k <= probes; ++k) {
        var t = z * k / probes;                     // height above the tip
        axis = Math.min(axis, wallAt(z - t, height, p) - tp.tool.diameterAt(t) / 2);
    }
    return axis;
}

function build(p, tp) {
    if (tp.laser) tp.error("a chamfer is cut by a mill");
    if (tp.side == "on") tp.error("a chamfer needs a side: outside or inside");

    var top = tp.depth;                             // the surface the edge lies in
    var height = heightOf(p);
    var count = Math.max(1, Math.ceil(height / p.step - 1e-9));

    // Outside: the part is the selected area, and going into the part shrinks it.
    // Inside: the selected area is a hole, the part is around it.
    var into = tp.side == "outer" ? -1 : 1;
    var source = tp.source();
    for (var i = 1; i <= count; ++i) {
        var z = height * i / count;
        // offset() takes the FULL width: the contour moves by half of it.
        var stand = source.offset(into * 2 * axisAt(z, height, p, tp));
        var lap = stand.contours().order();
        if (p.edges == "holes") lap = withoutOuter(lap, stand);
        tp.cutEach(lap, top + z);                   // every lap at its own depth
        tp.progress(i, count);
    }
    if (tp.passes().length == 0) tp.error("the selection has no edges to chamfer");
    tp.strategy = "profile";
}

// The laps along the holes: all but those that run along the silhouette.
function withoutOuter(lines, region) {
    var outer = region.solid().contours().toArray();
    return lines.filter(function (path) {
        return !outer.some(function (o) {
            return ["left", "right", "top", "bottom"].every(function (side) {
                return Math.abs(o.bounds[side] - path.bounds[side]) < 1e-4;
            });
        });
    });
}
