// Clears the field around the part: a frame is built around everything selected,
// the parts are subtracted from it, and the rest is a pocket.

var uses = ["direction"];

var options = [
    { name: "margin", type: "number", min: 0.5, max: 100, step: 1, decimals: 1, default: 5,
      label: { en: "Field around the part, mm", ru: "Поле вокруг детали, мм" } },
];

function build(p, tp) {
    var part = tp.source().solid();
    if (part.empty) tp.error("select closed contours");
    var box = part.bounds;
    var frame = geo.region(geo.rectangle(box.left + box.width / 2, box.top + box.height / 2,
                                         box.width + 2 * p.margin, box.height + 2 * p.margin));
    var field = frame.subtract(part);
    // The tool may leave the frame but not touch the part.
    var centre = frame.subtract(part.offset(tp.tool.diameter));
    tp.setPasses(centre.loops(-tp.tool.stepOver).stack());
    tp.area(field);
    tp.strategy = "pocket";
}
