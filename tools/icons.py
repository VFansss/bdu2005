#!/usr/bin/env python3
"""Generate Windows (.ico) and Android (VectorDrawable) icons from media/logo.svg.

Uses only the Python standard library so builds never need external graphics tools.
"""

from __future__ import annotations

import argparse
import math
import re
import struct
import xml.etree.ElementTree as ET
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MASTER_SVG = ROOT / "media" / "logo.svg"
WINDOWS_ICO = ROOT / "packaging" / "windows" / "bomb2k5.ico"
ANDROID_DRAWABLE = ROOT / "android" / "app" / "src" / "main" / "res" / "drawable"

ICO_SIZES = (16, 24, 32, 48, 64, 128, 256)
SVG_NS = "{http://www.w3.org/2000/svg}"

TOKEN_RE = re.compile(r"[MmLlHhVvAaZz]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")


def parse_color(text: str) -> tuple[int, int, int]:
    text = text.strip().lstrip("#")
    if len(text) == 3:
        text = "".join(c * 2 for c in text)
    return int(text[0:2], 16), int(text[2:4], 16), int(text[4:6], 16)


def parse_path_primitives(d: str) -> list[tuple]:
    """Parse an SVG path (M/L/H/V/A/Z) into line segments and circular arcs."""
    tokens = TOKEN_RE.findall(d)
    primitives: list[tuple] = []
    i = 0
    cmd = ""
    x = y = sx = sy = 0.0

    def num() -> float:
        nonlocal i
        val = float(tokens[i])
        i += 1
        return val

    while i < len(tokens):
        if tokens[i].isalpha():
            cmd = tokens[i]
            i += 1
        if cmd in ("M", "m"):
            nx, ny = num(), num()
            if cmd == "m":
                nx += x
                ny += y
            x = sx = nx
            y = sy = ny
            cmd = "L" if cmd == "M" else "l"
        elif cmd in ("L", "l"):
            nx, ny = num(), num()
            if cmd == "l":
                nx += x
                ny += y
            primitives.append(("line", x, y, nx, ny))
            x, y = nx, ny
        elif cmd in ("H", "h"):
            nx = num()
            if cmd == "h":
                nx += x
            primitives.append(("line", x, y, nx, y))
            x = nx
        elif cmd in ("V", "v"):
            ny = num()
            if cmd == "v":
                ny += y
            primitives.append(("line", x, y, x, ny))
            y = ny
        elif cmd in ("A", "a"):
            rx, ry = abs(num()), abs(num())
            _rot = num()
            large_arc = int(num())
            sweep = int(num())
            nx, ny = num(), num()
            if cmd == "a":
                nx += x
                ny += y
            r = max(rx, ry)
            dx, dy = (x - nx) / 2.0, (y - ny) / 2.0
            d2 = dx * dx + dy * dy
            if d2 > 1e-12 and r > 0.0:
                if r * r < d2:
                    r = math.sqrt(d2)
                sq = max(0.0, (r * r - d2) / d2)
                coef = math.sqrt(sq) * (-1.0 if large_arc == sweep else 1.0)
                cx = (x + nx) / 2.0 + coef * dy
                cy = (y + ny) / 2.0 - coef * dx
                a1 = math.atan2(y - cy, x - cx)
                a2 = math.atan2(ny - cy, nx - cx)
                da = a2 - a1
                if sweep == 0 and da > 0:
                    da -= math.tau
                elif sweep == 1 and da < 0:
                    da += math.tau
                primitives.append(("arc", cx, cy, r, a1, da, x, y, nx, ny))
            x, y = nx, ny
        elif cmd in ("Z", "z"):
            if math.hypot(x - sx, y - sy) > 1e-9:
                primitives.append(("line", x, y, sx, sy))
            x, y = sx, sy
        else:
            raise ValueError(f"unsupported SVG path command: {cmd!r}")
    return primitives


