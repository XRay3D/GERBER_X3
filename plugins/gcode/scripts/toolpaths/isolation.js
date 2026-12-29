// Isolation routing: several passes around the selected copper, each one
// further from it.

var uses = ["direction"];

var options = [
    { name: "passes", type: "number", min: 1, max: 20, decimals: 0, default: 2,
      label: { en: "Passes", ru: "Проходы" } },
    { name: "overlap", type: "number", min: 0, max: 90, step: 5, decimals: 0, default: 20,
      label: { en: "Overlap, %", ru: "Перекрытие, %" },
      tip: { en: "How much a pass overlaps the previous one.", ru: "На сколько проход перекрывает предыдущий." } },
];

function build(p, tp) {
    var copper = tp.source();
    var d = tp.tool.diameter;
    var step = d * (1 - p.overlap / 100);
    // offset() takes the FULL width: the contour moves by half of it, so the tool
    // centre of the first pass is one radius away from the copper.
    for (var i = 0; i < p.passes; ++i)
        tp.cutEach(copper.offset(d + 2 * step * i).contours().order());
    tp.strategy = "profile";
}
