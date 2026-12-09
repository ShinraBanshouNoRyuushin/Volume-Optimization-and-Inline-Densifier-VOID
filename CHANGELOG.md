# Changelog

All notable changes to **Volume Optimization and Inline Densifier (VOID)** are documented in this file.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.1.0] — 2026-12-09

### Added
- **PyQt6/PySide6-Grade GDI+ UI Overhaul (`src/void_gui.hpp`, #8):** Replaced all legacy Win95 `WS_EX_CLIENTEDGE` 3D borders and harsh white radio buttons/checkboxes with bespoke anti-aliased GDI+ (`gdiplus.lib`) controls — segmented Mode pill bar (`Compress` / `Analyze` / `Decompress`), glowing custom radio pills, smooth pill toggle switches (`Skip compressed`, `Dry run`, `Tray`), focus-aware rounded dark input/listbox frames, and clean work-area-aware sizing (`1004×682`).
- **Dedicated `EST. RECLAIMABLE` Live KPI Card (`src/void_gui.hpp`, `src/void_engine.hpp`, #9):** Added a 5th top-row glowing KPI card displaying real-time estimated reclaimable bytes, candidate count, and projected volume reduction percentage alongside `LOGICAL FOOTPRINT`, `ON-DISK ALLOCATION`, `SPACE RECLAIMED`, and `THROUGHPUT / ETA`.
- **Native Windows Privilege Switcher & Interactive Tri-Slider (`src/void_privilege.hpp`, `src/void_config.hpp`, `src/void_engine.hpp`, `src/main.cpp`, #10):** Implemented real Windows privilege switching (`User` → `NT AUTHORITY\SYSTEM` via `winlogon.exe` token duplication → `NT SERVICE\TrustedInstaller` via SCM service start + `TrustedInstaller.exe` token duplication), RAII worker-thread token propagation (`ScopedThreadPrivilege`) across all 3 engine pools, UAC relaunch (`--privilege user|system|trustedinstaller`), `VOID.ini` persistence, and an interactive GDI+ `User — System — TrustedInstaller` Tri-Slider with live status badge.
- **Expanded Unit & Live Windows VM LBBDSA Coverage (`tests/void_tests.cpp`, `.github/workflows/ci_build_lbbdsa_release.yml`):** Expanded `void_tests.exe` to `35 / 35` passing checks (adding `PrivilegeLevel` helpers, `PrivilegeManager::switch_to(User)`, `VOID.ini` `privilege_level` round-trip, and `potential_savings` verification) and live Windows Server 2025 `NT AUTHORITY\SYSTEM` transition verification.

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
