#!/usr/bin/env python3
"""Versión para Mac de tools/Build-Web.ps1 -LocalPreview (FM1 Open).

Uso (desde la raíz de fm1_open):
  python3 -I tools/build_web_mac.py . ../tools/wasi-sdk-27.0-arm64-macos
Compila app/ + web/ + third_party/midirain-core a WebAssembly y genera build/preview/index.html.
"""
import base64, hashlib, html, json, pathlib, re, subprocess, sys

root = pathlib.Path(sys.argv[1]).resolve()
wasi = pathlib.Path(sys.argv[2]).resolve()

def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()

# --- compilar (mismas opciones que Build-Web.ps1) ---
inputs = {}
for d in ("app", "web", "third_party/synth", "third_party/midirain-core/src", "third_party/midirain-core/include"):
    for f in (root / d).rglob("*"):
        name = f.relative_to(root).as_posix()
        if f.is_file() and not name.startswith("app/board/") and f.suffix in (".c", ".h", ".inc"):
            inputs[name] = sha(f)
inputs["tools/Build-Web.ps1"] = sha(root / "tools/Build-Web.ps1")
for f in (root / "sdk/include").glob("*.h"):
    inputs["sdk/include/" + f.name] = sha(f)
names = sorted(inputs)
source_hash = hashlib.sha256("\n".join(f"{n}:{inputs[n]}" for n in names).encode()).hexdigest()

out = root / "build/web"; out.mkdir(parents=True, exist_ok=True)
wasm = out / "simulator.wasm"
cmd = [str(wasi / "bin/clang"), f"--sysroot={wasi / 'share/wasi-sysroot'}",
       "-std=c11", "-O2", "-fwrapv", "-fno-fast-math", "-ffp-contract=off",
       "-DFM1_HOST_TEST", "-DFM1_OPEN_WEB", "-DMR_HOST_FONT", "-DMR_NO_HELD", "-DMR_NO_GLOW", "-Wall", "-Wextra", "-Werror",
       "-Wno-unused-function", "-Wno-array-parameter", "-mexec-model=reactor"]
cmd += ["-I" + str(root / d) for d in ("web/engine", "web/synth", "third_party/synth", "sdk/include", "app/synth", "app",
                                      "third_party/midirain-core/include", "third_party/midirain-core/src")]
cmd += [str(root / n) for n in names if n.endswith(".c") and not n.startswith("sdk/")]
cmd += ["-Wl,--strip-all", "-Wl,-z,stack-size=131072", "-Wl,--initial-memory=4194304",
        "-Wl,--max-memory=33554432", "-o", str(wasm)]
print("Compilando el simulador…")
subprocess.run(cmd, check=True)

# --- montar la página ---
m = re.search(r'(?m)^#define FM1_RELEASE_VERSION "(V(?:0[1-9]|[1-9][0-9]{1,2}))"\s*$',
              (root / "app/version.h").read_text(encoding="utf-8"))
if not m: sys.exit("Falta FM1_RELEASE_VERSION en app/version.h")
simulation = json.dumps({"schema": 1, "release_version": m.group(1), "sha256": sha(wasm),
                         "source_sha256": source_hash, "sample_bank": "synthesized-demo",
                         "data": base64.b64encode(wasm.read_bytes()).decode()}, separators=(",", ":"))
web = (root / "sdk/Update.html.in").read_text(encoding="utf-8")
web = re.sub(r'<a\b[^>]*href="/\*FM1_SOURCE_URL\*/"[^>]*>(.*?)</a>', r"<span>\1 (local preview)</span>", web)
notices = ["APP: GPLv3 with the FM1 SDK linking exception; no warranty. SDK and firmware resources have "
           "separate redistribution terms in THIRD_PARTY.md. Source: "]
mv = re.search(r'(?m)^#define MIDIRAIN_FM1_VERSION "([^"]+)"', (root / "app/version.h").read_text(encoding="utf-8"))
if not mv: sys.exit("Falta MIDIRAIN_FM1_VERSION en app/version.h")
notices.append(f"midirain-fm1 {mv.group(1)} (midirain-core MIT)")
for f in ("THIRD_PARTY.md", "LICENSE.md"):
    notices.append(f"\n===== {f} =====\n" + (root / f).read_text(encoding="utf-8"))
rep = {
    "/*FM1_SOURCE_URL*/": "",
    "/*FM1_PAYLOAD*/": "const FM1_PACKAGE = null;",
    "/*FM1_SIMULATOR*/": "const FM1_SIMULATOR = " + simulation + ";",
    "/*FM1_I18N*/": (root / "sdk/I18n.js").read_text(encoding="utf-8"),
    "/*FM1_SCRIPT*/": (root / "sdk/WebUpdate.js").read_text(encoding="utf-8"),
    "/*FM1_SIM_SCRIPT*/": (root / "sdk/Simulator.js").read_text(encoding="utf-8"),
    "/*FM1_SAMPLE_SCRIPT*/": (root / "sdk/Samples.js").read_text(encoding="utf-8"),
    "/*FM1_NOTICES*/": html.escape("\n".join(notices), quote=True),
}
for k, v in rep.items(): web = web.replace(k, v)
if re.search(r"/\*FM1_[A-Z_]+\*/", web): sys.exit("Queda un marcador sin rellenar")
dest = root / "build/preview/index.html"; dest.parent.mkdir(parents=True, exist_ok=True)
dest.write_text(web, encoding="utf-8")
print("Vista previa:", dest)
