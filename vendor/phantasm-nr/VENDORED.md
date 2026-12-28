# Vendored: Phantasm's neural rendering library

SNC:PHANTASM-NR in `compat/upstream.json`. Copied from Phantasm (MIT, Copyright (c) 2026 Severause, `LICENSE` here)
at its main branch of 26 Dec 2026 (Phantasm 1.3.5's NR), for Oculory's own DLSS NR over the pictures it takes
(`src/Neural.cpp`, 2.0.8).

| Here | Phantasm | Built into |
|---|---|---|
| `nr/PhantasmNR.cpp`, `nr/PhantasmNR.h`, `nr/Ngx.h`, `nr/PhantasmNR.def` | `native/nr/` | `OculoryNR.dll` (needs Khronos's Vulkan headers: `OCULORY_NR_VULKAN`) |
| `src/core/NeuralLayerCore.h`, `StillFenceCore.h`, `LiveNeuralCore.h` | `native/src/core/` | `OculoryNR.dll` |
| `src/NeuralInProc.cpp/.h`, `src/NeuralSource.cpp/.h`, `src/core/NeuralSourceCore.h` | `native/src/`, `native/src/core/` | `Oculory.dll` |

Changed from Phantasm's copies, nothing else:
- `nr/PhantasmNR.def`: `LIBRARY OculoryNR` (was `PhantasmNRInProc`), and its comment.
- `src/NeuralSource.cpp`: the private copies of NVIDIA's library go under `%LOCALAPPDATA%\Oculory\NR` (was
  `...\Phantasm\NR`), so Oculory's copy is never the module Phantasm's NR runs from.

`compat/check.py --upstream phantasm=PATH` compares a newer Phantasm's files with the hashes of the copies taken.
