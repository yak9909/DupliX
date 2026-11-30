// DupliX 2: the Effect Controls opened on DupliX 2 (the Overview is the effect's custom UI; the macro rows are AE's).
// A comp with DupliX 2, its layer selected and the Effect Controls opened, so AE draws its rows (run_dx2_ecw.ps1
// reads the plugin's log: which areas it was asked to draw, and where it may draw).
(function () {
    var outDir = $.getenv("DUPLIX_TEST_DIR");
    var logFile = new File(outDir + "/jsx.log");
    logFile.encoding = "UTF-8";
    function log(s) { logFile.open("a"); logFile.writeln(s); logFile.close(); }
    try {
        app.beginSuppressDialogs();
        app.newProject();
        var c = app.project.items.addComp("E", 400, 300, 1, 1, 30);
        var s = c.layers.addSolid([1, 0, 0], "S", 40, 40, 1, 1);
        var fx = s.property("ADBE Effect Parade").addProperty("DupliX2");
        c.openInViewer();
        s.selected = true;
        fx.selected = true;
        var id = app.findMenuCommandId("Effect Controls");
        log("effect controls command " + id);
        if (id) app.executeCommand(id);
        // a value read by the name the parameter keeps (expressions name it so)
        log("Macro 3 = " + fx.property("Macro 3").value + ", Int Macro 1 = " + fx.property("Int Macro 1").value);
        s.property("Opacity").expression = 'effect("' + fx.name + '")("Macro 3")';
        log("effect name " + fx.name);
        log("expression error: [" + s.property("Opacity").expressionError + "] value " + s.property("Opacity").valueAtTime(0, false));
        log("ecw ok");
    } catch (e) {
        log("EXCEPTION " + String(e.message) + " (line " + String(e.line) + ")");
    }
    var f = new File(outDir + "/step_done_ecw.txt");
    f.open("w"); f.writeln("ok"); f.close();
})();