def extract_shapes(svg_path: Path) -> tuple[float, list[dict]]:
    """Extract drawable shapes in paint order from a flat SVG."""
    root = ET.parse(svg_path).getroot()
    vb = [float(v) for v in root.attrib["viewBox"].split()]
    size = vb[2]
    shapes: list[dict] = []

    def walk(elem: ET.Element, inherited: dict[str, str]) -> None:
        attrs = dict(inherited)
        for key in ("fill", "stroke", "stroke-width", "stroke-linecap", "stroke-linejoin"):
            if key in elem.attrib:
                attrs[key] = elem.attrib[key]
        tag = elem.tag.replace(SVG_NS, "")
        if tag == "g":
            for child in elem:
                walk(child, attrs)
        elif tag == "circle":
            shapes.append({
                "kind": "circle",
                "cx": float(elem.attrib["cx"]),
                "cy": float(elem.attrib["cy"]),
                "r": float(elem.attrib["r"]),
                "fill": attrs.get("fill", "none"),
            })
        elif tag == "rect":
            shapes.append({
                "kind": "rect",
                "x": float(elem.attrib["x"]),
                "y": float(elem.attrib["y"]),
                "w": float(elem.attrib["width"]),
                "h": float(elem.attrib["height"]),
                "rx": float(elem.attrib.get("rx", "0")),
                "fill": attrs.get("fill", "none"),
            })
        elif tag == "path":
            shapes.append({
                "kind": "path",
                "d": elem.attrib["d"],
                "primitives": parse_path_primitives(elem.attrib["d"]),
                "fill": attrs.get("fill", "none"),
                "stroke": attrs.get("stroke", "none"),
                "stroke_width": float(attrs.get("stroke-width", "1")),
                "linecap": attrs.get("stroke-linecap", "butt"),
                "linejoin": attrs.get("stroke-linejoin", "miter"),
            })
        elif tag == "svg":
            for child in elem:
                walk(child, attrs)

    walk(root, {})
    return size, shapes


def seg_dist(px: float, py: float, x1: float, y1: float, x2: float, y2: float) -> float:
    dx, dy = x2 - x1, y2 - y1
    l2 = dx * dx + dy * dy
    if l2 <= 1e-12:
        return math.hypot(px - x1, py - y1)
    t = max(0.0, min(1.0, ((px - x1) * dx + (py - y1) * dy) / l2))
    return math.hypot(px - (x1 + t * dx), py - (y1 + t * dy))


def arc_sdf(px: float, py: float, cx: float, cy: float, r: float, a1: float, da: float,
            x1: float, y1: float, x2: float, y2: float, hw: float, cap: str) -> float:
    vx, vy = px - cx, py - cy
    dist_c = math.hypot(vx, vy)
    ang = math.atan2(vy, vx)
    rel = (ang - a1) % math.tau
    if da < 0:
        rel = (a1 - ang) % math.tau
    span = abs(da)
    if rel <= span:
        return abs(dist_c - r) - hw
    if cap == "round":
        return min(math.hypot(px - x1, py - y1), math.hypot(px - x2, py - y2)) - hw
    # Butt cap: distance to the two radial cap segments at a1 and a1 + da.
    a2 = a1 + da
    c1, s1 = math.cos(a1), math.sin(a1)
    c2, s2 = math.cos(a2), math.sin(a2)
    d1 = seg_dist(px, py, cx + (r - hw) * c1, cy + (r - hw) * s1, cx + (r + hw) * c1, cy + (r + hw) * s1)
    d2 = seg_dist(px, py, cx + (r - hw) * c2, cy + (r - hw) * s2, cx + (r + hw) * c2, cy + (r + hw) * s2)
    return min(d1, d2)


def shape_sdf(shape: dict, px: float, py: float) -> float:
    kind = shape["kind"]
    if kind == "circle":
        return math.hypot(px - shape["cx"], py - shape["cy"]) - shape["r"]
    if kind == "rect":
        rx = shape["rx"]
        mx = shape["x"] + shape["w"] * 0.5
        my = shape["y"] + shape["h"] * 0.5
        hx = shape["w"] * 0.5 - rx
        hy = shape["h"] * 0.5 - rx
        qx = abs(px - mx) - hx
        qy = abs(py - my) - hy
        return math.hypot(max(qx, 0.0), max(qy, 0.0)) + min(max(qx, qy), 0.0) - rx
    hw = shape["stroke_width"] * 0.5
    cap = shape["linecap"]
    best = 1e9
    for prim in shape["primitives"]:
        if prim[0] == "line":
            d = seg_dist(px, py, prim[1], prim[2], prim[3], prim[4]) - hw
        else:
            d = arc_sdf(px, py, *prim[1:], hw, cap)
        if d < best:
            best = d
    return best


