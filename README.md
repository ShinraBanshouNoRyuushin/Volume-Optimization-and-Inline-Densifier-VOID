<p align="center">
  <img src="docs/assets/hero-banner.svg" alt="VOID — Volume Optimization and Inline Densifier" width="100%" />
</p>

<p align="center">
  <a href="https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/releases"><img src="https://img.shields.io/github/v/release/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID?style=for-the-badge&color=8b5cf6&label=RELEASE&include_prereleases" alt="Release" /></a>
  <a href="https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/actions"><img src="https://img.shields.io/badge/PLATFORM-WINDOWS%2010%20%2F%2011%20(x64)-06b6d4?style=for-the-badge" alt="Platform" /></a>
  <a href="#-architecture"><img src="https://img.shields.io/badge/ENGINE-WOF%20%2F%20COMPACTOS%20NTFS-10b981?style=for-the-badge" alt="WOF Engine" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/github/license/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID?style=for-the-badge&color=6366f1" alt="License" /></a>
</p>

<p align="center">
  <strong>High-throughput Windows 10/11 transparent NTFS/WOF volume optimizer &amp; inline densifier — reclaiming wasted disk allocation with LZX / XPRESS16K / XPRESS8K / XPRESS4K while keeping every file 100% natively readable.</strong>
</p>

<p align="center">
  <a href="#-why-void-exists">Why VOID Exists</a> •
  <a href="#-core-capabilities">Core Capabilities</a> •
  <a href="#-architecture">Architecture</a> •
  <a href="#-version-history--live-diffs">Version History &amp; Diffs</a> •
  <a href="#-lbbdsa-verification">LBBDSA Verification</a> •
  <a href="#-documentation--governance">Docs &amp; Governance</a>
</p>

## Why VOID Exists

Modern Windows 10 and 11 installations, game libraries, and SDK trees routinely waste tens of gigabytes of NTFS disk allocation on highly compressible assets. Legacy compression tools either rely on slow single-threaded `compact.exe` invocations, misreport logical file size instead of real on-disk allocation (`GetCompressedFileSizeW`), confuse legacy NTFS LZNT1 flags (`FILE_ATTRIBUTE_COMPRESSED`) with modern WOF backing, or lack real-time pause/resume, decompression, and memory-bounded controls.

- **True WOF / CompactOS Allocation Reclaim:** Targets Windows Overlay Filter (`WOF`) transparent compression (`LZX`, `XPRESS16K`, `XPRESS8K`, `XPRESS4K`) with real on-disk byte accounting via `GetCompressedFileSizeW`.
- **Bounded Multi-Stage Pipeline:** Parallel `FindNextFileW` enumeration, compressibility pre-estimation (`Fast` extension filter + `Accurate` 64 KiB `zlib` sampling), and concurrency-capped compression workers.
- **Full Operational Control:** Designed for live Pause/Resume/Stop, Analyze-Only dry inspection, Decompress (`/u`) rollback, and zero-leak Windows Job Object resource governance.
- **Flagship UI/UX & Dual-Icon Standard:** Built to the Control Division universal standard — vibrant, punchy, interactive UI, crisp system-tray + window/executable icons, and full clean-room Windows VM LBBDSA verification before every release.

## Core Capabilities

| Subsystem | Design & Implementation |
| :--- | :--- |
| **Parallel Volume Scanner** | Multi-threaded `os.scandir` / Win32 `FindNextFileW` directory traversal with junction/symlink loop protection |
| **Compressibility Estimator** | Memory-flat bounded worker pool supporting zero-I/O extension heuristics and 64 KiB `zlib` ratio sampling |
| **WOF Compression Engine** | Supports `LZX`, `XPRESS16K`, `XPRESS8K`, and `XPRESS4K` with accurate WOF reparse detection & real allocated-byte savings |
| **GUI & System Tray** | Polished dark/vibrant interactive desktop frontend with dual tray + normal application icon & live telemetry |
| **QA & Release Pipeline** | Automated clean-room Windows VM LBBDSA (video-first + pixel-audited PNGs + zero-warning CI + `SHA256SUMS.txt`) |

## Architecture

```mermaid
flowchart LR
    A[Target Volume / Directory] --> B[Phase 1a: Parallel Scanner]
    B --> C[Phase 1b: Compressibility Estimator]
    C --> D[Phase 2: Bounded WOF Compression Workers]
    D --> E[GetCompressedFileSizeW Telemetry]
    E --> F[Interactive GUI & System Tray Status]
```

## Version History & Live Diffs

- **Current Status:** Repository initialized & hardened under the 12-Surface Flagship Standard; initial flagship implementation (`v1.0.0`) is under active development in `Volume Optimization and Inline Densifier (VOID) Development`.
- **Version Control Architecture:** Uses the Control Division Hybrid mechanism — latest-only `Master` branch, [`old-versions`](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/tree/old-versions) source archive + annotated diff index, and linear [`version-timeline`](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/tree/version-timeline) (`history/<ver>` / `history/latest`).
- **Release History:** See [`CHANGELOG.md`](CHANGELOG.md).

## LBBDSA Verification

Every release of **VOID** undergoes **Loop-Based Biphasic Dual-System Audit (LBBDSA)** inside clean-room `windows-latest` GitHub Actions VMs:
- **Zero-Warning Builds & Unit Tests** (`0` compiler warnings, `0` CI annotations)
- **Video-First Visual QA + Pixel-Audited PNGs** across all interactive UI states, colors, contours, and dual tray/window icons
- **Real NTFS/WOF Allocation Telemetry** verifying exact before/after on-disk savings and `0` leaked Win32 handles or orphan processes

## Documentation & Governance

- [Architecture Overview](docs/ARCHITECTURE.md)
- [Contributing Guidelines](CONTRIBUTING.md)
- [Security Policy](SECURITY.md)
- [Code of Conduct](CODE_OF_CONDUCT.md)
- [Support](SUPPORT.md)
- [MIT License](LICENSE)
