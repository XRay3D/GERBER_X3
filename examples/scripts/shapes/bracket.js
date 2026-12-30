// A bracket made by boolean operations: bodies are united, holes are subtracted,
// and the outline comes out by itself.

var options = [
    { name: "length", type: "number", min: 10, max: 500, step: 5, decimals: 1, default: 60,
      label: { en: "Length, mm", ru: "Длина, мм" } },
    { name: "width", type: "number", min: 5, max: 200, step: 1, decimals: 1, default: 16,
      label: { en: "Width, mm", ru: "Ширина, мм" } },
    { name: "hole", type: "number", min: 0.5, max: 100, step: 0.1, decimals: 2, default: 5.2,
      label: { en: "Hole, mm", ru: "Отверстие, мм" } },
    { name: "slot", type: "bool", default: true,
      label: { en: "Slot in the middle", ru: "Прорезь посередине" } },
];

function build(p, sh) {
    var x = p.length / 2;
    var body = geo.unite(geo.rectangle(0, 0, p.length, p.width),
                         geo.circle(-x, 0, p.width),
                         geo.circle(x, 0, p.width));
    var cut = [geo.circle(-x, 0, p.hole), geo.circle(x, 0, p.hole)];
    if (p.slot) cut.push(geo.rectangle(0, 0, x, p.width / 3));
    sh.add(body.subtract(cut));
}
