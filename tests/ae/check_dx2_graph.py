"""Checks tests/ae/dx2_graph.jsx (run by run_dx2_graph.ps1).

1. The elements the effect evaluated (DUPLIX2_DUMP, one block per PreRender: "t <s> layer <w> <h>") are the ones
   dxg6_test.exe eval gives for the same graph and macro values (the macros' keys are linear).
2. Pixels of the saved frames: the copies are where the graph puts them, turned and faded as it says.
Usage: check_dx2_graph.py <dir>"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
DXG6_TEST = ROOT / "build" / "dxg6" / "dxg6_test.exe"
SCRIPT = Path(__file__).resolve().parent / "dx2_graph_script.txt"


def blocks(dump: Path):
    """(w, h, t) -> list of the element lines of each PreRender, in order"""
    out = {}
    key, cur = None, None
    for line in dump.read_text(encoding="utf-8").splitlines():
        if line.startswith("t "):
            p = line.split()
            key = (int(p[3]), int(p[4]), round(float(p[1]), 3))
            cur = []
            out.setdefault(key, []).append(cur)
        elif cur is not None:
            cur.append(line)
    return out


def graph_of(script: str, tmp: Path) -> Path:
    """the graph an editor script makes from a new instance's graph"""
    s = tmp / "script.txt"
    s.write_text(script, encoding="utf-8")
    g = tmp / f"graph_{abs(hash(script))}.txt"
    r = subprocess.run([str(DXG6_TEST), "script", str(s), str(g)], capture_output=True, text=True)
    if r.returncode:  # a script in the old core's language (plan G3 rewrites them): its checks fail, the rest go on
        print(f"dxg6_test script: {r.stderr.strip()}")
        return None
    return g


def script_for(seed: int) -> str:
    """the part of dx2_graph_script.txt under "== seed <n> ==" (as the effect picks it)"""
    out, on = [], False
    for line in SCRIPT.read_text(encoding="utf-8").splitlines():
        if line.startswith("== seed "):
            on = line.strip() == f"== seed {seed} =="
        elif on:
            out.append(line)
    return "\n".join(out) + "\n"


def expected(graph, t: float, macros: dict) -> list:
    if graph is None:
        return ["(no graph)"]
    args = [str(DXG6_TEST), "eval", str(graph), f"{t}"] + [f"{k}={v}" for k, v in macros.items()]
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode:
        raise RuntimeError(f"dxg6_test eval: {r.stderr}")
    return r.stdout.splitlines()


def px(d: Path, name: str, x: int, y: int):
    p = d / f"{name}.png"
    if not p.exists():
        return None
    return Image.open(p).convert("RGBA").getpixel((x, y))


def near(got, want, tol=3):
    return got is not None and all(abs(a - b) <= tol for a, b in zip(got, want))


