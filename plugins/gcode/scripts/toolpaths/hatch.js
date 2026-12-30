// Zigzag fill at an angle with a pass along the walls.

var uses = ["side", "direction"];

var options = [
    { name: "step", type: "number", min: 0, max: 100, step: 0.1, decimals: 3, default: 0,
      label: { en: "Step, mm", ru: "Шаг, мм" },
      tip: { en: "Distance between the strokes; 0 -- the stepover of the tool.",
             ru: "Расстояние между строками; 0 -- шаг из инструмента." } },
    { name: "angle", type: "number", min: -180, max: 180, step: 5, decimals: 1, default: 45,
      label: { en: "Angle, °", ru: "Угол, °" } },
    { name: "walls", type: "choice", values: ["off", "first", "last"], default: "last",
      label: { en: "Pass along the walls", ru: "Обход по контуру" } },
];

function build(p, tp) {
    if (tp.side == "on") tp.error("a fill needs a side: outside or inside");
    var d = tp.tool.diameter;
    var step = p.step > 0 ? p.step : tp.tool.stepOver;
    var source = tp.source();
    // Outside the field is wider than the tool, or it would not fit around the part.
    var pockets = tp.side == "outer" ? source.cutouts(d + 1) : source.bodies();

    var rows = geo.lines(), walls = geo.lines();
    pockets.forEach(function (body) {
        var pocket = body.offset(-d);              // where the tool centre may go
        if (pocket.empty) return;
        rows.add(pocket.zigzag(step, p.angle));
        if (p.walls != "off") walls.add(pocket.contours());
    });

    rows = rows.merge(tp.weld).nearest(tp.start);
    walls = walls.nearest(tp.start).direction();
    if (p.walls == "first") tp.cut(walls);
    tp.cut(rows);
    if (p.walls == "last") tp.cut(walls);
    tp.strategy = "raster";
}
