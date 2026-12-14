// A user's project (a copy: run_dx2_user_perf.ps1) timed in AE: per comp with DupliX or DupliX 2, the viewer, the time
// moved, and frames saved. step.txt names the step:
//   open            open the copy; log every comp's layers and their DupliX / DupliX 2 effects (the values)
//   view_<i>        the i-th comp with one of ours (1-based) in the viewer, its layer with ours selected
//   scrub_<i>_<f>   that comp's time to frame f
//   solo_<i>_<v1|v2|both>   only DupliX's layers, only DupliX 2's, or both, on
//   count_<i>_<n>   DupliX's Copies n, DupliX 2's I1 the root of n (the default grid preset)
//   render_<i>[_tag] frames saved to PNG (5 frames), the time of each (DUPLIX_USER_PURGE=1: caches purged before each)
//   close
(function () {
    var outDir = $.getenv("DUPLIX_TEST_DIR");
    var logFile = new File(outDir + "/jsx.log");
    logFile.encoding = "UTF-8";
    function log(s) { logFile.open("a"); logFile.writeln(s); logFile.close(); }
    var sf = new File(outDir + "/step.txt");
    sf.open("r"); var step = sf.readln(); sf.close();
    function ours(fx) { return fx.matchName == "DupliX" || fx.matchName == "DupliX2"; }
    function comps() {
        var r = [];
        if (!app.project) return r;
        for (var i = 1; i <= app.project.numItems; i++) {
            var it = app.project.item(i);
            if (!(it instanceof CompItem)) continue;
            for (var j = 1; j <= it.numLayers; j++) {
                var p = it.layer(j).property("ADBE Effect Parade");
                var has = false;
                if (p) for (var k = 1; k <= p.numProperties; k++) if (ours(p.property(k))) has = true;
                if (has) { r.push(it); break; }
            }
        }
        return r;
    }
    function value(q) {
        try {
            var v = q.value;
            if (v instanceof Array) v = "[" + v.join(", ") + "]";
            var s = String(v);
            if (q.numKeys > 0) s += " (" + q.numKeys + " keys)";
            if (q.expressionEnabled) s += " (expr: " + q.expression.replace(/\s+/g, " ").substring(0, 120) + ")";
            return s;
        } catch (e) { return "-"; }
    }
    try {
        app.beginSuppressDialogs();
        if (step == "open") {
            app.open(new File($.getenv("DUPLIX_USER_AEP")));
            log("bpc " + app.project.bitsPerChannel + ", gpu " + app.project.gpuAccelType);
            var cs = comps();
            for (var i = 0; i < cs.length; i++) {
                var c = cs[i];
                log("comp " + (i + 1) + " '" + c.name + "' " + c.width + "x" + c.height + " " + c.frameRate + " fps, " +
                    c.duration + " s, " + c.numLayers + " layers, renderer " + c.renderer);
                for (var j = 1; j <= c.numLayers; j++) {
                    var L = c.layer(j), src = L.source;
                    log("  layer " + j + " '" + L.name + "' 3d " + L.threeDLayer + " enabled " + L.enabled +
                        (src ? " source " + src.width + "x" + src.height + (src instanceof CompItem ? " (comp)" : "") : ""));
                    var p = L.property("ADBE Effect Parade");
                    if (!p) continue;
                    for (var k = 1; k <= p.numProperties; k++) {
                        var fx = p.property(k);
                        log("    fx '" + fx.name + "' " + fx.matchName + " enabled " + fx.enabled);
                        if (!ours(fx)) continue;
                        for (var q = 1; q <= fx.numProperties; q++) {
                            var pr = fx.property(q);
                            if (pr.propertyType != PropertyType.PROPERTY) continue;
                            var v = value(pr);
                            if (v == "-" ) continue;
                            log("      " + pr.matchName + " " + pr.name + " = " + v);
                        }
                    }
                }
            }
        } else if (step == "scene") {
            // the old core's graph rewritten in the new core's code (dx2_user_scene_script.txt, seed 9001)
            var cs = comps();
            for (var i = 0; i < cs.length; i++)
                for (var j = 1; j <= cs[i].numLayers; j++) {
                    var p = cs[i].layer(j).property("ADBE Effect Parade");
                    if (!p) continue;
                    for (var k = 1; k <= p.numProperties; k++)
                        if (p.property(k).matchName == "DupliX2") p.property(k).property("DupliX2-0003").setValue(9001);
                }
            log("scene set");
        } else if (step.indexOf("view_") == 0) {
            var c = comps()[parseInt(step.substring(5), 10) - 1];
            c.openInViewer();
            for (var j = 1; j <= c.numLayers; j++) {
                var p = c.layer(j).property("ADBE Effect Parade");
                if (!p) continue;
                for (var k = 1; k <= p.numProperties; k++) if (ours(p.property(k))) { c.layer(j).selected = true; p.property(k).selected = true; }
            }
            c.time = 0;
        } else if (step.indexOf("scrub_") == 0) {
            var a = step.split("_"), c = comps()[parseInt(a[1], 10) - 1];
            c.time = parseInt(a[2], 10) / c.frameRate;
        } else if (step.indexOf("solo_") == 0) {
            // solo_<i>_<v1|v2|both>: only DupliX's layers, only DupliX 2's, or both, on
            var a = step.split("_"), c = comps()[parseInt(a[1], 10) - 1];
            for (var j = 1; j <= c.numLayers; j++) {
                var p = c.layer(j).property("ADBE Effect Parade");
                if (!p) continue;
                for (var k = 1; k <= p.numProperties; k++) {
                    var m = p.property(k).matchName;
                    if (m == "DupliX") c.layer(j).enabled = a[2] != "v2";
                    if (m == "DupliX2") c.layer(j).enabled = a[2] != "v1";
                }
            }
        } else if (step.indexOf("count_") == 0) {
            // count_<i>_<n>: DupliX's Copies n, DupliX 2's I1 (the grid's side: the default preset) the root of n
            var a = step.split("_"), c = comps()[parseInt(a[1], 10) - 1], n = parseInt(a[2], 10);
            for (var j = 1; j <= c.numLayers; j++) {
                var p = c.layer(j).property("ADBE Effect Parade");
                if (!p) continue;
                for (var k = 1; k <= p.numProperties; k++) {
                    var fx = p.property(k);
                    if (fx.matchName == "DupliX") fx.property("DupliX-0002").setValue(n);
                    if (fx.matchName == "DupliX2") fx.property("DupliX2-0070").setValue(Math.round(Math.sqrt(n)));
                }
            }
        } else if (step.indexOf("render_") == 0) {
            var i = parseInt(step.substring(7), 10), c = comps()[i - 1], times = [];
            for (var k = 0; k < 5; k++) {
                var f = new File(outDir + "/c" + i + "_" + k + ".png");
                if (f.exists) f.remove();
                if ($.getenv("DUPLIX_USER_PURGE") == "1") app.purge(PurgeTarget.ALL_CACHES);  // each frame drawn again
                $.hiresTimer;
                c.saveFrameToPng((10 + k * 7) / c.frameRate, f);
                for (var w = 0; w < 3000 && !f.exists; w++) $.sleep(10);
                times.push(Math.round($.hiresTimer / 100) / 10);
            }
            log("frames " + step + " ms " + times.join(" "));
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
