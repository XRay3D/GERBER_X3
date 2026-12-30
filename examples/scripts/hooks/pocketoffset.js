// Drops the loops of a pocket that are too short to be worth a plunge.
// The name of the file is the name of the operation: this one is for Pocket.

var options = [
    { name: "minLength", type: "number", min: 0, max: 100, step: 0.5, decimals: 1, default: 5,
      label: { en: "Loops from, mm", ru: "Витки от, мм" } },
];

function loops(lines, p, tp) {
    return lines.filter(function (path) { return path.length >= p.minLength; });
}
