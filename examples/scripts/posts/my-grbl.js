// A post for your own machine: grbl with a pause for the spindle to speed up.
// Shown in the settings as "My grbl" together with its option.

var post = {
    name: "My grbl",
    description: "grbl 1.1 with a pause after the start of the spindle",
    extension: "nc",
    comment: ";",
    arcs: "ij",

    format: {
        milling: { linear: "G?X?Y?Z?F?S?", arc: "G?X?Y?I+J+Z?F?S?" },
        laser:   { linear: "G?X?Y?F?S?",   arc: "G?X?Y?I+J+F?S?" },
    },

    options: [
        { name: "pause", type: "number", min: 0, max: 60, step: 0.5, decimals: 1, default: 3,
          label: { en: "Pause for the start, s", ru: "Пауза на разгон, с" } },
    ],

    header: function (ctx) {
        var lines = [";" + ctx.tool.name + ", D" + ctx.tool.diameter.toFixed(2), "G21 G17 G90"];
        if (!ctx.laser) {
            lines.push("M3 S" + ctx.spindleSpeed);
            if (ctx.options.pause > 0) lines.push("G4 P" + ctx.options.pause);
        }
        return lines;
    },
    footer:     ["M5", "M30"],
    spindleOn:  function (ctx) { return "M3 S" + ctx.spindleSpeed; },
    spindleOff: "M5",
    laserOn:    function (ctx, dynamic) { return dynamic ? "M4" : "M3"; },
    laserOff:   "M5",
};
