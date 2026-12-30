// A flange: a disk with holes around a circle and a slot in the center.

var options = [
    { name: "diameter", type: "number", min: 1, max: 1000, step: 1, decimals: 2, default: 40,
      label: { en: "Outer diameter, mm", ru: "Наружный диаметр, мм" } },
    { name: "holes", type: "number", min: 0, max: 100, step: 1, decimals: 0, default: 6,
      label: { en: "Holes", ru: "Отверстий" } },
    { name: "pcd", type: "number", min: 0, max: 1000, step: 0.5, decimals: 2, default: 30,
      label: { en: "Hole circle diameter, mm", ru: "Диаметр окружности отверстий, мм" } },
    { name: "hole", type: "number", min: 0.1, max: 100, step: 0.1, decimals: 2, default: 3.2,
      label: { en: "Hole diameter, mm", ru: "Диаметр отверстия, мм" } },
    { name: "slot", type: "number", min: 0, max: 500, step: 1, decimals: 2, default: 10,
      label: { en: "Slot length, mm", ru: "Длина паза, мм" } },
];

function build(p, sh) {
    sh.circle(0, 0, p.diameter);

    for (var i = 0; i < p.holes; ++i) {
        var c = geo.polar(p.pcd / 2, 360 * i / p.holes);
        sh.circle(c.x, c.y, p.hole);
    }

    if (p.slot > 0) {                     // a slot with rounded ends
        var h = p.slot / 2, r = 2;
        sh.begin(-h, -r)
          .lineTo(h, -r)
          .arcTo(h, r, 1)                 // a counterclockwise semicircle
          .lineTo(-h, r)
          .arcTo(-h, -r, 1)
          .close();
    }
}
