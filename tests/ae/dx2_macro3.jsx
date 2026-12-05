// Run only on the hidden desktop, with files created by run_dx2_macro3.ps1.
(function () {
    var out = $.getenv("DUPLIX_TEST_DIR");
    var logFile = new File(out + "/jsx.log"), stepFile = new File(out + "/step.txt");
    logFile.encoding = "UTF-8";
    function log(s) { logFile.open("a"); logFile.writeln(s); logFile.close(); }
    stepFile.open("r");
    var step = stepFile.readln().replace(/^\s+|\s+$/g, "");
    stepFile.close();
    function done(s) {
        var f = new File(out + "/step_done_" + step + ".txt");
        f.open("w"); f.writeln(s); f.close();
    }
    function field(fx, id) {
        var match = "DupliX2-" + ("0000" + id).slice(-4);
        var p = fx.property(match);
        if (!p) throw Error("Missing stream " + match);
        return p;
    }
    function check(actual, expected, what) {
        if (actual !== expected) throw Error(what + ": got " + actual + ", expected " + expected);
    }
    function fixture(name, w, h) {
        app.newProject();
        var comp = app.project.items.addComp(name, 400, 320, 1, 2, 10);
        var layer = comp.layers.addSolid([1, 0, 0], name, w, h, 1);
        var fx = layer.property("ADBE Effect Parade").addProperty("DupliX2");
        return {comp: comp, fx: fx};
    }
    function current() {
        for (var i = 1; i <= app.project.numItems; i++) {
            var item = app.project.item(i);
            if (item instanceof CompItem)
                return {comp: item, fx: item.layer(1).property("ADBE Effect Parade").property("DupliX2")};
        }
        throw Error("No fixture composition");
    }
    function effectControls(comp) {
        comp.openInViewer();
        comp.layer(1).selected = true;
        var id = app.findMenuCommandId("Effect Controls");
        if (id) app.executeCommand(id);
    }
    function setTriplet(fx, first, values) {
        for (var axis = 0; axis < 3; ++axis) field(fx, first + axis).setValue(values[axis]);
    }
    function triplet(fx, first, values) {
        for (var axis = 0; axis < 3; ++axis)
            check(field(fx, first + axis).value, values[axis], "stream " + (first + axis));
    }
    function scalarFixtures(fx, mode) {
        for (var k = 0; k < 32; ++k) {
            var m = field(fx, 5 + k), n = field(fx, 70 + k);
            var a = 101 + k / 4, b = 2 + k;
            if (mode === "set") { m.setValue(a); n.setValue(b); }
            else if (mode === "keys") {
                m.setValueAtTime(0, a); m.setValueAtTime(1, -a);
                n.setValueAtTime(0, b); n.setValueAtTime(1, -b);
            } else {
                check(m.name, "M" + (k + 1), "Float Disk ID");
                check(n.name, "I" + (k + 1), "Int Disk ID");
                check(m.valueAtTime(0, false), a, m.matchName);
                check(n.valueAtTime(0, false), b, n.matchName);
                if (mode === "saved") {
                    check(m.numKeys, 2, m.matchName); check(n.numKeys, 2, n.matchName);
                    check(m.keyTime(1), 0, m.matchName); check(n.keyTime(1), 0, n.matchName);
                    check(m.keyTime(2), 1, m.matchName); check(n.keyTime(2), 1, n.matchName);
                    check(m.keyValue(2), -a, m.matchName); check(n.keyValue(2), -b, n.matchName);
                } else {
                    check(m.numKeys, 0, m.matchName); check(n.numKeys, 0, n.matchName);
                }
            }
        }
        if (mode === "saved") log("64 scalar streams: values and two keys each by Disk ID");
        if (mode === "unchanged") log("64 scalar streams: values preserved through macro3 writes");
    }
    function render(comp, time) {
        var rq = app.project.renderQueue.items.add(comp), om = rq.outputModule(1), template;
        for (var i = 0; i < om.templates.length; ++i) {
            if (/TIFF/.test(om.templates[i])) { template = om.templates[i]; break; }
        }
        if (!template) throw Error("No TIFF template");
        om.applyTemplate(template);
        om.file = new File(out + "/macro3_[#####].tif");
        rq.timeSpanStart = time;
        rq.timeSpanDuration = comp.frameDuration;
        app.project.renderQueue.render();
        check(rq.status, RQItemStatus.DONE, "render queue");
        rq.remove();
    }
    try {
        app.beginSuppressDialogs();
        if (step === "before") {
            var old = fixture("Before layout", 13, 17);
            check(field(old.fx, 70).propertyIndex, 70, "I1 before the move");
            scalarFixtures(old.fx, "keys");
            scalarFixtures(old.fx, "saved");
            app.project.save(new File(out + "/layout.aep"));
            app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES);
        } else if (step === "setup") {
            var scene = fixture("Macro3", 23, 27);
            check(field(scene.fx, 70).propertyIndex, 154, "I1 after the move");
            var axes = ["X", "Y", "Z"];
            for (var k = 0; k < 8; ++k) {
                for (var a = 0; a < 3; ++a) {
                    var f = field(scene.fx, 110 + 5 * k + a), n = field(scene.fx, 152 + 5 * k + a);
                    check(f.name, "F3M" + (k + 1) + " " + axes[a], f.matchName);
                    check(n.name, "I3M" + (k + 1) + " " + axes[a], n.matchName);
                    check(f.value, 0, f.matchName);
                    check(n.value, 0, n.matchName);
                }
            }
            scalarFixtures(scene.fx, "set");
            setTriplet(scene.fx, 110, [50, 60, 70]);
            setTriplet(scene.fx, 152, [2, 3, 1]);
            effectControls(scene.comp);
            field(scene.fx, 3).setValue(42);  // runs the editor script and writes on the idle hook
            app.scheduleTask("app.project.numItems", 2250, false);  // wake AE after the delayed test write is due
        } else if (step === "verify") {
            var scene = current();
            triplet(scene.fx, 110, [50, 60, 70]);
            triplet(scene.fx, 152, [2, 3, 1]);
            triplet(scene.fx, 115, [12.5, -6.25, 30]);
            triplet(scene.fx, 157, [-2, 7, 9]);
            triplet(scene.fx, 120, [11, 21, 31]);
            triplet(scene.fx, 162, [2, 3, 4]);
            scalarFixtures(scene.fx, "unchanged");
            render(scene.comp, 0);
            app.project.save(new File(out + "/macro3.aep"));
        } else if (step === "reopen") {
            // Queue a delayed preset on the closing instance. The saved fixture only has the macro3 graph.
            field(current().fx, 3).setValue(43);
            log("begin close");
            check(app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES), true, "close project");
            log("begin open");
            app.open(new File(out + "/reopen.aep"));
            log("open returned");
            var reopened = current();
            triplet(reopened.fx, 110, [50, 60, 70]);
            triplet(reopened.fx, 152, [2, 3, 1]);
            triplet(reopened.fx, 120, [11, 21, 31]);
            triplet(reopened.fx, 162, [2, 3, 4]);
            scalarFixtures(reopened.fx, "unchanged");
            effectControls(reopened.comp);
        } else if (step === "reopened_render") {
            var reopened = current();
            triplet(reopened.fx, 120, [11, 21, 31]);
            triplet(reopened.fx, 162, [2, 3, 4]);
            render(reopened.comp, reopened.comp.frameDuration);
            app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES);
        } else if (step === "previous") {
            // This instance opened a copy of the fixture recorded with the previous layout.
            var previous = current();
            check(field(previous.fx, 70).propertyIndex, 154, "saved I1 after the move");
            scalarFixtures(previous.fx, "saved");
            app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES);
        } else {
            throw Error("Unknown step " + step);
        }
        log(step + " ok");
        done("ok");
    } catch (e) {
        log(step + " EXCEPTION " + e.message + " (line " + e.line + ")");
        if (app.project) app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES);
        done("failed");
    }
})();
