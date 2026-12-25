"""Analyze registered pose pairs for the raylib attack shader. Run only when art changes."""
from pathlib import Path

import cv2
import numpy as np

ROOT = Path(__file__).resolve().parents[1] / "assets"
# Coordinates match Preview's boot anchors and relative heights after ImageAlphaCrop.
POSES = [
    ("", .47, 1.0),
    ("-ready", .47, .94),
    ("-windup", .48, .87),
    ("-sink", .47, .78),
    ("-crouch", .46, .68),
    ("-push", .41, .74),
    ("-slash", .36, .86),
]
WIDTH, HEIGHT = 512, 384
FOOT = (208, 352)
UNIT = 320


def features(name, anchor, height):
    rgba = cv2.imread(str(ROOT / "heroes" / f"sunshine-ice{name}.png"), cv2.IMREAD_UNCHANGED)
    x, y, w, h = cv2.boundingRect((rgba[:, :, 3] > 12).astype(np.uint8))
    cropped = rgba[y:y+h, x:x+w]
    alpha = cropped[:, :, 3] / 255.
    gray = cv2.cvtColor(cropped, cv2.COLOR_BGRA2GRAY)
    # Preserve contrast at both dark outlines and bright metal edges.
    signal = (gray * alpha + 174 * (1-alpha)).astype(np.uint8)
    scale = height * UNIT / h
    filtered = cv2.GaussianBlur(signal, (0, 0), .5 / scale)
    transform = np.float32([[scale, 0, FOOT[0] - anchor*w*scale],
                            [0, scale, FOOT[1] - h*scale]])
    return cv2.warpAffine(filtered, transform, (WIDTH, HEIGHT), borderValue=174)


def motion(a, b):
    dis = cv2.DISOpticalFlow_create(cv2.DISOPTICAL_FLOW_PRESET_MEDIUM)
    dis.setFinestScale(0)
    dis.setGradientDescentIterations(32)
    dis.setVariationalRefinementIterations(10)
    flow = dis.calc(a, b, None)
    # Suppress isolated matches on highlights and thin scarf/blade edges.
    flow = cv2.GaussianBlur(flow, (0, 0), 3.2)
    return cv2.resize(flow, (WIDTH//2, HEIGHT//2), interpolation=cv2.INTER_AREA)


if __name__ == "__main__":
    cv2.setNumThreads(1)
    frames = [features(*p) for p in POSES]
    out = ROOT / "motion"
    out.mkdir(exist_ok=True)
    for i, j in [(n, n+1) for n in range(6)] + [(2, 5)]:
        vectors = np.dstack([motion(frames[i], frames[j]), motion(frames[j], frames[i])])
        packed = np.rint(vectors + 128).clip(0, 255).astype(np.uint8)
        # RG = forward xy, BA = backward xy. These are data, including the alpha channel.
        if not cv2.imwrite(str(out / f"rogue-{i}-{j}.png"), packed[:, :, [2, 1, 0, 3]]):
            raise OSError("Cannot write flow texture")
