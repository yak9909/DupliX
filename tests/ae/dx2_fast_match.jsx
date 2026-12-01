// DupliX 2 draws as DupliX's Fast (2D) (the user, 12/01: all of DupliX's Fast (2D) in DupliX 2). Each case: comp v1_<i>
// with DupliX (Fast (2D), one copy, the World Transform turning and moving it) and comp v2_<i> with DupliX 2 (one
// element turned and moved the same, dx2_fast_match_script.txt, seed 11 + i), the same moved camera and Source (a
// solid with Gradient Ramp before the effect). run_dx2_fast_match.ps1 compares the two PNGs.
// Steps (step.txt): case<i> builds case i (its DupliX 2 editor script runs in the idle hook after), render saves all.
(function () {
    var outDir = $.getenv("DUPLIX_TEST_DIR");
    var logFile = new File(outDir + "/jsx.log");
    logFile.encoding = "UTF-8";
    function log(s) { logFile.open("a"); logFile.writeln(s); logFile.close(); }
    var stepFile = new File(outDir + "/step.txt");
    stepFile.open("r");
    var step = stepFile.readln().replace(/^﻿/, "").replace(/\s+$/, "");
    stepFile.close();
    function done() {
        var f = new File(outDir + "/step_done_" + step + ".txt");
        f.open("w"); f.writeln("ok"); f.close();
    }
    function tg(L) { return L.property("ADBE Transform Group"); }
    function dx(id) { return "DupliX-" + ("000" + id).slice(-4); }
    function dx2(id) { return "DupliX2-" + ("000" + id).slice(-4); }
    var W = 400, H = 300, WPOS = 17, WROT = 20;
    var cases = [
        {pos: [0, -10, 0], rot: [25, -30, 10]},
        {pos: [40, 20, -150], rot: [0, 60, 0]},
        {pos: [-60, 30, 300], rot: [-40, 0, 0]},
        {pos: [0, 0, 0], rot: [10, 20, 30]},
        // DupliX 2 on both sides, a Source on Layer 1: v1 one Source (seed 15), v2 two side by side in one image (16)
        {layer: true},
        // Canvas = Fit Copies: the copy outside the comp-sized frame, the layer at 50% (2D) so the grown drawing shows
        {pos: [330, 40, 0], rot: [0, 0, 20], canvas: true, seed: 17},
        // motion blur: X moves from -150 to 150 over a second (DupliX's World Position X, DupliX 2's M1), frame 10 with
        // the comp's and the layer's Motion Blur on (shutter 180, phase -90, 16 samples)
        {pos: [0, 0, 0], rot: [0, 0, 15], mb: true, seed: 18, t: 10 / 30},
        // Hidden by 3D Layers: a red 3D plane turned 30 degrees through the copy (under the effect's layer)
        {pos: [0, 0, 0], rot: [0, 0, 0], occlude: true, seed: 19}
    ];
    // a colour of its own on every run: the same frame again comes from AE's disk cache with no render (12/01)
    var tint = (new Date().getTime() % 997) / 99700;
    function find(name) {
        for (var i = 1; i <= app.project.numItems; i++)
            if (app.project.item(i).name == name) return app.project.item(i);
        return null;
    }
    function build(i, v2) {
        var c = cases[i];
        var comp = app.project.items.addComp((v2 ? "v2_" : "v1_") + i, W, H, 1, 1, 30);
        comp.layers.addSolid([0.1, 0.1, 0.12 + tint], "BG", W, H, 1);
        if (c.occlude) {
            var front = comp.layers.addSolid([0.85, 0.2, 0.2], "Front", 220, 140, 1);
            front.threeDLayer = true;
            tg(front).property("ADBE Position").setValue([W / 2, H / 2, 0]);
            tg(front).property("ADBE Rotate Y").setValue(30);
        }
        var cam = comp.layers.addCamera("Cam", [W / 2, H / 2]);
        tg(cam).property("ADBE Position").setValue([120, 60, -700]);
        tg(cam).property("ADBE Anchor Point").setValue([230, 170, 100]);  // point of interest
        var T = comp.layers.addSolid([0.9, 0.85, 0.3], "Target", 160, 120, 1);
        var ramp = T.property("ADBE Effect Parade").addProperty("ADBE Ramp");
        ramp.property(1).setValue([0, 0]);      // start of ramp
        ramp.property(2).setValue([1, 0.2, 0.1]);
        ramp.property(3).setValue([160, 120]);  // end of ramp
        ramp.property(4).setValue([0.1, 0.4, 1]);
        tg(T).property("ADBE Position").setValue([W / 2, H / 2]);
        if (c.layer) {
            // another Source: a 100 x 140 solid with a ramp of other colours, switched off (only read through Layer 1)
            var L1 = comp.layers.addSolid([0.3, 0.9, 0.4], "Src", 100, 140, 1);
            var r1 = L1.property("ADBE Effect Parade").addProperty("ADBE Ramp");
            r1.property(1).setValue([0, 0]);
            r1.property(2).setValue([0.2, 1, 0.3]);
            r1.property(3).setValue([100, 140]);
            r1.property(4).setValue([1, 0.9, 0.1]);
            L1.enabled = false;
            var f3 = T.property("ADBE Effect Parade").addProperty("DupliX2");
            f3.property(dx2(59)).setValue(L1.index);  // Layer 1
            f3.property(dx2(3)).setValue(v2 ? 16 : 15);
        } else if (v2) {
            var f2 = T.property("ADBE Effect Parade").addProperty("DupliX2");
            if (c.canvas) f2.property(dx2(105)).setValue(2);  // Canvas: Fit Copies
            if (c.occlude) f2.property(dx2(106)).setValue(1);  // Hidden by 3D Layers
            f2.property(dx2(3)).setValue(c.seed || 11 + i);  // Random Seed: the editor script of this case
        } else {
            var fx = T.property("ADBE Effect Parade").addProperty("DupliX");
            fx.property("DupliX-0037").setValue(2);  // Fast (2D)
            fx.property("DupliX-0002").setValue(1);
            for (var k = 0; k < 3; k++) { fx.property(dx(4 + k)).setValue(0); fx.property(dx(7 + k)).setValue(0); }
            fx.property("DupliX-0010").setValue(100); fx.property("DupliX-0011").setValue(100);
            fx.property("DupliX-0012").setValue(100); fx.property("DupliX-0013").setValue(100);
            for (var j = 0; j < 3; j++) {
                fx.property(dx(WPOS + j)).setValue(c.pos[j]);
                fx.property(dx(WROT + j)).setValue(c.rot[j]);
            }
            if (c.canvas) fx.property(dx(39)).setValue(2);  // Canvas: Fit Copies
            if (c.occlude) fx.property(dx(40)).setValue(1);  // Hidden by 3D Layers
        }
        // after Fast (2D) is on (switching it moves the layer's transform into DupliX's World Transform)
        if (c.canvas) tg(T).property("ADBE Scale").setValue([50, 50]);
        if (c.mb) {
            var fxs = T.property("ADBE Effect Parade");
            var px = v2 ? fxs.property(2).property(dx2(5)) : fxs.property(2).property(dx(WPOS));
            px.setValueAtTime(0, -150);
            px.setValueAtTime(1, 150);
            comp.motionBlur = true;
            T.motionBlur = true;
        }
        comp.openInViewer();
    }
    try {
        app.beginSuppressDialogs();
        if (step == "case0") {
            app.newProject();
            // 8 bpc: a new project takes the last one's depth (after a 32 bpc test its PNGs came out dark, 12/01)
            app.project.bitsPerChannel = 8;
        }
        if (step.indexOf("case") == 0) {
            var i = parseInt(step.substring(4), 10);
            build(i, false);
            build(i, true);
            log(step + " ok");
        } else if (step == "render") {
            for (var n = 0; n < cases.length; n++)
                for (var v = 1; v <= 2; v++) {
                    var f = new File(outDir + "/v" + v + "_" + n + ".png");
                    find("v" + v + "_" + n).saveFrameToPng(cases[n].t || 0, f);
                    for (var t = 0; t < 100 && !f.exists; t++) $.sleep(100);
                }
            log("render ok");
        }
    } catch (e) {
        log("EXCEPTION " + String(e.message) + " (line " + String(e.line) + ")");
    }
    done();
})();