def render_rgba(view_size: float, shapes: list[dict], size: int) -> bytearray:
    """Render shapes to a premultiplied-free RGBA buffer of size x size."""
    buf = bytearray(size * size * 4)
    scale = view_size / size
    inv_scale = size / view_size
    colors = [
        parse_color(s["fill"] if s["kind"] != "path" else s["stroke"])
        for s in shapes
    ]
    for py_i in range(size):
        py = (py_i + 0.5) * scale
        row_off = py_i * size * 4
        for px_i in range(size):
            px = (px_i + 0.5) * scale
            r = g = b = a = 0.0
            for shape, (sr, sg, sb) in zip(shapes, colors):
                d = shape_sdf(shape, px, py)
                cov = 0.5 - d * inv_scale
                if cov <= 0.0:
                    continue
                if cov > 1.0:
                    cov = 1.0
                # Porter-Duff source-over
                out_a = cov + a * (1.0 - cov)
                if out_a > 0.0:
                    r = (sr * cov + r * a * (1.0 - cov)) / out_a
                    g = (sg * cov + g * a * (1.0 - cov)) / out_a
                    b = (sb * cov + b * a * (1.0 - cov)) / out_a
                    a = out_a
            off = row_off + px_i * 4
            buf[off] = min(255, int(round(r)))
            buf[off + 1] = min(255, int(round(g)))
            buf[off + 2] = min(255, int(round(b)))
            buf[off + 3] = min(255, int(round(a * 255.0)))
    return buf


