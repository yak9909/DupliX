// DupliX 2: the macros' names on their rows in the Effect Controls, next to other effects (run_dx2_rownames.ps1).
// Steps (step.txt): setup  one layer with Fill, DupliX 2 "A", Slider Control, DupliX 2 "B" (Random Seed 5: the test
//                          script gives it the Circle preset, other macro names), Transform; the Effect Controls open
//                   check  expressions naming "M3" on both read their values
//                   edit   B renamed, moved first, A deleted and the deletion undone; the Effect Controls again
//                   rename A's Random Seed 6: the test script gives A the Circle preset (the panel stays open)
//                   final  the expressions again
// DupliX (1) sits among them too (the other effect of ours that hooks AE).
(function () {
    var outDir = $.getenv("DUPLIX_TEST_DIR");
    var logFile = new File(outDir + "/jsx.log");
    logFile.encoding = "UTF-8";
    function log(s) { logFile.open("a"); logFile.writeln(s); logFile.close(); }
    var sf = new File(outDir + "/step.txt");
    sf.open("r"); var step = sf.readln(); sf.close();
    function comp() {
        for (var i = 1; i <= app.project.numItems; i++) if (app.project.item(i).name === "R") return app.project.item(i);
        return null;
    }
    function openEcw(c) {
        var s = c.layer("S");
        c.openInViewer();
        for (var i = 1; i <= c.numLayers; i++) c.layer(i).selected = false;
        s.selected = true;
        var id = app.findMenuCommandId("Effect Controls");
        if (id) app.executeCommand(id);
    }
    function exprs(tag) {
        var c = comp();
        var names = ["A", "B2"];
        for (var i = 0; i < names.length; i++) {
            var l = c.layer("E" + i);
            l.property("Opacity").expression = 'thisComp.layer("S").effect("' + names[i] + '")("M3")';
            log(tag + " " + names[i] + " expr error [" + l.property("Opacity").expressionError + "] value " + l.property("Opacity").valueAtTime(0, false));
        }
        var fx = c.layer("S").property("ADBE Effect Parade");
        var order = [];
        for (var k = 1; k <= fx.numProperties; k++) order.push(fx.property(k).name);
        log(tag + " effects: " + order.join(", "));
    }
    try {
        app.beginSuppressDialogs();
        if (step === "setup") {
            app.newProject();
            var c = app.project.items.addComp("R", 400, 300, 1, 2, 30);
            c.layers.addSolid([0, 0, 1], "E1", 40, 40, 1, 2);
            c.layers.addSolid([0, 1, 0], "E0", 40, 40, 1, 2);
            var s = c.layers.addSolid([1, 0, 0], "S", 40, 40, 1, 2);
            var p = s.property("ADBE Effect Parade");
            p.addProperty("ADBE Fill");
            p.addProperty("DupliX");  // DupliX (1): the other effect of ours that hooks AE
            var a = p.addProperty("DupliX2");
            a.name = "A";
            p.addProperty("ADBE Slider Control");
            var b = p.addProperty("DupliX2");
            b.name = "B";
            p.addProperty("ADBE Geometry2");
            b = c.layer("S").property("ADBE Effect Parade").property("B");
            b.property("Random Seed").setValue(5);  // the test script: the Circle preset (queued, written when idle)
            openEcw(c);
            log("setup ok");
        } else if (step === "check") {
            var c2 = comp();
            c2.layer("S").property("ADBE Effect Parade").property("B").name = "B2";
            exprs("check");
            openEcw(c2);
        } else if (step === "edit") {
            var c3 = comp();
            var p3 = c3.layer("S").property("ADBE Effect Parade");
            p3.property("B2").moveTo(1);
            p3.property("A").remove();
            app.executeCommand(16);  // Undo: A is back
            openEcw(c3);
            log("edit ok");
        } else if (step === "top") {
            // B2 is first now: the Effect Controls shown afresh from the top (another layer's, then S's). AE scrolls
            // them to what an undo brings back (A); with the macros' sliders closed nothing else brought B2's rows
            // into the short panel of the test's AE (12/08)
            var c4 = comp();
            for (var i4 = 1; i4 <= c4.numLayers; i4++) c4.layer(i4).selected = false;
            c4.layer("E0").selected = true;
            var id4 = app.findMenuCommandId("Effect Controls");
            if (id4) app.executeCommand(id4);
            openEcw(c4);
            log("top ok");
        } else if (step === "rename") {
            // A's graph changes while the Effect Controls stay open (the test script: Circle on seed 6): its rows
            // must be drawn again with the new names
            // A first and the panel shown again, so A's rows are in the test AE's short panel (top: 12/08)
            var c5 = comp();
            c5.layer("S").property("ADBE Effect Parade").property("A").moveTo(1);
            openEcw(c5);
            c5.layer("S").property("ADBE Effect Parade").property("A").property("Random Seed").setValue(6);
            log("rename ok");
        } else if (step === "final") {
            exprs("final");
            app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES);
            log("done");
        }
    } catch (e) {
        log("EXCEPTION " + String(e.message) + " (line " + String(e.line) + ")");
    }
    var f = new File(outDir + "/step_done_" + step + ".txt");
    f.open("w"); f.writeln("ok"); f.close();
})();
