"""Build the PC preview of the clock face and render it to face.png.

Usage (PowerShell), from this folder:
    git clone --depth 1 -b v9.5.0 https://github.com/lvgl/lvgl.git
    python build_sim.py lvgl

Needs gcc on PATH. Output: face.png (what the round panel would show right now,
with made-up weather) and setup.png (the keyboard setup screen).
"""
import concurrent.futures
import pathlib
import struct
import subprocess
import sys
import zlib

here = pathlib.Path(__file__).resolve().parent
main = here.parent / "main"
lvgl = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "lvgl").resolve()
obj = here / "build"
obj.mkdir(exist_ok=True)

FLAGS = [
    "-O1", "-w", "-I", str(lvgl), "-I", str(main), "-I", str(here),
    "-DLV_CONF_SKIP", "-DLV_COLOR_DEPTH=32", "-DLV_MEM_SIZE=(16*1024*1024)",
    "-DLV_FONT_MONTSERRAT_20=1", "-DLV_FONT_MONTSERRAT_28=1", "-DLV_FONT_MONTSERRAT_48=1",
    "-DLV_LVGL_H_INCLUDE_SIMPLE", "-DLV_USE_OS=LV_OS_NONE",
    "-include", str(here / "sim_compat.h"),
]
sources = sorted((lvgl / "src").rglob("*.c")) + [
    main / "face.c", main / "almanac.c", main / "rim.c", main / "mt_font_time.c", main / "setup_ui.c", main / "mt_font_mono.c",
    here / "sim_main.c",
]


def compile_one(item):
    i, src = item
    out = obj / f"{i:04d}_{src.stem}.o"
    if out.exists() and out.stat().st_mtime > src.stat().st_mtime:
        return out
    subprocess.run(["gcc", *FLAGS, "-c", str(src), "-o", str(out)], check=True)
    return out


with concurrent.futures.ThreadPoolExecutor(8) as pool:
    objects = list(pool.map(compile_one, enumerate(sources)))

exe = obj / "mt_sim.exe"
rsp = obj / "objects.rsp"
rsp.write_text("\n".join(str(o).replace("\\", "/") for o in objects))
subprocess.run(["gcc", f"@{rsp}", "-lm", "-o", str(exe)], check=True)

W = H = 800


def chunk(tag, body):
    return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body))


def render(name, *args):
    """Run the simulator and turn its BGRA frame into <name>.png, greying out
    everything outside the round panel."""
    raw = obj / f"{name}.bgra"
    subprocess.run([str(exe), str(raw), *args], check=True)
    data = raw.read_bytes()
    rows = bytearray()
    for y in range(H):
        rows.append(0)
        for x in range(W):
            if (x - 399.5) ** 2 + (y - 399.5) ** 2 > 400 ** 2:
                rows += b"\x20\x20\x20"
            else:
                b, g, r = data[(y * W + x) * 4:(y * W + x) * 4 + 3]
                rows += bytes((r, g, b))
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0)) \
        + chunk(b"IDAT", zlib.compress(bytes(rows), 6)) + chunk(b"IEND", b"")
    (here / f"{name}.png").write_bytes(png)
    print("wrote", here / f"{name}.png")


render("face")
render("setup", "setup")