def encode_png(size: int, rgba: bytes | bytearray) -> bytes:
    stride = size * 4
    raw = bytearray()
    for y in range(size):
        raw.append(0)
        raw.extend(rgba[y * stride:(y + 1) * stride])

    def chunk(kind: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(kind + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")


def encode_ico(images: list[tuple[int, bytes]]) -> bytes:
    """Pack PNG-encoded images into a multi-size Windows ICO file."""
    header = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    entries = bytearray()
    body = bytearray()
    for size, png in images:
        dim = 0 if size >= 256 else size
        entries.extend(struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(png), offset))
        body.extend(png)
        offset += len(png)
    return header + bytes(entries) + bytes(body)


def fmt(value: float) -> str:
    return f"{value:g}"


def circle_to_path(cx: float, cy: float, r: float) -> str:
    return f"M{fmt(cx - r)},{fmt(cy)}a{fmt(r)},{fmt(r)} 0,1 1,{fmt(2 * r)} 0a{fmt(r)},{fmt(r)} 0,1 1,{fmt(-2 * r)} 0z"


def rect_to_path(x: float, y: float, w: float, h: float, rx: float) -> str:
    return (
        f"M{fmt(x + rx)},{fmt(y)}"
        f"h{fmt(w - 2 * rx)}a{fmt(rx)},{fmt(rx)} 0,0 1,{fmt(rx)} {fmt(rx)}"
        f"v{fmt(h - 2 * rx)}a{fmt(rx)},{fmt(rx)} 0,0 1,{fmt(-rx)} {fmt(rx)}"
        f"h{fmt(-(w - 2 * rx))}a{fmt(rx)},{fmt(rx)} 0,0 1,{fmt(-rx)} {fmt(-rx)}"
        f"v{fmt(-(h - 2 * rx))}a{fmt(rx)},{fmt(rx)} 0,0 1,{fmt(rx)} {fmt(-rx)}z"
    )


def android_color(color: str) -> str:
    return color.upper()


def vector_paths(shapes: list[dict], indent: str) -> list[str]:
    lines: list[str] = []
    for s in shapes:
        if s["kind"] == "circle":
            lines.append(
                f'{indent}<path android:fillColor="{android_color(s["fill"])}" '
                f'android:pathData="{circle_to_path(s["cx"], s["cy"], s["r"])}" />'
            )
        elif s["kind"] == "rect":
            lines.append(
                f'{indent}<path android:fillColor="{android_color(s["fill"])}" '
                f'android:pathData="{rect_to_path(s["x"], s["y"], s["w"], s["h"], s["rx"])}" />'
            )
        else:
            attrs = [
                f'android:strokeColor="{android_color(s["stroke"])}"',
                f'android:strokeWidth="{fmt(s["stroke_width"])}"',
            ]
            if s["linecap"] != "butt":
                attrs.append(f'android:strokeLineCap="{s["linecap"]}"')
            if s["linejoin"] != "miter":
                attrs.append(f'android:strokeLineJoin="{s["linejoin"]}"')
            attrs.append(f'android:pathData="{s["d"]}"')
            lines.append(f'{indent}<path {" ".join(attrs)} />')
    return lines


def write_android_drawables(shapes: list[dict]) -> None:
    ANDROID_DRAWABLE.mkdir(parents=True, exist_ok=True)
    # 1. In-app logo (64x64)
    logo_xml = "\n".join([
        '<?xml version="1.0" encoding="utf-8"?>',
        "<!-- Generated from media/logo.svg by tools/icons.py. -->",
        '<vector xmlns:android="http://schemas.android.com/apk/res/android"',
        '    android:width="64dp" android:height="64dp" android:viewportWidth="64" android:viewportHeight="64">',
        *vector_paths(shapes, "    "),
        "</vector>",
        "",
    ])
    (ANDROID_DRAWABLE / "logo.xml").write_text(logo_xml, encoding="utf-8", newline="\n")

    # 2. Adaptive launcher foreground (108x108, centred in safe zone)
    bomb_xml = "\n".join([
        '<?xml version="1.0" encoding="utf-8"?>',
        "<!-- Generated from media/logo.svg by tools/icons.py, inside the adaptive icon safe zone. -->",
        '<vector xmlns:android="http://schemas.android.com/apk/res/android"',
        '    android:width="108dp" android:height="108dp" android:viewportWidth="108" android:viewportHeight="108">',
        '    <group android:translateX="22" android:translateY="22">',
        *vector_paths(shapes, "        "),
        "    </group>",
        "</vector>",
        "",
    ])
    (ANDROID_DRAWABLE / "ic_bomb.xml").write_text(bomb_xml, encoding="utf-8", newline="\n")

    # 3. Monochrome launcher foreground for themed icons (outer ring + punched body + BDU)
    outer_ring = shapes[0]
    body = next(s for s in shapes if s["kind"] == "circle")
    bezel = next(s for s in shapes if s["kind"] == "rect")
    label = shapes[-1]
    cutout = rect_to_path(bezel["x"] + 1, bezel["y"] + 1, bezel["w"] - 2, bezel["h"] - 2, max(1.0, bezel["rx"] - 1))
    plain_xml = "\n".join([
        '<?xml version="1.0" encoding="utf-8"?>',
        "<!-- Generated from media/logo.svg by tools/icons.py, in one colour for themed icons. -->",
        '<vector xmlns:android="http://schemas.android.com/apk/res/android"',
        '    android:width="108dp" android:height="108dp" android:viewportWidth="108" android:viewportHeight="108">',
        '    <group android:translateX="22" android:translateY="22">',
        f'        <path android:strokeColor="#FFFFFF" android:strokeWidth="{fmt(outer_ring["stroke_width"])}" '
        f'android:pathData="{outer_ring["d"]}" />',
        f'        <path android:fillColor="#FFFFFF" android:fillType="evenOdd" '
        f'android:pathData="{circle_to_path(body["cx"], body["cy"], body["r"])}{cutout}" />',
        f'        <path android:strokeColor="#FFFFFF" android:strokeWidth="2.4" '
        f'android:strokeLineCap="round" android:strokeLineJoin="round" android:pathData="{label["d"]}" />',
        "    </group>",
        "</vector>",
        "",
    ])
    (ANDROID_DRAWABLE / "ic_bomb_plain.xml").write_text(plain_xml, encoding="utf-8", newline="\n")


def generate(svg_path: Path = MASTER_SVG, preview: Path | None = None) -> None:
    view_size, shapes = extract_shapes(svg_path)
    images = [(size, encode_png(size, render_rgba(view_size, shapes, size))) for size in ICO_SIZES]
    WINDOWS_ICO.parent.mkdir(parents=True, exist_ok=True)
    WINDOWS_ICO.write_bytes(encode_ico(images))
    write_android_drawables(shapes)
    if preview is not None:
        preview.parent.mkdir(parents=True, exist_ok=True)
        preview.write_bytes(images[-1][1])


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate Windows and Android icons from media/logo.svg")
    parser.add_argument("--preview", type=Path, help="also write a 256x256 PNG preview here")
    args = parser.parse_args(argv)
    generate(MASTER_SVG, args.preview)
    print(f"[icons] Wrote {WINDOWS_ICO.relative_to(ROOT)} and Android drawables from {MASTER_SVG.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
