// Postprocessor: grblHAL
// See README.md in this folder for the contract.

var post = {
    name: "grblHAL",
    description: "grblHAL (32-bit grbl). Drilling cycles G81/G73, helical turns in one line, M4 dynamic laser power. "
        + "Coolant, tool change, work offset and parking are turned on by the options.",
    extension: "nc",
    comment: ";",
    arcs: "ij",
    arcTolerance: 0.01,
    format: {
        milling: { linear: "G?X?Y?Z?F?S?", arc: "G?X?Y?I+J+Z?F?S?" },
        laser:   { linear: "G?X?Y?Z?F?S?", arc: "G?X?Y?I+J+Z?F?S?" },
    },
    lineNumbers: false,

    // Groups are only the layout of the settings tree: a value comes as
    // ctx.options.<name> whatever group it is in.
    options: [
        { group: { en: "Controller features", ru: "Возможности контроллера" }, options: [
            { name: "drillCycles", type: "bool", default: true,
              label: { en: "Drilling cycles G81, G73", ru: "Циклы сверления G81, G73" },
              tip: { en: "Off: every hole is written with plain G0 and G1 moves.",
                     ru: "Выключено: каждое отверстие пишется обычными ходами G0 и G1." } },
            { name: "helicalTurns", type: "bool", default: true,
              label: { en: "Turns of a helix in one line", ru: "Витки спирали одной строкой" },
              tip: { en: "All turns of a helix go into one G2/G3 with the word P.",
                     ru: "Все витки спирали идут одной командой G2/G3 со словом P." } },
        ] },
        { group: { en: "Spindle", ru: "Шпиндель" }, options: [
            { name: "spindle", type: "choice", values: ["M3", "M4"], default: "M3",
              label: { en: "Rotation", ru: "Вращение" } },
            { name: "spindlePause", type: "number", min: 0, max: 60, step: 0.5, decimals: 1, default: 0,
              label: { en: "Pause for the start, s", ru: "Пауза на разгон, с" } },
        ] },
        { group: { en: "Coolant and air assist", ru: "Охлаждение и обдув" }, options: [
            { name: "coolant", type: "choice", values: ["off", "M7", "M8", "M7 M8"], default: "off",
              label: { en: "Coolant (mill)", ru: "Охлаждение (фреза)" } },
            { name: "airAssist", type: "choice", values: ["off", "M7", "M8"], default: "off",
              label: { en: "Air assist (laser)", ru: "Обдув (лазер)" } },
        ] },
        { group: { en: "Program", ru: "Программа" }, options: [
            { name: "workOffset", type: "choice", default: "off",
              values: ["off", "G54", "G55", "G56", "G57", "G58", "G59", "G59.1", "G59.2", "G59.3"],
              label: { en: "Work offset", ru: "Система координат" } },
            { name: "toolChange", type: "bool", default: false,
              label: { en: "Tool change T… M6", ru: "Смена инструмента T… M6" } },
            { name: "parking", type: "choice", values: ["off", "G28", "G30"], default: "off",
              label: { en: "Parking at the end", ru: "Парковка в конце" } },
            { name: "startLines", type: "text", default: "",
              label: { en: "Lines at the start", ru: "Строки в начале" } },
            { name: "endLines", type: "text", default: "",
              label: { en: "Lines at the end", ru: "Строки в конце" } },
        ] },
    ],

    // How much of a helix goes into one G2/G3: whole turns, their number is P.
    helix: function(ctx) { return ctx.options.helicalTurns ? "turns" : "half"; },

    header: function(ctx) {
        var o = ctx.options;
        // Whatever the previous program or the console left turned on.
        var lines = ["G21 G17 G90", "G94", "G40 G49 G80 G91.1"];
        if (o.workOffset !== "off") lines.push(o.workOffset);
        if (o.toolChange && !ctx.laser) lines.push("T" + ctx.tool.id + " M6");
        if (o.startLines) lines = lines.concat(o.startLines.split("\n"));
        if (ctx.laser) {
            lines.push("M5 S0");
        } else {
            lines.push(post.spindleOn(ctx));
            if (o.spindlePause > 0) lines.push("G4 P" + o.spindlePause);
        }
        var flow = ctx.laser ? o.airAssist : o.coolant;
        if (flow !== "off") lines = lines.concat(flow.split(" ")); // M7 and M8 do not share a line
        return lines;
    },
    footer: function(ctx) {
        var o = ctx.options;
        var lines = [ctx.laser ? "M5 S0" : "M5"];
        if ((ctx.laser ? o.airAssist : o.coolant) !== "off") lines.push("M9");
        // Up first, then aside; zero relative words -- straight there.
        if (o.parking !== "off")
            lines.push("G91 " + o.parking + " Z0", "G91 " + o.parking + " X0 Y0", "G90");
        if (o.endLines) lines = lines.concat(o.endLines.split("\n"));
        lines.push("M2");
        return lines;
    },
    spindleOn:  function(ctx) { return ctx.options.spindle + " S" + ctx.spindleSpeed; },
    spindleOff: "M5",
    laserOn:    function(ctx, dynamic) { return dynamic ? "M4" : "M3"; },
    laserOff:   "M5",

    // G81 -- one pass, G73 -- several passes with a short hop that breaks the chip.
    // G83 is not used: grblHAL goes back into the hole at the working feed, so the
    // full retract stays as rapid moves.
    drill: function(ctx, holes) {
        var pecks = holes.depths.length > 1;
        if (!ctx.options.drillCycles || (pecks && holes.fullRetract)) return null;
        var lines = holes.points.map(function(point) { return "X" + point.x + "Y" + point.y; });
        lines[0] = "G98" + (pecks ? "G73" : "G81") + lines[0]
            + "Z" + holes.depths[holes.depths.length - 1] + "R" + holes.retract
            + (pecks ? "Q" + holes.peck : "") + "F" + holes.feed;
        lines.push("G80");
        return lines;
    },
};
