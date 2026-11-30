// Hidden by 3D Layers (the user, 11/30): when only a 3D layer's pixels change (an effect added to it), the Fast (2D)
// layer is drawn again: its copies behind that layer take the layer's new colour. In one AE session:
//   a.png    frame 0 with a red "Front" in front of some copies
//   b.png    frame 0 again after a green Fill effect was added to Front (AE must not reuse the Fast layer's frame)
//   ref.png  the same scene built with the green Fill from the start
// run_occ_cache.ps1 compares them (b must be ref, not a).
(function () {
    var outDir = $.getenv("DUPLIX_TEST_DIR");
    var logFile = new File(outDir + "/jsx.log");
    logFile.encoding = "UTF-8";
    function log(s) { logFile.open("a"); logFile.writeln(s); logFile.close(); }
    function tg(L) { return L.property("ADBE Transform Group"); }
    function dx(id) { return "DupliX-" + ("000" + id).slice(-4); }
    function png(comp, name) {
        var f = new File(outDir + "/" + name + ".png");
        comp.saveFrameToPng(0, f);
        for (var k = 0; k < 200 && !f.exists; k++) $.sleep(25);
        log(name + " " + f.exists);
    }
    function addFill(layer) {
        var fill = layer.property("ADBE Effect Parade").addProperty("ADBE Fill");
        fill.property("ADBE Fill-0002").setValue([0.2, 0.8, 0.3, 1]);
    }
    function build(name, green) {
        var W = 400, H = 300;
        var comp = app.project.items.addComp(name, W, H, 1, 1, 30);
        comp.layers.addSolid([0.1, 0.1, 0.12], "BG", W, H, 1);
        var front = comp.layers.addSolid([0.85, 0.2, 0.2], "Front", 220, 140, 1);
        front.threeDLayer = true;
        tg(front).property("ADBE Position").setValue([W / 2, H / 2, 0]);
        tg(front).property("ADBE Opacity").setValue(60);  // the copies behind show through it, in its colour
        if (green) addFill(front);
        comp.layers.addCamera("Cam", [W / 2, H / 2]);
        var T = comp.layers.addSolid([0.9, 0.85, 0.3], "Target", 160, 160, 1);
        var fx = T.property("ADBE Effect Parade").addProperty("DupliX");
        fx.property(dx(37)).setValue(2);   // Fast (2D)
        fx.property(dx(2)).setValue(80);
        fx.property(dx(3)).setValue(7);
        fx.property(dx(4)).setValue(170);
        fx.property(dx(5)).setValue(120);
        fx.property(dx(6)).setValue(600);
        fx.property(dx(10)).setValue(12);
        fx.property(dx(11)).setValue(20);
        fx.property(dx(40)).setValue(1);   // Hidden by 3D Layers
        return comp;
    }
    try {
        app.beginSuppressDialogs();
        app.newProject();
        app.project.bitsPerChannel = 8;
        var c = build("cache", false);
        png(c, "a");
        addFill(c.layer("Front"));
        png(c, "b");
        png(build("cache_ref", true), "ref");
        app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES);
        log("done");
    } catch (e) {
        log("EXCEPTION " + String(e.message) + " (line " + String(e.line) + ")");
    }
})();
