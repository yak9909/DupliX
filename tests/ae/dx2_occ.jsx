// DupliX 2's Hidden by 3D Layers in other scenes than dx2_fast_match's case 7 (the user, 12/07: "it did not hide").
// run_dx2_occ.ps1 sends the steps; each comp is case 7's scene (a red 3D plane turned 30 degrees through the one copy,
// DupliX 2 seed 19 of dx2_fast_match_script.txt) with one thing changed. The plugin logs (DUPLIX_OCC_TRACE=1) say per
// comp id how many 3D layers it read, textures it kept and occluders it drew with; jsx.log maps the names to ids.
//   build_<name>: that comp (its editor script runs in the idle hook after); view_<name>: shown in the viewer;
//   half_<name>: the viewer at half resolution; png: every comp to <name>.png
(function () {
    var outDir = $.getenv("DUPLIX_TEST_DIR");
    var logFile = new File(outDir + "/jsx.log");
    logFile.encoding = "UTF-8";
    function log(s) { logFile.open("a"); logFile.writeln(s); logFile.close(); }
    var stepFile = new File(outDir + "/step.txt");
    stepFile.open("r");
    var step = stepFile.readln().replace(/^﻿/, "").replace(/\s+$/, "");
    stepFile.close();
    function tg(L) { return L.property("ADBE Transform Group"); }
    function dx2(id) { return "DupliX2-" + ("000" + id).slice(-4); }
    var W = 400, H = 300;
    // a colour of this run's own (no frame from AE's disk cache), the same for every comp of the run (self3d_ref)
    var tintFile = new File(outDir + "/tint.txt");
    if (step == "new") { tintFile.open("w"); tintFile.writeln(String((new Date().getTime() % 997) / 99700)); tintFile.close(); }
    tintFile.open("r");
    var tint = parseFloat(tintFile.readln());
    tintFile.close();
    function find(name) {
        for (var i = 1; i <= app.project.numItems; i++)
            if (app.project.item(i).name == name) return app.project.item(i);
        return null;
    }
    function front(comp, v, name, x) {
        var L;
        if (v == "text") {
            L = comp.layers.addText("OCCLUDE");
            var td = L.property("ADBE Text Properties").property("ADBE Text Document");
            var d = td.value;
            d.fontSize = 90;
            d.fillColor = [0.85, 0.2, 0.2];
            td.setValue(d);
        } else if (v == "shape") {
            L = comp.layers.addShape();
            var g = L.property("ADBE Root Vectors Group");
            g.addProperty("ADBE Vector Shape - Rect").property("ADBE Vector Rect Size").setValue([220, 140]);
            g.addProperty("ADBE Vector Graphic - Fill").property("ADBE Vector Fill Color").setValue([0.85, 0.2, 0.2]);
        } else {
            L = comp.layers.addSolid([0.85, 0.2, 0.2], name || "Front", 220, 140, 1);
        }
        L.threeDLayer = true;
        tg(L).property("ADBE Position").setValue([x || W / 2, H / 2, 0]);
        tg(L).property("ADBE Rotate Y").setValue(30);
        if (v == "fx") L.property("ADBE Effect Parade").addProperty("ADBE Fill").property("ADBE Fill-0002").setValue([0.2, 0.3, 0.9]);
        return L;
    }
    // v: base, above, self3d, self3d_ref, mid2d, text, shape, fx, nocam, two, precomp, move, r<k> (the comp's renderer
    // k of comp.renderers)
    function build(v) {
        var comp = app.project.items.addComp(v, W, H, 1, 1, 30);
        comp.layers.addSolid([0.1, 0.1, 0.12 + tint], "BG", W, H, 1);
        if (v == "precomp") {
            var inner = app.project.items.addComp("inner", 220, 140, 1, 1, 30);
            inner.layers.addSolid([0.85, 0.2, 0.2], "Red", 220, 140, 1);
            var P = comp.layers.add(inner);
            P.threeDLayer = true;
            tg(P).property("ADBE Position").setValue([W / 2, H / 2, 0]);
            tg(P).property("ADBE Rotate Y").setValue(30);
        } else if (v != "above") {
            var F = front(comp, v);
            if (v == "two") front(comp, "solid", "Front2", W / 2 + 60);
            if (v == "move") {  // a texture of another frame would cut at the other place
                tg(F).property("ADBE Position").setValueAtTime(0, [W / 2 - 80, H / 2, 0]);
                tg(F).property("ADBE Position").setValueAtTime(1, [W / 2 + 80, H / 2, 0]);
            }
        }
        if (v == "mid2d") comp.layers.addSolid([0.2, 0.8, 0.3], "Mid2D", 40, 40, 1).property("ADBE Transform Group").property("ADBE Position").setValue([30, 30]);
        if (v != "nocam") {
            var cam = comp.layers.addCamera("Cam", [W / 2, H / 2]);
            tg(cam).property("ADBE Position").setValue([120, 60, -700]);
            tg(cam).property("ADBE Anchor Point").setValue([230, 170, 100]);
        }
        var T = comp.layers.addSolid([0.9, 0.85, 0.3], "Target", 160, 120, 1);
        var ramp = T.property("ADBE Effect Parade").addProperty("ADBE Ramp");
        ramp.property(1).setValue([0, 0]);
        ramp.property(2).setValue([1, 0.2, 0.1]);
        ramp.property(3).setValue([160, 120]);
        ramp.property(4).setValue([0.1, 0.4, 1]);
        tg(T).property("ADBE Position").setValue([W / 2, H / 2]);
        if (v == "self3d" || v == "self3d_ref") T.threeDLayer = true;
        // self3d_ref: the layer itself, cut by AE (the one copy of seed 19 is where the layer is: the same picture)
        if (v != "self3d_ref") {
            var f2 = T.property("ADBE Effect Parade").addProperty("DupliX2");
            f2.property(dx2(106)).setValue(1);  // Hidden by 3D Layers
            f2.property(dx2(3)).setValue(19);   // Random Seed: one copy where the layer is
        }
        if (v == "above") { var A = front(comp, "solid"); A.moveToBeginning(); }
        if (/^r\d+$/.test(v)) {
            var k = parseInt(v.substring(1), 10);
            comp.renderer = comp.renderers[k];
        }
        log("comp " + v + " id " + comp.id + " renderer " + comp.renderer + " (of " + comp.renderers.join(", ") + ")" +
            " layers " + (function () { var s = []; for (var i = 1; i <= comp.numLayers; i++) s.push(comp.layer(i).name + (comp.layer(i).threeDLayer ? "(3D)" : "")); return s.join(" / "); })());
        comp.openInViewer();
    }
    try {
        app.beginSuppressDialogs();
        if (step == "new") {
            app.newProject();
            app.project.bitsPerChannel = 8;
            log("gpu accel " + app.project.gpuAccelType + ", available " + app.availableGPUAccelTypes.join(", "));
            var probe = app.project.items.addComp("probe", 10, 10, 1, 1, 30);
            log("renderers " + probe.renderers.join(", ") + ", new comp's " + probe.renderer);
            probe.remove();
        } else if (step == "gpu_on" || step == "gpu_off") {
            var t = step == "gpu_on" ? GpuAccelType.CUDA : GpuAccelType.SOFTWARE;
            app.project.gpuAccelType = t;
            log("gpu accel now " + app.project.gpuAccelType);
        } else if (step.indexOf("build_") == 0) {
            build(step.substring(6));
        } else if (step.indexOf("view_") == 0) {
            var c = find(step.substring(5));
            c.resolutionFactor = [1, 1];
            c.openInViewer();
            c.time = 1 / 30;
        } else if (step.indexOf("half_") == 0) {
            find(step.substring(5)).resolutionFactor = [2, 2];
        } else if (step.indexOf("png_") == 0) {
            var n = step.substring(4), f = new File(outDir + "/" + n + ".png");
            find(n).saveFrameToPng(0, f);
            for (var w = 0; w < 100 && !f.exists; w++) $.sleep(100);
        } else if (step == "close") {
            app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES);
        }
        log(step + " ok");
    } catch (e) {
        log(step + " EXCEPTION " + String(e.message) + " (line " + String(e.line) + ")");
    }
    var df = new File(outDir + "/step_done_" + step + ".txt");
    df.open("w"); df.writeln("ok"); df.close();
})();