def main() -> int:
    d = Path(sys.argv[1])
    ok = True

    def check(name, good, detail=""):
        nonlocal ok
        ok &= bool(good)
        print(f"{name}: {'ok' if good else 'WRONG'} {detail}")

    dump = d / "dump.txt"
    if not dump.exists():
        print("dump.txt: MISSING")
        return 1
    b = blocks(dump)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        default = graph_of("", tmp)
        circle = graph_of(script_for(1), tmp)
        grid_z = graph_of(script_for(2), tmp)
        # C: Spacing Z exposed to Macro 1 (hidden until then) at 80; the others at their defaults
        want = expected(grid_z, 0, {"m1": 80})
        got = b.get((20, 20, 0.0)) or []
        check("C Macro 1 = 80 in the render (Expose to a hidden row)", any(g == want for g in got),
              f"({want[0]}; {len(got)} blocks)")
        # D: the editor test script wired the circle into the Output and typed 9 into its Count (dx2_graph_editor.txt);
        # then the Code view refused "x = nope" and applied a circle of 6 (radius 80, scale 0.5)
        # (D is rendered only at the end: the circle of 9 the test script typed is checked by that script itself)
        got = b.get((25, 25, 0.0)) or []
        mouse = graph_of("code\ncircle(count: 6, radius: 80) |> @{ @scale = @scale * 0.5 };\nend\n", tmp)
        want = expected(mouse, 0, {})
        check("D then code applied (a circle of 6)", any(g == want for g in got),
              f"({want[0]}; got {[g[0] for g in got]})")
        # E: the Overview's Circle button: the circle graph with its macros (Int Macro 1 = 12, Macro 2 = 300, Macro 3 = 100)
        preset = graph_of("preset Circle\n", tmp)
        want = expected(preset, 0, {"i1": 12, "m2": 300, "m3": 100})
        got = b.get((35, 35, 0.0)) or []
        check("E Circle preset: the graph changed too", any(g == want for g in got),
              f"({want[0]}; got {[g[0] for g in got]})")
        # F (design v5 P1.5f): circles in a grid, read from code with |> and level: leaves
        tree = graph_of(script_for(5), tmp)
        want = expected(tree, 0, {})
        got = b.get((16, 16, 0.0)) or []
        check("F circles in a grid (the tree), each copy turned", len(want) == 13 and any(g == want for g in got),
              f"({want[0] if want else '-'}; {len(got)} blocks)")  # the header line and 12 elements
        jl = (d / "jsx.log").read_text(encoding="utf-8", errors="replace")
        check("C M1 = 80 in AE", "c macro1 M1 = 80 " in jl)  # the row's name: "M1" since 11/30 night
        # A: Count (Int Macro 1) 2 -> 4, Spacing 60 -> 100 over 0..2 s
        for t in (0, 1, 2):
            want = expected(default, t, {"i1": 2 + t, "m2": 60 + 20 * t, "m3": 100})
            got = b.get((40, 40, float(t)))
            check(f"A t={t} elements", got and got[-1] == want,
                  f"({want[0]}; got {got[-1][0] if got else 'no dump'})")
        # B before the keys: Macro 1 = 300 (the value Expose wrote with the graph)
        want = expected(circle, 0, {"m1": 300})
        got = b.get((30, 30, 0.0)) or []
        check("B before keys: some PreRender with Radius 300", any(g == want for g in got),
              f"({len(got)} blocks at t=0)")
        # B: Radius 50 -> 150 over 0..2 s
        for t in (0, 1, 2):
            want = expected(circle, t, {"m1": 50 + 50 * t})
            got = b.get((30, 30, float(t)))
            hit = got and any(g == want for g in got)
            check(f"B t={t} elements", hit, f"({want[0]})")

    # pixels (comp 400 x 300, the layers at its centre (200, 150); outside the copies: transparent)
    # the colours as saveFrameToPng writes AE's own solids at this depth (at 32 bpc it is not 255 for 1.0)
    red, clear = px(d, "ref_red", 200, 150), (0, 0, 0, 0)
    green = px(d, "ref_green", 200, 150)
    print(f"references: red {red}, green {green}, half {px(d, 'ref_half', 200, 150)}")
    # A t=0: 2 x 2 at spacing 60: copies centred at (170,120) (230,120) (170,180) (230,180), 40 px
    check("a_0 copy", near(px(d, "a_0", 170, 120), red), str(px(d, "a_0", 170, 120)))
    check("a_0 gap", near(px(d, "a_0", 200, 150), clear), str(px(d, "a_0", 200, 150)))
    # A t=2: 4 x 4 at spacing 100: x 50 150 250 350, y 0 100 200 300
    check("a_2 copy", near(px(d, "a_2", 150, 100), red), str(px(d, "a_2", 150, 100)))
    check("a_2 gap", near(px(d, "a_2", 200, 150), clear), str(px(d, "a_2", 200, 150)))
    # B t=0: 6 on a circle of 50, the first at the top (200, 100), turned 45 degrees, 50% opacity: a diamond
    # |x| + |y| <= 21.2 around it: (218, 100) is inside it (not inside the square unturned), (214, 86) is outside
    v, ref = px(d, "b_0", 200, 100), px(d, "ref_half", 200, 150)
    check("b_0 copy centre half opacity (as AE's 50% solid)", ref is not None and near(v, ref, 1), f"{v} want {ref}")
    v = px(d, "b_0", 218, 100)
    check("b_0 turned (a corner on the axis)", v is not None and v[3] > 60, str(v))
    check("b_0 turned (no square corner)", near(px(d, "b_0", 214, 86), clear), str(px(d, "b_0", 214, 86)))
    # B t=2: radius 150, the first at (200, 0); the 4th (180 degrees) at (200, 300): neither centre at (200, 150)
    check("b_2 centre clear", near(px(d, "b_2", 200, 150), clear), str(px(d, "b_2", 200, 150)))
    # F: grid points at x 120 and 280 (y 150), circles of radius 30: the first copy at the top of the left one
    # (120, 120), a 16 px square turned 45 degrees: (130, 120) is inside the diamond (outside the square unturned),
    # (127, 113) is outside it (inside the square unturned); the grid point itself is clear
    # cyan as this depth writes 1.0 (the green reference's level: 255, or 25 at 32 bpc)
    v = px(d, "f_0", 120, 120)
    check("f_0 copy at the left circle's top", v is not None and green is not None and near(v, (0, green[1], green[1], 255), 1),
          f"{v} want (0, {green[1] if green else '?'}, ..)")
    v = px(d, "f_0", 130, 120)
    check("f_0 turned (a corner on the axis)", v is not None and v[3] > 60, str(v))
    check("f_0 turned (no square corner)", near(px(d, "f_0", 127, 113), clear), str(px(d, "f_0", 127, 113)))
    check("f_0 grid point clear", near(px(d, "f_0", 120, 150), clear), str(px(d, "f_0", 120, 150)))
    v = px(d, "f_0", 280, 120)
    check("f_0 copy at the right circle's top", v is not None and v[3] > 200, str(v))
    # after the undos: the default 5 x 5 grid (spacing 100, Count 5): a copy at the centre, opaque
    v = px(d, "b_undo", 200, 150)
    check("b_undo default grid", near(v, green, 1), f"{v} want {green}")
    # the editor (plugin.log): opened on B, reloaded after AE's undo, closed when B's effect went away
    log = (d / "plugin.log").read_text(encoding="utf-8", errors="replace") if (d / "plugin.log").exists() else ""
    check("editor opened", "dx2: editor: opened on instance" in log)
    check("the editor test script passed in AE (comp D)", "EDITOR TEST PASS" in log)
    check("code view refused code that does not read",
          re.search(r"dx2: editor: code refused: line 1 col \d+: 知らない名前: nope", log) is not None)
    check("code view applied code", "dx2: write (apply code)" in log)
    zooms = [float(z) for z in re.findall(r"dx2: editor: zoom ([\d.]+)", log)]
    check("the wheel zooms the node view (3 notches of x1.1)",
          len(zooms) >= 3 and all(abs(zooms[i + 1] / zooms[i] - 1.1) < 0.01 for i in range(len(zooms) - 3, len(zooms) - 1)),
          str(zooms[-3:]))
    check("a wire let go on a socket connects", "dx2: write (wire)" in log)
    check("a value's field refuses a formula with an unknown name", "dx2: editor: refused: 知らない名前: nope" in log)
    check("Tab opens a built-in group (read only)", re.search(r"dx2: editor: open circle \d+ \(read only\)", log) is not None)
    check("Esc goes back", "dx2: editor: back to the graph" in log)
    check("editor reloaded after the undo", "dx2: editor: the graph changed outside the editor" in log)
    check("editor closed with its instance", "dx2: editor: session closed" in log and ", gone)" in log)
    print("DX2 GRAPH PASS" if ok else "DX2 GRAPH FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
