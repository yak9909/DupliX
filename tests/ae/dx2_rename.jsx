// DupliX 2: can a macro row show another name while expressions keep reading it as "Macro 3"? (the user, 11/30)
// run_dx2_rename.ps1 sends this three times (DUPLIX_TEST_STEP in step.txt): setup, check, reopen.
//   setup   a comp with DupliX 2, Macro 3 = 42, expressions on three layers' Opacity naming Macro 3 by "Macro 3", by
//           its match name and by index; then Random Seed = 7 (the effect tries to rename Macro 3: DUPLIX2_TEST_RENAME)
//   check   the names AE now gives the row, the expressions' errors and values, a new "Macro 3" expression; saved
//   reopen  the saved project opened again: the same
(function () {
    var outDir = $.getenv("DUPLIX_TEST_DIR");
    var logFile = new File(outDir + "/jsx.log");
    logFile.encoding = "UTF-8";
    function log(s) { logFile.open("a"); logFile.writeln(s); logFile.close(); }
    var stepFile = new File(outDir + "/step.txt");
    stepFile.open("r");
    var step = stepFile.readln().replace(/^﻿/, "").replace(/\s+$/, "");
    stepFile.close();
    var aep = new File(outDir + "/rename_test.aep");
    function comp() {
        for (var i = 1; i <= app.project.numItems; i++)
            if (app.project.item(i).name == "R") return app.project.item(i);
        return null;
    }
    function report(tag) {
        var c = comp();
        var fx = c.layer("S1").property("ADBE Effect Parade").property(1);
        var p = fx.property("DupliX2-0007");
        log(tag + " row: name [" + p.name + "] match [" + p.matchName + "] value " + p.value);
        var byOld = null;
        try { byOld = fx.property("Macro 3"); } catch (e) {}
        log(tag + " script fx.property(\"Macro 3\"): " + (byOld ? "found, value " + byOld.value : "NOT FOUND"));
        var names = ["S1", "S2", "S3", "S4"];
        for (var i = 0; i < names.length; i++) {
            var L = c.layer(names[i]);
            if (!L) continue;
            var o = L.property("ADBE Transform Group").property("ADBE Opacity");
            log(tag + " " + names[i] + " expr [" + o.expression + "] error [" + o.expressionError + "] value " + o.valueAtTime(0, false));
        }
    }
    try {
        app.beginSuppressDialogs();
        if (step == "setup") {
            app.newProject();
            var c = app.project.items.addComp("R", 400, 300, 1, 1, 30);
            var layers = [];
            for (var i = 1; i <= 4; i++) layers.push(c.layers.addSolid([1, 0, 0], "S" + i, 40, 40, 1, 1));
            // layers[] is in reverse order in the comp, but the names are what count
            var s1 = c.layer("S1");
            var fx = s1.property("ADBE Effect Parade").addProperty("DupliX2");
            fx.property("DupliX2-0007").setValue(42);
            var ref = 'thisComp.layer("S1").effect("' + fx.name + '")';
            c.layer("S1").property("ADBE Transform Group").property("ADBE Opacity").expression = ref + '("Macro 3")';
            c.layer("S2").property("ADBE Transform Group").property("ADBE Opacity").expression = ref + '("DupliX2-0007")';
            c.layer("S3").property("ADBE Transform Group").property("ADBE Opacity").expression = ref + '(10)';  // Macro 3's index (its name row is 9, above it)
            c.openInViewer();
            s1.selected = true;
            fx.selected = true;
            var id = app.findMenuCommandId("Effect Controls");
            if (id) app.executeCommand(id);
            report("before");
            fx.property("DupliX2-0003").setValue(7);  // Random Seed: the effect tries the rename
            log("setup ok");
        } else if (step == "check") {
            report("after");
            var c = comp();
            var fx = c.layer("S1").property("ADBE Effect Parade").property(1);
            // a new expression written after the rename, by the old name
            c.layer("S4").property("ADBE Transform Group").property("ADBE Opacity").expression =
                'thisComp.layer("S1").effect("' + fx.name + '")("Macro 3")';
            report("after+new");
            app.project.save(aep);
            log("saved " + aep.exists);
        } else if (step == "reopen") {
            app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES);
            app.open(aep);
            report("reopened");
            app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES);
            log("done");
        }
    } catch (e) {
        log("EXCEPTION " + String(e.message) + " (line " + String(e.line) + ")");
    }
    var f = new File(outDir + "/step_done_" + step + ".txt");
    f.open("w"); f.writeln("ok"); f.close();
})();
