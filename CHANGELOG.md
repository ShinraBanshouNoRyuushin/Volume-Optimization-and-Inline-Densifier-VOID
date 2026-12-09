# Changelog

All notable changes to **Volume Optimization and Inline Densifier (VOID)** are documented in this file.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.0.0] — 2026-12-09

### Added
- **Native C++23 Win32 + WOF Architecture (`VOID.exe`):** Complete ground-up C++23 rebuild replacing the legacy Python/Tkinter `COSGUIF` script (`~280 KB` portable ZIP, zero runtime dependencies, zero `/W4 /WX` compiler warnings).
- **Direct WOF API Compression Engine (`src/void_wof.hpp`, #4):** In-process `WofSetFileDataLocation` (`wofutil.dll`) with automatic `DeviceIoControl(FSCTL_SET_EXTERNAL_BACKING)` fallback supporting `LZX`, `XPRESS16K`, `XPRESS8K`, and `XPRESS4K`, plus an optional `compact.exe + JobObjectGuard` backend.
- **Lossless Decompress & Analyze-Only Modes (`src/void_engine.hpp`, #5):** Full `FSCTL_DELETE_EXTERNAL_BACKING` + legacy NTFS LZNT1 decompression and zero-write dry analysis mode.
- **Vibrant Dark/Void Win32 GUI & Dual Icons (`src/void_gui.hpp`, `res/void.ico`, #6):** Custom obsidian/violet/cyan/emerald dark theme, 4 live KPI cards, double-buffered animated status progress bar, live color-coded telemetry log, atomic `VOID.ini` persistence, and supersampled multi-resolution (`16..256px`) icon in both Windows System Tray (`NOTIFYICONDATAW`) and Window/Taskbar/EXE.
- **Windows VM CI/CD + Video-First LBBDSA Pipeline (`.github/workflows/ci_build_lbbdsa_release.yml`, #7):** Automated MSVC `/W4 /WX` build, 30-case live NTFS/WOF integration suite (`void_tests.exe`), desktop MP4 + PNG visual walkthrough, GDI/USER/Handle leak telemetry, and automated permanent release packaging with `SHA256SUMS.txt`.

### Fixed
- **Real On-Disk Savings Accounting (#1):** Replaced logical `os.path.getsize()` with Win32 `GetCompressedFileSizeW()` so physical NTFS allocation deltas are measured accurately (verified `25.42 MB → 196.00 KB`, `25.23 MB` reclaimed).
- **Accurate WOF/CompactOS Compression Detection (#2):** Replaced legacy `FILE_ATTRIBUTE_COMPRESSED` (`0x800`) check with `WofIsExternalFile()` + `FSCTL_GET_EXTERNAL_BACKING` + LZNT1 inspection (verified `100%` skip accuracy on already-compressed WOF files).
- **Zero Job Object Kernel Handle Leaks (#3):** Wrapped Windows Job Objects in RAII `JobObjectGuard` so every kernel handle is deterministically closed on scope exit.
