// Profile with corner relief ("dog-bones"): a pass along the selected contours --
// outside, inside or on the line itself.
//
// A round tool leaves its radius in an inner corner, and a part with a sharp
// corner does not fit there. So in such corners the tool dives a little further:
// along the bisector (a dog-bone) or along a wall (a T-bone). Where a bone does
// not fit -- a wall is shorter than the bone, as at the end of a slot barely wider
// than the tool -- the dive goes sideways: along the short wall, into the long
// one, by up to the radius of the tool.
//
// The same corner relief works inside the built-in Profile as a hook script:
// scripts/hooks/examples/profile.js.

var uses = ["side", "direction"];

var options = [
    { name: "bones", type: "bool", default: true,
      label: { en: "Corner relief", ru: "Кости в углах" } },
    { group: { en: "Bones", ru: "Кости" }, options: [
        { name: "shape", type: "choice", values: ["bisector", "wall-in", "wall-out"], default: "bisector",
          label: { en: "Dive", ru: "Нырок" },
          tip: { en: "Along the bisector (dog-bone) or along one of the walls (T-bone).",
                 ru: "По биссектрисе или вдоль одной из стенок." } },
        { name: "minAngle", type: "number", min: 10, max: 170, step: 5, decimals: 0, default: 60,
          label: { en: "Corners from, °", ru: "Углы от, °" } },
        { name: "maxAngle", type: "number", min: 10, max: 170, step: 5, decimals: 0, default: 120,
          label: { en: "Corners up to, °", ru: "Углы до, °" } },
        { name: "extra", type: "number", min: 0, max: 1, step: 0.01, decimals: 3, default: 0.02,
          label: { en: "Overcut, mm", ru: "Перерез, мм" } },
        { name: "tight", type: "choice", values: ["sideways", "skip"], default: "sideways",
          label: { en: "A bone that does not fit", ru: "Кость не влезает" },
          tip: { en: "A wall at the corner is shorter than the bone: dive sideways, along the short wall, by up to the tool radius -- or leave the corner as it is.",
                 ru: "Стенка у угла короче кости: нырнуть в бок, вдоль короткой стенки, не дальше радиуса фрезы -- или оставить угол как есть." } },
    ] },
];

function build(p, tp) {
    var d = tp.tool.diameter;
    var source = tp.source();

    // offset() takes the FULL width: the contour moves by the radius of the tool.
    var contours = tp.side == "on" ? source.contours()
                                   : source.offset(tp.side == "outer" ? d : -d).contours();
    var paths = contours.order();                   // from inside out, by side and direction
    if (p.bones && tp.side != "on") paths = corners(paths, p, tp);
    tp.cutEach(paths);

    // Open lines are followed as they are: there is no side to step to.
    if (tp.side == "on" && !tp.open().empty)
        tp.cutEach(tp.open().merge(tp.glue, true).nearest(tp.start));
    tp.strategy = "profile";
}

// The contours are already in the order and direction of travel.
function corners(lines, p, tp) {
    var r = tp.tool.diameter / 2;
    return lines.map(function (path) {
        var src = path.points, n = src.length, out = [];
        for (var i = 0; i < n; ++i) {
            var c = src[i];
            var a = src[(i + n - 1) % n], b = src[(i + 1) % n];
            var isCorner = path.closed || (i > 0 && i < n - 1);       // ends of an open path are not corners
            var straight = a.bulge == 0 && c.bulge == 0;              // bulge belongs to the segment FROM the vertex
            var dive = isCorner && straight ? relief(a, c, b, r, p, tp) : null;
            if (dive) out.push({ x: c.x, y: c.y, bulge: 0 }, dive);   // reach the corner, dive
            out.push(c);                                              // and come back
        }
        path.points = out;
        return path;
    });
}

function relief(a, c, b, r, p, tp) {
    var ux = c.x - a.x, uy = c.y - a.y, ul = Math.hypot(ux, uy);      // incoming wall
    var vx = b.x - c.x, vy = b.y - c.y, vl = Math.hypot(vx, vy);      // outgoing wall
    if (ul < 1e-9 || vl < 1e-9) return null;
    var fit = r * Math.SQRT1_2;                                       // as the built-in trimming
    var tight = ul < fit || vl < fit;                                 // the bone does not fit
    if (tight && p.tight == "skip") return null;
    ux /= ul; uy /= ul; vx /= vl; vy /= vl;

    var cross = ux * vy - uy * vx;                                    // > 0 -- a left turn
    if (Math.abs(cross) < 1e-9 || (cross > 0) == tp.materialLeft) return null; // only where the path turns AWAY from the part

    var angle = Math.acos(Math.max(-1, Math.min(1, -(ux * vx + uy * vy)))); // between the walls
    var deg = angle * 180 / Math.PI;
    if (deg < p.minAngle - 1e-3 || deg > p.maxAngle + 1e-3) return null;

    var dx, dy, depth;
    if (tight) {
        // Sideways: the short wall goes on past the corner, into the long one. At
        // the end of a narrow slot the two dives make a T.
        var along = ul < vl;                                          // the incoming wall is the short one
        dx = along ? ux : -vx;
        dy = along ? uy : -vy;
        depth = Math.min(r, r / Math.tan(angle / 2));                 // no further than the radius
    } else if (p.shape == "bisector") {
        dx = ux - vx; dy = uy - vy;                                   // to the apex of the corner of the part
        depth = r * (1 / Math.sin(angle / 2) - 1);                    // 90° -> 0.414 r, as the built-in one
    } else {
        dx = p.shape == "wall-in" ? ux : -vx;                         // along a wall, past the corner
        dy = p.shape == "wall-in" ? uy : -vy;
        depth = r / Math.tan(angle / 2);                              // 90° -> r
    }
    var l = Math.hypot(dx, dy);
    depth += p.extra;
    return { x: c.x + dx / l * depth, y: c.y + dy / l * depth, bulge: 0 };
}
