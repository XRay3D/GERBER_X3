// Pocket by offset loops -- the same chain of steps as the built-in Pocket
// Offset toolpath with one tool and no finishing pass: it is here to show how a
// built-in toolpath reads when written as a script.

var uses = ["side", "direction"];

function build(p, tp) {
    if (tp.side == "on") tp.error("a pocket needs a side: outside or inside");
    var source = tp.source();
    var d = tp.tool.diameter;

    // Outside: first a lap around the part, and the fill starts behind the strip
    // it has swept.
    var lap = tp.side == "outer" ? source.outline() : { loops: geo.lines(), swept: geo.region(), keepOut: geo.region() };
    var result = lap.loops, cutArea = lap.swept, forbidden = lap.keepOut;

    var bodies = source.pocketBodies(tp.side);
    var fill = geo.lines();
    if (forbidden.empty) {
        bodies.forEach(function (body) { fill.add(body.innerLoops()); });
    } else {
        // The lap has cut the field: hair-thin scraps are left at its strip.
        tp.fillArea(bodies, forbidden, d / 4).bodies().forEach(function (part) {
            fill.add(part.loops(-tp.tool.stepOver));
        });
    }

    if (!fill.empty) {
        cutArea = cutArea.unite(fill.offset(d));
        result.add(fill);
    }

    tp.setPasses(result.stack());     // nested loops -- one plunge, from inside out
    tp.area(cutArea);                 // what is cleared: shown on the scene, used to link loops at depth
    tp.strategy = "pocket";
}
