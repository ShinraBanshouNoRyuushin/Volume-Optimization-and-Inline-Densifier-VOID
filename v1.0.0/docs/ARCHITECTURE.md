# VOID Architecture Overview

## Pipeline Stages

1. **Phase 1a — Parallel Volume Enumeration:** High-concurrency directory scan skipping symlinks/junctions to prevent cycles while capturing file metadata inline.
2. **Phase 1b — Compressibility Estimation:** Bounded-memory worker pool evaluating extension heuristics (`Fast`) or 64 KiB `zlib` ratio probes (`Accurate`).
3. **Phase 2 — Inline WOF Densification:** Concurrency-governed Windows Overlay Filter compression (`LZX`, `XPRESS16K`, `XPRESS8K`, `XPRESS4K`) with real allocated-byte accounting (`GetCompressedFileSizeW`), WOF reparse detection, Pause/Resume/Stop controls, and clean Win32 handle lifecycle.
