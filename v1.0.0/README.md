<div align="center">
  <img src="docs/assets/hero-banner.svg" alt="VOID — Volume Optimization and Inline Densifier" width="100%" />

  <br/>

  [![CI & Windows VM LBBDSA](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/actions/workflows/ci_build_lbbdsa_release.yml/badge.svg)](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/actions/workflows/ci_build_lbbdsa_release.yml)
  [![Latest Release](https://img.shields.io/github/v/release/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID?color=8b5cf6&style=flat-square)](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/releases/latest)
  [![Language](https://img.shields.io/badge/C%2B%2B-23%20Native%20Win32-06b6d4?style=flat-square)](CMakeLists.txt)
  [![Platform](https://img.shields.io/badge/Platform-Windows%2010%2F11%20x64%20NTFS-10b981?style=flat-square)](docs/ARCHITECTURE.md)
  [![License](https://img.shields.io/github/license/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID?color=38bdf8&style=flat-square)](LICENSE)

  **Native C++23 Windows NTFS / WOF Transparent Inline Volume Densifier** — reclaiming gigabytes on-disk via Windows Overlay Filter (`FSCTL_SET_EXTERNAL_BACKING` / `WofSetFileDataLocation`) with zero process-spawn overhead, exact `GetCompressedFileSizeW` accounting, lossless Decompress & Analyze-Only modes, and a vibrant Dark/Void Win32 GUI.
</div>

## Table of Contents

- [Live Demo & Windows VM Screenshots](#live-demo--windows-vm-screenshots)
- [Quick Start (Perpetual One-Liner)](#quick-start-perpetual-one-liner)
- [What VOID Fixes vs. Legacy COSGUIF](#what-void-fixes-vs-legacy-cosguif)
- [Core Architecture & Engine Modes](#core-architecture--engine-modes)
- [Live Windows VM LBBDSA Verification](#live-windows-vm-lbbdsa-verification)
- [CLI & Automation Flags](#cli--automation-flags)
- [Building from Source (C++23 / MSVC)](#building-from-source-c23--msvc)
- [Configuration (`VOID.ini`)](#configuration-voidini)
- [Security, Governance & Version History](#security-governance--version-history)

## Live Demo & Windows VM Screenshots

<div align="center">
  <img src="docs/assets/demo.gif" alt="VOID v1.0.0 Live Windows VM Walkthrough" width="88%" />
  <br/>
  <em>Real-time Windows Server 2025 VM desktop capture: Launch → Direct WOF LZX Compression (94.7 MB/s, 99.2% reduction) → Analyze-Only WOF Skip → Lossless Decompression.</em>
</div>

| Launch & Hardware Detection | Direct WOF LZX Compression Complete |
| :---: | :---: |
| ![VOID Launch Idle](docs/assets/screenshots/01_void_launch_idle.png) | ![VOID Compress Complete](docs/assets/screenshots/02_void_compress_active.png) |
| **Analyze-Only (100% WOF Skip Verified)** | **Lossless WOF Decompression Verified** |
| ![VOID Analyze Complete](docs/assets/screenshots/03_void_analyze_complete.png) | ![VOID Decompress Verify](docs/assets/screenshots/04_void_decompress_verify.png) |

## Quick Start (Perpetual One-Liner)

Download and launch the latest portable 64-bit release (`VOID.exe`, ~280 KB zipped, zero runtime dependencies) directly from PowerShell:

```powershell
$d = "$env:LOCALAPPDATA\VOID"; New-Item -ItemType Directory -Force $d | Out-Null
$r = Invoke-RestMethod "https://api.github.com/repos/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/releases/latest"
$a = $r.assets | Where-Object { $_.name -like "VOID_*_Win64.zip" } | Select-Object -First 1
Invoke-WebRequest $a.browser_download_url -OutFile "$d\VOID.zip"
Expand-Archive "$d\VOID.zip" -DestinationPath $d -Force; Start-Process "$d\VOID.exe"
```

Or download `VOID_v1.0.0_Win64.zip` manually from the [Latest Release](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/releases/latest) and verify its integrity against `SHA256SUMS.txt`.

## What VOID Fixes vs. Legacy COSGUIF

VOID is a ground-up native **C++23** engineering successor to the legacy Python/Tkinter `CompactOS GUI Frontend (COSGUIF)` script, eliminating every architectural bottleneck and kernel defect:

| Defect / Gap in Legacy COSGUIF | Root Cause in Legacy Script | Permanent Fix in VOID v1.0.0 (C++23) | Issue |
| :--- | :--- | :--- | :---: |
| **Actual space saved always reported `0 B`** | Used `os.path.getsize()` (logical byte length, which WOF keeps unchanged) | Uses Win32 `GetCompressedFileSizeW()` for true physical NTFS cluster allocation before & after every operation | [#1](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/issues/1) |
| **Skip already-compressed files missed WOF files** | Checked `FILE_ATTRIBUTE_COMPRESSED` (`0x800`), which only detects legacy LZNT1 | Queries `WofIsExternalFile()` (`wofutil.dll`) + `FSCTL_GET_EXTERNAL_BACKING` fallback + legacy LZNT1 | [#2](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/issues/2) |
| **Windows Job Object kernel handle leaked per file** | `CreateJobObjectW()` handle was never closed after `compact.exe` exited | Deterministic RAII `JobObjectGuard` closes every Job handle on scope exit (`0` handle leaks verified) | [#3](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/issues/3) |
| **Heavy per-file `compact.exe` process-spawn overhead** | Spawned a brand-new OS process for every single file | Direct in-process WOF API (`WofSetFileDataLocation` / `FSCTL_SET_EXTERNAL_BACKING`) with optional `compact.exe + Job Guard` fallback | [#4](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/issues/4) |
| **No Decompress or Analyze-Only mode** | Hardcoded one-way compression only | Full **Compress**, **Analyze-Only** (zero-write inspection), and lossless **Decompress** (`FSCTL_DELETE_EXTERNAL_BACKING` + LZNT1 clear) | [#5](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/issues/5) |
| **35 MB Python/Tkinter bundle & generic styling** | Bundled interpreter + single-threaded Tk UI | Standalone native Win32 C++23 binary (~280 KB ZIP), Dark/Void UI, 4 live KPI cards, animated progress bar, dual Tray + Window/EXE icon, atomic `VOID.ini` | [#6](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/issues/6) |

## Core Architecture & Engine Modes

- **Direct WOF API Engine (Default):** Invokes `WofSetFileDataLocation` (`wofutil.dll`) with automatic `DeviceIoControl(FSCTL_SET_EXTERNAL_BACKING)` fallback across all 4 Windows CompactOS algorithms (`LZX`, `XPRESS16K`, `XPRESS8K`, `XPRESS4K`).
- **Safe Bounded Parallelism:** Separate configurable **I/O Enumeration** and **Compression Worker** thread pools with clean `Pause` / `Resume` / `Stop` coordination and `JobObjectGuard` RAM cap enforcement for the optional `compact.exe` backend.
- **Zero-I/O & 64 KiB LZ77 Estimation:** Choose between instant extension-based heuristics (`Fast heuristic`) or a pure C++23 64 KiB sliding-window LZ77 compressibility probe (`Accurate`).
- **Dual Icon & System Tray Integration:** Supersampled multi-resolution (`16×16` to `256×256`) custom `void.ico` embedded in `VOID.exe`, titlebar, taskbar, Alt-Tab switcher, and live Windows System Tray (`NOTIFYICONDATAW`) with context menu and optional minimize-to-tray.
- **Full Technical Reference:** See [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

## Live Windows VM LBBDSA Verification

Every release is built and audited directly on a clean `windows-latest` (Windows Server 2025 x64) GitHub Actions VM under strict `/W4 /WX` (zero compiler warnings, zero CI annotations):

| Verification Gate | Measured Result (Live Windows VM) | Status |
| :--- | :--- | :---: |
| **C++23 MSVC `/W4 /WX` Build** | `0` warnings, `0` errors, `0` CI annotations | PASS |
| **Unit & Live NTFS/WOF Suite (`void_tests.exe`)** | `30 / 30` passed (Compress, `GetCompressedFileSizeW`, `WofIsExternalFile` skip, Decompress, Job Guard) | PASS |
| **Live GUI LZX Compression (49-file corpus)** | `25.42 MB` → `196.00 KB` (**`25.23 MB` reclaimed**, `99.2%` reduction, `94.7 MB/s` in `0.27s`) | PASS |
| **Live GUI Analyze-Only Second Pass** | `0 / 49` candidates selected (`100%` WOF-compressed skip accuracy, `0` files modified) | PASS |
| **Live GUI Lossless Decompression** | `49 / 49` files restored (`25.42 MB` on-disk, `47.0 MB/s`, byte-for-byte identical) | PASS |
| **Dual Icon & Leak Audit** | `tray_icon_active: true`, `window_icon_loaded: true`, `GDI: 42→40`, `USER: 67→66`, `0` orphan processes | PASS |

## CLI & Automation Flags

```text
VOID.exe                       Launch the native Dark/Void Win32 GUI
VOID.exe --self-test           Run built-in hardware, WOF loader, and icon self-check (exit 0 on pass)
VOID.exe --lbbdsa-demo <dir> <report.json>
                               Run automated Compress → Analyze → Decompress visual & telemetry audit
```

## Building from Source (C++23 / MSVC)

Requirements: Windows 10/11 or Windows Server 2022/2025 x64, CMake 3.24+, Visual Studio 2022/2026 (MSVC C++23).

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
.\build\Release\void_tests.exe
.\build\Release\VOID.exe --self-test
```

## Configuration (`VOID.ini`)

VOID stores settings atomically (`VOID.ini.tmp` → `MoveFileExW(..., MOVEFILE_REPLACE_EXISTING)`) beside `VOID.exe`, covering target folder, algorithm, engine backend, exclusions (exact/subtree paths + substring keywords), thread counts, RAM cap, tray behavior, and live-reloadable dark theme hex colors.

## Security, Governance & Version History

- **License:** [MIT License](LICENSE)
- **Changelog:** [CHANGELOG.md](CHANGELOG.md)
- **Version History & Live Diffs:** [`old-versions` branch](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/tree/old-versions) · [`version-timeline` branch](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/tree/version-timeline)
- **Security Policy:** [SECURITY.md](SECURITY.md) · **Contributing:** [CONTRIBUTING.md](CONTRIBUTING.md)
