// The fonts AE knows (app.fonts, AE 24+), for run_ae_fonts.ps1: the number of families, and whether some are there.
// Writes fonts.txt and step_done_fonts.txt into DUPLIX_TEST_DIR.
(function () {
    var outDir = $.getenv("DUPLIX_TEST_DIR");
    var out = new File(outDir + "/fonts.txt");
    out.encoding = "UTF-8";
    out.open("w");
    try {
        var fams = app.fonts.allFonts;  // an array per family, of Font objects
        out.writeln("families " + fams.length);
        for (var i = 0; i < fams.length; i++) {
            var f = fams[i][0];
            out.writeln("family " + f.familyName + " | " + f.postScriptName);
        }
    } catch (e) {
        out.writeln("EXCEPTION " + String(e.message));
    }
    out.close();
    var f2 = new File(outDir + "/step_done_fonts.txt");
    f2.open("w"); f2.writeln("ok"); f2.close();
})();
