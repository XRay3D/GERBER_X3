// Outer contour only: cut a part out of its blank and leave its holes alone.
//
// The view of a STEP or DXF model is an area with every through hole in it, and
// Profile goes around the holes too. They are made by Drilling, so here they are
// dropped: what is left is the silhouette, cut around from the outside.
//
// With a finishing pass the laps going down stay away from the part by the allowance,
// and one more lap at the full depth takes it off.

var uses = ["direction", "finish"];

function build(p, tp) {
    var part = tp.source().solid();
    if (part.empty) tp.error("select the area of the part");
    // offset() takes the full width: the wall moves by half of it.
    tp.cutEach(part.offset(tp.tool.diameter + 2 * tp.allowance).contours().order());
    if (tp.allowance > 0) tp.finish(part.offset(tp.tool.diameter).contours().order());
    tp.strategy = "profile";
}
