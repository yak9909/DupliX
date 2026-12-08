// DupliX 2: does adding a macro twirl a panel open? (run_dx2_twirl.ps1; the user, 12/08: "adding a macro opens it in the
// timeline, and its slider in the Effect Controls"). step.txt names the step:
//   setup      a comp with DupliX 2 in the viewer, its layer selected (not the effect: that would reveal it in the
//              timeline), the Effect Controls open
//   seed_<n>   Random Seed n: the plugin logs what each panel drew since the last seed (DUPLIX2_TEXT_PROBE=2), and
//              seed 6 runs the editor script that exposes a value as M1
(function () {
    var outDir = $.getenv("DUPLIX_TEST_DIR");
    var logFile = new File(outDir + "/jsx.log");
    logFile.encoding = "UTF-8";
    function log(s) { logFile.open("a"); logFile.writeln(s); logFile.close(); }
    var sf = new File(outDir + "/step.txt");
    sf.open("r"); var step = sf.readln(); sf.close();
    function comp() {
        for (var i = 1; i <= app.project.numItems; i++) if (app.project.item(i).name == "T") return app.project.item(i);
        return null;
    }
    try {
        app.beginSuppressDialogs();
        if (step == "setup") {
            app.newProject();
            var c = app.project.items.addComp("T", 400, 300, 1, 4, 30);
            var s = c.layers.addSolid([1, 0, 0], "S", 40, 40, 1, 4);
            s.property("ADBE Effect Parade").addProperty("DupliX2");
            c.openInViewer();
            s.selected = true;
            var id = app.findMenuCommandId("Effect Controls");
            if (id) app.executeCommand(id);
        } else if (step == "setup_two") {
            // two DupliX 2 on one layer and nothing else (both fit in the Effect Controls); B gets the Circle preset
            app.newProject();
            var c = app.project.items.addComp("T", 400, 300, 1, 4, 30);
            var s = c.layers.addSolid([1, 0, 0], "S", 40, 40, 1, 4);
            var p = s.property("ADBE Effect Parade");
            p.addProperty("DupliX2").name = "A";
            p.addProperty("DupliX2").name = "B";
            c.openInViewer();
            s.selected = true;
            var id = app.findMenuCommandId("Effect Controls");
            if (id) app.executeCommand(id);
            c.layer("S").property("ADBE Effect Parade").property("B").property("DupliX2-0003").setValue(5);
        } else if (step == "move_b") {
            // B first (the top of the Effect Controls), the panel shown again
            var c = comp(), s = c.layer("S");
            s.property("ADBE Effect Parade").property("B").moveTo(1);
            s.selected = true;
            var id = app.findMenuCommandId("Effect Controls");
            if (id) app.executeCommand(id);
        } else if (step.indexOf("seed_") == 0) {
            var fx = comp().layer("S").property("ADBE Effect Parade").property(1);
            fx.property("DupliX2-0003").setValue(parseInt(step.substring(5), 10));
        }
        log(step + " ok");
    } catch (e) {
        log(step + " EXCEPTION " + String(e.message) + " (line " + String(e.line) + ")");
    }
    var df = new File(outDir + "/step_done_" + step + ".txt");
    df.open("w"); df.writeln("ok"); df.close();
})();
