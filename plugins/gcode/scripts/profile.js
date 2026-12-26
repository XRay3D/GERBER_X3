// Profile gcode generation (milling spiral/zigzag + laser + bridges/tabs).
// Requires: common_gcode.js

function generate(file) {
    var depths  = file.getDepths();
    var bridges = file.ext && file.ext.hasBridges;
    forEachTile(file, function(file, pathss) {
        if (file.laser)
            laserTile(file, pathss);
        else if (bridges)
            bridgesTile(file, pathss, depths);
        else
            millingProfileTile(file, pathss, depths);
    }, bridges ? function(file, pathss, from) {
        bridgesTile(file, pathss, file.getFinishDepths(), from);
    } : undefined);
}

// Full-height tabs are crossed at clearance. For lower tabs, on
// passes below the tab top the cutter climbs over each bridge to the tab top
// and comes right back down -- XY feed never stops, no vertical plunges.
// Geometry (pieces, humps, cut discs) comes from C++ via file.ext (Profile::BridgesApi):
//   ext.chain(i, j)  -> [{id, bridge, perimeter}] + startX, startY (entryX, entryY past a leading bridge)
//   ext.split(id)    -> {up, flat, down}   (flat == -1 when the hump is a triangle)
//   ext.reverse(id)  -> id
//   ext.lines(id, perimeter, depth) -> gcode lines (perimeter > 0 && depth != 0: ramp)
// from is set for the finishing pass (see finishingTile): paths from that one on are
// walked one way, lifting between the levels; the start is already milled out.
function bridgesTile(file, pathss, depths, from) {
    var finish = from !== undefined;
    var ext    = file.ext;
    var tabTop = ext.tabTop;
    var spiral = file.spiralRamp && !finish;
    var full = tabTop >= 0;
    var clearance = file.properties.clearence;

    for (var i = finish ? from : 0; i < pathss.length; i++) {
        var paths = pathss[i];
        for (var j = 0; j < paths.length; j++) {
            var path  = paths[j];
            var chain = ext.chain(i, j);
            if (chain.length === 0) continue;

            // Path entirely under a bridge (contour smaller than the cut disc):
            // never go below the tab top, otherwise it's an ordinary piece.
            var passes = depths;
            if (chain.length === 1 && chain[0].bridge) {
                if (full) continue;
                chain[0].bridge = false;
                passes = [];
                for (var d = 0; d < depths.length; d++) {
                    var z = Math.max(depths[d], tabTop);
                    if (passes.length === 0 || passes[passes.length - 1] !== z)
                        passes.push(z);
                }
            }

            // Open path is walked back and forth (zigzag): plunging where the
            // tool already stands is cheaper.
            var open   = !path.closed;
            var zigzag = open && !finish;
            // Skip a full tab at the open end instead of touching Z0 on it.
            if (full && open && chain[0].bridge) {
                chain.shift();
                chain.startX = chain.entryX;
                chain.startY = chain.entryY;
            }
            var reversedChain = null;
            if (zigzag) {
                reversedChain = [];
                for (var k = chain.length - 1; k >= 0; k--)
                    reversedChain.push({ id: ext.reverse(chain[k].id), bridge: chain[k].bridge, perimeter: chain[k].perimeter });
            }

            // One pass: ordinary pieces at depth, bridge pieces as a hump up to
            // the tab top. Down to the level along the first piece (ramp) or by
            // a vertical plunge.
            var millPass = function(chain, depth, ramp) {
                var first = true;
                for (var k = 0; k < chain.length; k++) {
                    var piece = chain[k];
                    if (full && piece.bridge) {
                        // Cross the entire compensated span above the surface.
                        file.endPath();
                        file.z = clearance;
                        appendLines(file, ext.lines(piece.id, 0, 0));
                    } else if (full && k > 0 && chain[k - 1].bridge) {
                        plungeTo(file, depth);
                        appendLines(file, ext.lines(piece.id, 0, 0));
                    } else if (piece.bridge && depth < tabTop) {
                        var hump = ext.split(piece.id);
                        // On an open end the tab runs to the very end of the
                        // path: no ramp on that side, stay at the tab top.
                        if (open && k === 0) {
                            plungeTo(file, tabTop);
                            appendLines(file, ext.lines(hump.up, 0, 0));
                        } else {
                            appendLines(file, ext.lines(hump.up, ext.perimeter(hump.up), tabTop));
                        }
                        if (hump.flat >= 0)
                            appendLines(file, ext.lines(hump.flat, 0, 0));
                        if (open && k === chain.length - 1)
                            appendLines(file, ext.lines(hump.down, 0, 0));
                        else
                            appendLines(file, ext.lines(hump.down, ext.perimeter(hump.down), depth));
                    } else if (first && ramp) {
                        // A closed pass can end at clearance just after a tab.
                        if (full && file.z > 0 && d > 0)
                            plungeTo(file, passes[d - 1]);
                        appendLines(file, ext.lines(piece.id, piece.perimeter, depth));
                    } else {
                        if (first && !ramp)
                            plungeTo(file, depth);
                        appendLines(file, ext.lines(piece.id, 0, 0));
                    }
                    first = false;
                }
            };

            file.startPath(chain.startX, chain.startY);
            var pass = 0;
            for (var d = 0; d < passes.length; d++, pass++) {
                if (finish && d > 0) {
                    if (!full || file.z !== clearance) file.endPath();
                    file.startPath(chain.startX, chain.startY);
                }
                millPass(zigzag && (pass & 1) ? reversedChain : chain, passes[d], spiral);
            }
            if (spiral) // clean up the ramp step, as in millingProfileTile
                millPass(zigzag && (pass & 1) ? reversedChain : chain, passes[passes.length - 1], false);
            if (!full || file.z !== clearance) file.endPath();
        }
    }
}
