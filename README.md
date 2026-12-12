<div align="center">
  <img src="docs/assets/hero-banner.webp" alt="VOID Densifier" width="100%" />
  <br /><br />
  <a href="https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/releases/latest"><img src="https://img.shields.io/github/v/release/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID?style=flat-square&color=8B5CF6" alt="Release" /></a>
  <img src="https://img.shields.io/badge/C%2B%2B-23-00599C?style=flat-square" alt="C++23" />
  <img src="https://img.shields.io/badge/NTFS-WOF_LZX%2FXPRESS-8B5CF6?style=flat-square" alt="NTFS WOF" />
  <a href="LICENSE"><img src="https://img.shields.io/github/license/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID?style=flat-square" alt="License" /></a>
  <br /><br />
  <p><b>Transparent NTFS CompactOS/WOF compression for games and apps—reclaim gigabytes with zero data loss.</b></p>
  <p><a href="https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/releases/latest">Download Latest</a> · <a href="https://shinrabanshounoryuushin.github.io/projects/Volume-Optimization-and-Inline-Densifier-VOID/">Project Page</a> · <a href="https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/tree/old-versions">Archive</a></p>
</div>

<div align="center">
  <img src="docs/assets/demo.gif" alt="VOID Live Compression Demo" width="88%" />
</div>

## Why this exists

Windows 10/11 natively supports fast read-transparent NTFS WOF compression (`XPRESS4K`, `XPRESS8K`, `XPRESS16K`, `LZX`), but `compact.exe` is slow, single-threaded, and blind to pre-compression savings. VOID calls the WOF API directly from C++23 with an Estimated Space Reclaimable analyzer, exact `GetCompressedFileSizeW` accounting, lossless Decompress mode, and a `User | SYSTEM | TrustedInstaller` privilege tri-slider.

## Quick Install

```powershell
$r = Invoke-RestMethod "https://api.github.com/repos/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/releases/latest"
$a = $r.assets | Where-Object { $_.name -like "*Win64.zip" } | Select-Object -First 1
Invoke-WebRequest $a.browser_download_url -OutFile "$env:TEMP\void.zip"
Expand-Archive "$env:TEMP\void.zip" "$env:LOCALAPPDATA\VOID" -Force
```

## Specs & Algorithms

| Algorithm | Best For | Typical Ratio |
| --- | --- | --- |
| `XPRESS4K` | Frequently updated binaries & workspaces | Fast / ~1.3× |
| `XPRESS8K` | Balanced daily apps & SDKs | Balanced / ~1.45× |
| `XPRESS16K` | Game assets & heavy installs | High / ~1.6× |
| `LZX` | Static games, archives, read-mostly trees | Max / ~1.7–2.1× |

## Screenshots

| Launch & Target Selection | Active WOF Compression |
| :---: | :---: |
| ![Launch](docs/assets/screenshots/01_void_launch_idle.png) | ![Compress](docs/assets/screenshots/02_void_compress_active.png) |
| **Analyze & Savings Report** | **Lossless Decompress Verify** |
| ![Analyze](docs/assets/screenshots/03_void_analyze_complete.png) | ![Decompress](docs/assets/screenshots/04_void_decompress_verify.png) |

<details>
<summary><b>Build from Source & Version History</b></summary>

```powershell
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

- [CHANGELOG.md](CHANGELOG.md) · [Old Versions](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/tree/old-versions) · Licensed under [MIT](LICENSE).
</details>
