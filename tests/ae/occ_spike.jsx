// Spike (11/30, the user: Fast (2D) copies cut by the 3D layers in front of them). Two comps of the same scene:
// nm (3D Layers mode: AE draws the copies as real 3D, the answer) and fm (Fast (2D) on a 2D layer in its initial
// state, as tests/ae/fast_mode.jsx). A red 3D solid "Front" stands among the copies (some nearer, some farther), a blue
// "Back" behind them. Frame 0 of both as PNG (run_occ_spike.ps1 compares them, with and without DUPLIX_OCCLUDE).
// The plugin's log (DUPLIX_OCC_TRACE=1) tells when classic 3D asks each texture and when the Fast render runs.
(function () {
    var outDir = $.getenv("DUPLIX_TEST_DIR");
    var logFile = new File(outDir + "/jsx.log");
    logFile.encoding = "UTF-8";
    function log(s) { logFile.open("a"); logFile.writeln(s); logFile.close(); }
    function tg(L) { return L.property("ADBE Transform Group"); }
    function dx(id) { return "DupliX-" + ("000" + id).slice(-4); }
    try {
        app.beginSuppressDialogs();
        // DUPLIX_OCC_BIG=1: 1920 x 1080, 300 copies, 3 frames of Fast only (the time; the plugin logs each draw)
        var big = $.getenv("DUPLIX_OCC_BIG") == "1";
        var W = big ? 1920 : 400, H = big ? 1080 : 300;
        function build(name, fast) {
            var comp = app.project.items.addComp(name, W, H, 1, 1, 30);
            comp.layers.addSolid([0.1, 0.1, 0.12], "BG", W, H, 1);
            var k = W / 400;  // the scene grown with the comp
            var back = comp.layers.addSolid([0.2, 0.3, 0.6], "Back", 300 * k, 200 * k, 1);
            back.threeDLayer = true;
            tg(back).property("ADBE Position").setValue([W / 2, H / 2, 700 * k]);
            var front = comp.layers.addSolid([0.8, 0.2, 0.2], "Front", 140 * k, 90 * k, 1);
            front.threeDLayer = true;
            tg(front).property("ADBE Position").setValue([W / 2, H / 2, 0]);
            tg(front).property("ADBE Rotate Y").setValue(30);
            var cam = comp.layers.addCamera("Cam", [W / 2, H / 2]);
            tg(cam).property("ADBE Position").setValue([W / 2 - 80 * k, H / 2 - 90 * k, -700 * k]);
            var T = comp.layers.addSolid([0.9, 0.9, 0.3], "Target", 40 * k, 40 * k, 1);
            T.threeDLayer = !fast;
            var fx = T.property("ADBE Effect Parade").addProperty("DupliX");
            fx.property(dx(37)).setValue(fast ? 2 : 1);  // Render Mode
            fx.property(dx(2)).setValue(big ? 300 : 40);  // count
            fx.property(dx(3)).setValue(7);               // seed
            fx.property(dx(4)).setValue(160 * k);         // position ranges
            fx.property(dx(5)).setValue(110 * k);
            fx.property(dx(6)).setValue(500 * k);
            return comp;
        }
        var comps = big ? [build("fm_occ", true)] : [build("nm_occ", false), build("fm_occ", true)];
        for (var i = 0; i < comps.length; i++)
            for (var fr = 0; fr < (big ? 3 : 1); fr++) {
                var png = new File(outDir + "/" + comps[i].name + (fr ? "_" + fr : "") + ".png");
                var t0 = new Date().getTime();
                comps[i].saveFrameToPng(fr / 30, png);
                for (var q = 0; q < 200 && !png.exists; q++) $.sleep(25);
                log(comps[i].name + " frame " + fr + " png " + png.exists + " " + (new Date().getTime() - t0) + " ms");
            }
        app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES);  // else AE asks where to save it when it is closed
        log("done");
    } catch (e) {
        log("EXCEPTION " + String(e.message) + " (line " + String(e.line) + ")");
    }
})();
