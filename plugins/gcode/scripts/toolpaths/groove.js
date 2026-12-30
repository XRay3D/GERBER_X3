// Groove or step that runs out through the edge of the part.
//
// A pocket stops at the contour of its floor: at an open end the tool leaves its
// radius in both corners, and next to a deeper counterbore that cuts into the wall
// it leaves a fillet on the wall. Here the floor is first made whole -- the bites
// of deeper holes are straightened -- and then stretched past the edge of the part
// on the sides that are open.
//
// Select the floor of the groove: a level of a STEP or DXF model, or an area. The
// sides are those of the field, as seen on the screen; only the grooves that reach
// the outermost edge of the selection on that side are stretched there.

var uses = ["direction"];

var options = [
    { group: { en: "Open sides", ru: "Открытые стороны" }, options: [
        { name: "left", type: "bool", default: false, label: { en: "Left", ru: "Слева" } },
        { name: "right", type: "bool", default: false, label: { en: "Right", ru: "Справа" } },
        { name: "top", type: "bool", default: false, label: { en: "Top", ru: "Сверху" } },
        { name: "bottom", type: "bool", default: false, label: { en: "Bottom", ru: "Снизу" } },
    ] },
    { name: "overrun", type: "number", min: 0, max: 100, step: 0.5, decimals: 2, default: 0,
      label: { en: "Overrun, mm", ru: "Выход за край, мм" },
      tip: { en: "How far past the edge the groove is cut; 0 -- the diameter of the tool. Less than its radius leaves stock in the corners.",
             ru: "На сколько канавка режется за край; 0 -- диаметр фрезы. Меньше радиуса -- в углах останется материал." } },
    { name: "straight", type: "bool", default: true,
      label: { en: "Straighten the walls", ru: "Выпрямлять стенки" },
      tip: { en: "Ignore the bites that deeper holes take out of the walls. Turn off for a floor that is not convex.",
             ru: "Не обходить вырезы, которые оставили в стенках более глубокие отверстия. Для невыпуклого дна снять." } },
];

var eps = 1e-3;

function build(p, tp) {
    var floors = tp.source().solid();
    if (floors.empty) tp.error("select the floor of the groove");
    if (p.straight) floors = tp.join(floors.bodies().map(function (body) { return hull(body, tp); }));

    var overrun = p.overrun > 0 ? p.overrun : tp.tool.diameter;
    // One after another: the second side stretches what the first one has added, so
    // the corner between them is covered too.
    [["left", "x", -1], ["right", "x", 1], ["bottom", "y", -1], ["top", "y", 1]].forEach(function (side) {
        if (p[side[0]]) floors = stretch(floors, side[1], side[2], overrun, tp);
    });

    var fill = tp.lines();
    floors.bodies().forEach(function (body) { fill.add(body.innerLoops()); });
    if (fill.empty) tp.error("the tool does not fit into the groove");
    tp.setPasses(fill.stack());                     // nested loops -- one plunge, from inside out
    tp.area(fill.offset(tp.tool.diameter));
    tp.strategy = "pocket";
}

function pointsOf(region) {
    var points = [];
    region.contours().flatten(0.01).forEach(function (path) { points = points.concat(path.points); });
    return points;
}

// Convex hull, Andrew's monotone chain.
function hull(region, tp) {
    var points = pointsOf(region).sort(function (a, b) { return a.x - b.x || a.y - b.y; });
    function chain(list) {
        var out = [];
        list.forEach(function (c) {
            while (out.length > 1) {
                var a = out[out.length - 2], b = out[out.length - 1];
                if ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) > 1e-6) break;
                out.pop();
            }
            out.push({ x: c.x, y: c.y, bulge: 0 });
        });
        out.pop();                                  // the first point of the other chain
        return out;
    }
    return tp.region([{ closed: true, points: chain(points).concat(chain(points.reverse())) }]);
}

// Add a strip of the overrun to every body that reaches the edge: axis is "x" or
// "y", sign -- which way.
function stretch(region, axis, sign, overrun, tp) {
    var across = axis == "x" ? "y" : "x";
    function far(points) { return Math.max.apply(null, points.map(function (v) { return v[axis] * sign; })); }
    var edge = far(pointsOf(region));
    region.bodies().forEach(function (body) {
        var ends = pointsOf(body).filter(function (v) { return v[axis] * sign > edge - eps; })
                                 .map(function (v) { return v[across]; });
        if (ends.length < 2) return;
        var from = Math.min.apply(null, ends), to = Math.max.apply(null, ends);
        var inner = (edge - 0.01) * sign, outer = (edge + overrun) * sign; // a little overlap, to unite for sure
        region = region.unite(tp.region([{ closed: true, points: [[inner, from], [outer, from], [outer, to], [inner, to]]
            .map(function (c) { return axis == "x" ? { x: c[0], y: c[1], bulge: 0 } : { x: c[1], y: c[0], bulge: 0 }; }) }]));
    });
    return region;
}
