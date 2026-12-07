// DupliX (Fast (2D)) against DupliX 2: the same comp (1920 x 1080, a camera, a 200 x 200 solid with a ramp) with N copies
// scattered (DupliX: Count and the position ranges; DupliX 2: dx2_perf_script.txt). run_perf.ps1 sends the steps and
// reads the plugins' "prof:" lines (DUPLIX_PROFILE=1).
//   new; build_<case>; view_<case> (shown in the viewer); render_<case> (frames 0..9 to PNG, the time of each in jsx.log)
//   cases: v1_<n>, v2_<n> (n: 200 or 2000), v2_default (a new DupliX 2 as it comes)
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
    function dx(id) { return "DupliX-" + ("000" + id).slice(-4); }
    function dx2(id) { return "DupliX2-" + ("000" + id).slice(-4); }
    var W = 1920, H = 1080;
    function find(name) {
        for (var i = 1; i <= app.project.numItems; i++)
            if (app.project.item(i).name == name) return app.project.item(i);
        return null;
    }
    // name: v1_<n> or v2_<n> (n: 200, 2000; v2 also "default": a new DupliX 2 as it comes), then flags: _cam (the
    // camera moves: every frame is drawn), _op (DupliX 2: each copy's opacity random), _ed (DupliX 2: the editor the
    // script opened stays open; else it closes), _count (DupliX 2: Show Copy Count on)
    function build(name) {
        var v2 = name.indexOf("v2_") == 0, parts = name.split("_"), n = parseInt(parts[1], 10);
        function has(f) { for (var i = 2; i < parts.length; i++) if (parts[i] == f) return true; return false; }
        // one comp at a time: no other comp's renders in this case's numbers (closed first: newProject on a changed
        // project asked where to save it, 12/07)
        if (app.project) app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES);
        app.newProject();
        app.project.bitsPerChannel = 8;
        $.setenv("DUPLIX2_TEST_SCRIPT_CLOSE", has("ed") ? "0" : "1");
        var comp = app.project.items.addComp(name, W, H, 1, 2, 30);
        comp.layers.addSolid([0.1, 0.1, 0.12 + Math.random() * 0.01], "BG", W, H, 1);
        var cam = comp.layers.addCamera("Cam", [W / 2, H / 2]);
        tg(cam).property("ADBE Position").setValue([W / 2 + 200, H / 2 - 100, -2000]);
        if (has("cam")) {
            tg(cam).property("ADBE Position").setValueAtTime(0, [W / 2 - 300, H / 2 - 100, -2000]);
            tg(cam).property("ADBE Position").setValueAtTime(2, [W / 2 + 300, H / 2 - 100, -2000]);
        }
        var T = comp.layers.addSolid([0.9, 0.85, 0.3], "Target", 200, 200, 1);
        var ramp = T.property("ADBE Effect Parade").addProperty("ADBE Ramp");
        ramp.property(1).setValue([0, 0]);
        ramp.property(2).setValue([1, 0.2, 0.1]);
        ramp.property(3).setValue([200, 200]);
        ramp.property(4).setValue([0.1, 0.4, 1]);
        tg(T).property("ADBE Position").setValue([W / 2, H / 2]);
        if (v2) {
            var f2 = T.property("ADBE Effect Parade").addProperty("DupliX2");
            if (n == 200) f2.property(dx2(3)).setValue(41);
            if (n == 2000) f2.property(dx2(3)).setValue(has("op") ? 43 : 42);
            if (has("count")) f2.property(dx2(192)).setValue(1);  // Show Copy Count
        } else {
            var fx = T.property("ADBE Effect Parade").addProperty("DupliX");
            fx.property(dx(37)).setValue(2);  // Fast (2D)
            fx.property(dx(2)).setValue(n);
            fx.property(dx(4)).setValue(800);
            fx.property(dx(5)).setValue(450);
            fx.property(dx(6)).setValue(600);
        }
        comp.openInViewer();
        T.selected = true;  // its Effect Controls are shown (DupliX 2's Overview draws there)
        log("comp " + name + " id " + comp.id);
    }
    try {
        app.beginSuppressDialogs();
        if (step == "new") {
            app.newProject();
            app.project.bitsPerChannel = 8;
            log("gpu accel " + app.project.gpuAccelType);
        } else if (step.indexOf("build_") == 0) {
            build(step.substring(6));
        } else if (step.indexOf("view_") == 0) {
            var c = find(step.substring(5));
            c.openInViewer();
            c.time = 15 / 30;
        } else if (step.indexOf("scrub_") == 0) {
            // scrub_<case>_<frame>: the time moves as when the user drags the time indicator (the viewer and the Effect
            // Controls draw after the script)
            var us = step.lastIndexOf("_"), sc = find(step.substring(6, us));
            sc.time = parseInt(step.substring(us + 1), 10) / 30;
        } else if (step.indexOf("render_") == 0) {
            var name = step.substring(7), comp = find(name), times = [];
            for (var k = 0; k < 10; k++) {
                var f = new File(outDir + "/" + name + "_" + k + ".png");
                $.hiresTimer;
                comp.saveFrameToPng((20 + k) / 30, f);
                for (var w = 0; w < 300 && !f.exists; w++) $.sleep(10);
                times.push(Math.round($.hiresTimer / 100) / 10);
            }
            log("frames " + name + " ms " + times.join(" "));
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
