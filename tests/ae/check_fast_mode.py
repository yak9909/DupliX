"""Checks tests/ae/fast_mode.jsx renders (aerender TIFFs r_fm_<case>_NNNNN.tif / r_nm_<case>_NNNNN.tif).
usage: python check_fast_mode.py <out dir> <label> [case,case,...]
Writes compare_<case>_<label>.png (fast | normal | difference x4). Exit 0 if every check passes."""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

W, H = 400, 300


def load(p: Path) -> np.ndarray:
    return np.asarray(Image.open(p).convert("RGBA"), dtype=np.int16)


def diff(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    return np.abs(a - b).max(axis=2)


def box3(x: np.ndarray) -> np.ndarray:
    p = np.pad(x.astype(np.float32), ((1, 1), (1, 1), (0, 0)), mode="edge")
    h, w = x.shape[:2]
    return sum(p[i:i + h, j:j + w] for i in range(3) for j in range(3)) / 9.0


def stats(d: np.ndarray) -> str:
    return f"max={int(d.max())} mean={d.mean():.3f} >32={100.0 * (d > 32).mean():.2f}%"


def compare_png(a: np.ndarray, b: np.ndarray, out: Path) -> None:
    d = np.clip(diff(a, b) * 4, 0, 255).astype(np.uint8)
    dd = np.stack([d, d, d, np.full_like(d, 255)], axis=2)
    Image.fromarray(np.concatenate([a, b, dd], axis=1).astype(np.uint8)).save(out)


def frame(d: Path, comp: str, f: int) -> Path:
    return d / f"r_{comp}_{f:05d}.tif"


def main() -> int:
    d = Path(sys.argv[1])
    label = sys.argv[2] if len(sys.argv) > 2 else "x"
    only = sys.argv[3].split(",") if len(sys.argv) > 3 and sys.argv[3] else None
    fails = 0

    def report(name: str, ok: bool, what: str) -> None:
        nonlocal fails
        fails += 0 if ok else 1
        print(f"  {name:<14} {'PASS' if ok else 'FAIL'} {what}")

    def near(name: str, a: np.ndarray, b: np.ndarray, max_mean: float, max_frac32: float, tag: str = "") -> bool:
        dd = diff(a, b)
        ok = dd.mean() <= max_mean and (dd > 32).mean() <= max_frac32
        report(name, ok, f"{tag}fast vs normal {stats(dd)}")
        return ok

    def singles(c: str) -> None:
        # the frames rendered one by one in the AE session (<case>_single_<frame>.png) against the sequence: the cache
        # must not return another frame's picture
        found = sorted(d.glob(c + "_single_*.png"))
        if not found:
            report(c + " singles", False, "no single renders")
        for s in found:
            f = int(s.stem.rsplit("_", 1)[1])
            pa = frame(d, "fm_" + c, f)
            if not pa.exists():
                report(f"{c} f{f}", False, "missing sequence frame")
                continue
            dd = diff(load(pa), load(s))
            report(f"{c} f{f}", dd.max() <= 1, f"sequence vs single render {stats(dd)}")

    cases = ["fast_identity", "fast_scatter", "fast_anim", "fast_camonly", "fast_half", "fast_nocam", "fast_count0", "fast_grow",
             "fast_move2d", "fast_nohooks", "fast_remove", "fast_occlude", "fast_occlude_half", "fast_occ_opacity",
             "fast_occ_text", "fast_occ_shape", "fast_occ_mask", "fast_occ_precomp", "fast_occ_above", "fast_occ_split",
             "fast_occ_split_off", "fast_occ_split_null", "fast_occ_split_guide", "fast_occ_split_adjust", "fast_mb_world", "fast_mb_cam", "fast_mb_occ"]
    for c in cases:
        if only and c not in only:
            continue
        if c == "fast_remove":  # PNGs from the AE session only
            on, off, plain = d / "rm_on.png", d / "rm_off.png", d / "rm_plain.png"
            if not (on.exists() and off.exists() and plain.exists()):
                report(c, False, "rm_*.png missing")
                continue
            doff = diff(load(off), load(plain))
            report(c, doff.max() <= 1, f"removed in the session vs never had it {stats(doff)}")
            don = diff(load(on), load(plain))
            report(c + " on", don.max() > 32, f"while on, the copies were shown (vs plain {stats(don)})")
            continue
        if c in ("fast_move2d", "fast_nohooks"):  # fast mode only, compared with fm_fast_scatter
            ref_comp = "fm_fast_move2d_ref" if c == "fast_move2d" else "fm_fast_scatter"
            fm, ref = frame(d, "fm_" + c, 0), frame(d, ref_comp, 0)
            if not fm.exists() or not ref.exists():
                report(c, False, f"MISSING {fm.name if not fm.exists() else ref.name}")
                continue
            a, b = load(fm), load(ref)
            if c == "fast_move2d":  # the layer's 2D position moved the whole drawing by (50, 20)
                dd = diff(a[20:, 50:], b[:-20, :-50])
                report(c, dd.max() <= 1, f"moved by (50, 20) vs fm_fast_move2d_ref {stats(dd)}")
            else:
                dd = diff(a, b)
                report(c, dd.max() <= 1, f"without hooks vs with hooks {stats(dd)}")
            continue
        fm, nm = frame(d, "fm_" + c, 0), frame(d, "nm_" + c, 0)
        if not fm.exists() or not nm.exists():
            report(c, False, f"MISSING {fm.name if not fm.exists() else nm.name}")
            continue
        a, b = load(fm), load(nm)
        compare_png(a, b, d / f"compare_{c}_{label}.png")
        if c == "fast_identity":
            # Placement: AE's resampling differs from bilinear on fine detail (raw max ~60 on a checker edge),
            # so compare 3x3-averaged images: right placement ~16, a 1 px shift >= 72.
            dd, db = diff(a, b), np.abs(box3(a) - box3(b)).max(axis=2)
            report(c, dd.mean() <= 0.5 and db.max() <= 24,
                   f"fast vs normal {stats(dd)}; 3x3-averaged max={db.max():.1f} (mean<=0.5, averaged max<=24)")
        elif c in ("fast_scatter", "fast_nocam", "fast_grow"):
            near(c, a, b, 2.0, 0.01)
        elif c.startswith("fast_mb_"):
            # motion blur against AE's own 3D motion blur, frames 0, 5, 15 and 25 (3x3-averaged: the checker's
            # minification is not what is checked). Frame 0: with phase -90 half the samples fall before the camera
            # layer starts (11/30: Fast drew those with the default camera, mean 50)
            worst, bad = 0.0, []
            for f in (0, 5, 15, 25):
                pa, pb = frame(d, "fm_" + c, f), frame(d, "nm_" + c, f)
                if not pa.exists() or not pb.exists():
                    bad.append(f"{f}:missing")
                    continue
                fa, fb = load(pa), load(pb)
                db = np.abs(box3(fa) - box3(fb)).max(axis=2)
                worst = max(worst, (db > 32).mean())
                print(f"    {c} f{f}: 3x3-averaged max={db.max():.1f} mean={db.mean():.3f} >32={100.0 * (db > 32).mean():.3f}%")
                # without Fast's motion blur (DUPLIX_FAST_NOMB=1, 11/30): world / cam mean 1.0 .. 2.0, occ >32 0.18%
                if db.mean() > (1.5 if c == "fast_mb_occ" else 0.8) or (db > 32).mean() > (0.0005 if c == "fast_mb_occ" else 0.002):
                    bad.append(f"{f}")
            report(c, not bad, f"motion blur vs 3D Layers, worst >32={100.0 * worst:.3f}% {' '.join(bad)}")
            if c in ("fast_mb_world", "fast_mb_cam"):  # animated: rendered one by one in the AE session too
                singles(c)
        elif c in ("fast_half", "fast_occlude_half") and not (a.shape[:2] == (H // 2, W // 2) and b.shape[:2] == (H // 2, W // 2)):
            report(c + " size", False, f"fast {a.shape[1]}x{a.shape[0]} normal {b.shape[1]}x{b.shape[0]} (want half)")
        elif c in ("fast_occlude", "fast_occlude_half") or c.startswith("fast_occ_"):
            # the copies behind the red plane hidden as AE's 3D hides them. Compared 3x3-averaged: the small copies'
            # checker differs by Fast's minification (not occlusion: 11/30), a copy wrongly shown or hidden stays
            # (without occlusion: hundreds of px > 32 after averaging)
            # fast_occlude_half's plane is turned: a few copies cross it, which AE draws through its order-dependent
            # fragment buffer and Fast by the depth at each pixel (11/30): room for those (without occlusion: 3.5%)
            db = np.abs(box3(a) - box3(b)).max(axis=2)
            ok = (db > 32).mean() <= (0.004 if c == "fast_occlude_half" else 0.0005) and db.mean() <= 2.0
            report(c, ok, f"3x3-averaged fast vs normal max={db.max():.1f} mean={db.mean():.3f} >32={100.0 * (db > 32).mean():.3f}%")
        elif c == "fast_half":
            size_ok = a.shape[:2] == (H // 2, W // 2) and b.shape[:2] == (H // 2, W // 2)
            report(c + " size", size_ok, f"fast {a.shape[1]}x{a.shape[0]} normal {b.shape[1]}x{b.shape[0]} (want half)")
            near(c, a, b, 2.0, 0.01)
        elif c == "fast_count0":
            dd = diff(a, b)
            report(c, dd.max() <= 1, f"fast vs normal (no copies) {stats(dd)}")
        elif c in ("fast_anim", "fast_camonly"):
            worst_mean, worst_frac, bad = 0.0, 0.0, []
            for f in range(30):
                pa, pb = frame(d, "fm_" + c, f), frame(d, "nm_" + c, f)
                if not pa.exists() or not pb.exists():
                    bad.append(f"{f}:missing")
                    continue
                dd = diff(load(pa), load(pb))
                worst_mean, worst_frac = max(worst_mean, dd.mean()), max(worst_frac, (dd > 32).mean())
                if dd.mean() > 2.0 or (dd > 32).mean() > 0.01:
                    bad.append(f"{f}:mean={dd.mean():.2f},>32={100 * (dd > 32).mean():.2f}%")
            report(c, not bad, f"30 frames fast vs normal: worst mean={worst_mean:.3f} >32={100 * worst_frac:.2f}% "
                               f"{' '.join(bad[:6])}")
            singles(c)
    print("FAST ALL PASS" if fails == 0 else f"FAST FAILURES: {fails}")
    return 0 if fails == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
