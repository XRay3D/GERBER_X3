// Outer contour only: cut a part out of its blank and leave its holes alone.
//
// The view of a STEP or DXF model is an area with every through hole in it, and
// Profile goes around the holes too. They are made by Drilling, so here they are
// dropped: what is left is the silhouette, cut around from the outside.

var uses = ["direction"];

function build(p, tp) {
    var part = tp.source().solid();
    if (part.empty) tp.error("select the area of the part");
    tp.cutEach(part.offset(tp.tool.diameter).contours().order());
    tp.strategy = "profile";
}
