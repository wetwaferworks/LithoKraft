"""Strip custom sections from the publish wasm and build the LKP2 pack (no network, no paths baked)."""
import hashlib, shutil, subprocess, sys
from pathlib import Path

def strip_custom(data: bytes) -> bytes:
    assert data[:4] == b"\x00asm"
    out, i = bytearray(data[:8]), 8
    while i < len(data):
        start, sid = i, data[i]; i += 1
        n = sh = 0
        while True:
            b = data[i]; i += 1; n |= (b & 0x7F) << sh
            if b < 0x80: break
            sh += 7
        if sid != 0: out += data[start:i + n]
        i += n
    return bytes(out)

def main(tree: str, build: str) -> int:
    tree, build = Path(tree), Path(build)
    out = build / "out"; out.mkdir(parents=True, exist_ok=True)
    for src, name in (("LithoKraft", "LithoKraft"), ("LithoKraft-single", "LithoKraft-single")):
        raw = (build / src).read_bytes()
        shutil.copyfile(build / src, out / f"{name}.wasm")
        st = strip_custom(raw)
        (out / f"{name}-stripped.wasm").write_bytes(st)
        print(name, len(raw), hashlib.sha256(raw).hexdigest(), "stripped", len(st), hashlib.sha256(st).hexdigest())
    # Regenerate the staged engine assets from engine/assets first: lkpack.py
    # packs wasm/stage/engine-assets as-is, and a stale stage silently ships
    # old shaders in the pack (2026-12-18: the staged hud.frag/hud.vert
    # predated the textured-icon HUD shader, so web inventory/hotbar icons
    # drew as font-glyph fragments while native builds were fine).
    r = subprocess.run([sys.executable, str(tree / "wasm" / "translate_shaders.py")], cwd=str(tree))
    if r.returncode: return r.returncode
    r = subprocess.run([sys.executable, str(tree / "wasm" / "lkpack.py"), str(tree), str(out / "LithoKraft.lkp2")], cwd=str(tree))
    if r.returncode: return r.returncode
    pk = (out / "LithoKraft.lkp2").read_bytes()
    print("lkp2", len(pk), hashlib.sha256(pk).hexdigest())
    return 0

if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1], sys.argv[2]))
