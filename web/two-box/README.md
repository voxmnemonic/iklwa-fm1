# The two-box page

CUdGEL and this synth in one browser page, joined by a virtual cable.
Live copy: https://claude.ai/artifact/P1tvKvycnTCDkkXVUtuubi

- `python3 mk.py` (run here) puts both .wasm files into page.html and writes index.html, the page to publish.
- `synth.wasm` is ../vs_wasm.c plus the engine and UI from the commit that named it DAGGeR. To rebuild it, run here:
  `clang --target=wasm32 -O2 -nostdlib -ffreestanding -mbulk-memory -DFM1_BLOCK_WORDS_WEB=256 -fvisibility=hidden -Wl,--no-entry -Wl,--export-dynamic -Wl,--initial-memory=4194304 -Wl,-z,stack-size=131072 -Wl,--strip-all -o synth.wasm ../vs_wasm.c ../../engine/vs_engine.c ../../ui/vs_ui.c ../../ui/vs_gfx.c`
- `cudgel.wasm` is cudgel_wasm.c plus CUdGEL's engine and UI at d676b02 (branch claude/usb-host-link).
  Compile it with that checkout on the include path.
- `t.js` is the Playwright check of index.html.
