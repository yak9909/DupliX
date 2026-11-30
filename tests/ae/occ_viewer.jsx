// Hidden by 3D Layers in the comp viewer (run_occ_viewer.ps1 sends the steps; AE's main loop draws the viewer between
// them): the Fast (2D) render the viewer asks for must find the 3D layers' textures of its frame.
//   setup: the scene (as occ_cache.jsx), shown in the viewer at full resolution
//   half:  the viewer at half resolution
//   time:  the viewer at frame 10
(function () {
    var outDir = $.getenv("DUPLIX_TEST_DIR");
    var logFile = new File(outDir + "/jsx.log");
    logFile.encoding = "UTF-8";
    function log(s) { logFile.open("a"); logFile.writeln(s); logFile.close(); }
    function tg(L) { return L.property("ADBE Transform Group"); }
    function dx(id) { return "DupliX-" + ("000" + id).slice(-4); }
    var stepFile = new File(outDir + "/step.txt");
    stepFile.open("r");
    var step = stepFile.readln().replace(/^﻿/, "").replace(/\s+$/, "");
    stepFile.close();
    function find(name) {
        for (var i = 1; i <= app.project.numItems; i++)
            if (app.project.item(i).name == name) return app.project.item(i);
        return null;
    }
    try {
        app.beginSuppressDialogs();
        // DUPLIX_OCC_BIG=1 (timing): 1920 x 1080, 300 copies, the front layer moving, motion blur (16 samples)
        var big = $.getenv("DUPLIX_OCC_BIG") == "1";
        if (step == "setup") {
            app.newProject();
            var W = big ? 1920 : 400, H = big ? 1080 : 300;
            var comp = app.project.items.addComp("viewer", W, H, 1, 1, 30);
            comp.layers.addSolid([0.1, 0.1, 0.12], "BG", W, H, 1);
            var front = comp.layers.addSolid([0.85, 0.2, 0.2], "Front", 220, 140, 1);
            front.threeDLayer = true;
            tg(front).property("ADBE Position").setValue([W / 2, H / 2, 0]);
            comp.layers.addCamera("Cam", [W / 2, H / 2]);
            var T = comp.layers.addSolid([0.9, 0.85, 0.3], "Target", 160, 160, 1);
            var fx = T.property("ADBE Effect Parade").addProperty("DupliX");
            fx.property(dx(37)).setValue(2);
            fx.property(dx(2)).setValue(80);
            fx.property(dx(4)).setValue(170);
            fx.property(dx(5)).setValue(120);
            fx.property(dx(6)).setValue(600);
            fx.property(dx(10)).setValue(12);
            fx.property(dx(11)).setValue(20);
            fx.property(dx(40)).setValue(1);
            if (big) {
                fx.property(dx(2)).setValue(300);
                fx.property(dx(4)).setValue(800);
                fx.property(dx(5)).setValue(450);
                fx.property(dx(6)).setValue(1500);
                fx.property(dx(10)).setValue(40);
                fx.property(dx(11)).setValue(90);
                front.property("ADBE Transform Group").property("ADBE Scale").setValue([400, 400, 100]);
                var fp = tg(front).property("ADBE Position");
                fp.setValueAtTime(0, [W / 2 - 300, H / 2, 0]);
                fp.setValueAtTime(1, [W / 2 + 300, H / 2, 0]);
                comp.motionBlur = true;
                comp.motionBlurSamplesPerFrame = 16;
                T.motionBlur = true;
                front.motionBlur = true;
                var cp = tg(comp.layer("Cam")).property("ADBE Position");
                var p0 = cp.value;
                cp.setValueAtTime(0, [p0[0] - 200, p0[1], p0[2]]);
                cp.setValueAtTime(1, [p0[0] + 200, p0[1], p0[2]]);
            }
            comp.openInViewer();
        } else if (step == "half") {
            find("viewer").resolutionFactor = [2, 2];
        } else if (step == "time") {
            find("viewer").time = 10 / 30;
        } else if (step == "full") {
            // (right after setup AE pre-renders the timeline's frames but the viewer had not drawn yet: 11/30)
            find("viewer").resolutionFactor = [1, 1];
        } else if (/^f\d+$/.test(step)) {
            find("viewer").time = Number(step.substring(1)) / 30;  // timing: the viewer at that frame
        } else if (step == "close") {
            app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES);
        }
        log(step + " ok");
    } catch (e) {
        log("EXCEPTION " + String(e.message) + " (line " + String(e.line) + ")");
    }
    var f = new File(outDir + "/step_done_" + step + ".txt");
    f.open("w"); f.writeln("ok"); f.close();
})();
