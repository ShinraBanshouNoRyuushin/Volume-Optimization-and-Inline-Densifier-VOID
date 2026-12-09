#pragma once

#include "void_utils.hpp"
#include "void_version.hpp"

#include <winioctl.h>

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>

namespace void_app {

// Ensure WOF constants & structs are defined cleanly across MSVC and MinGW toolchains.
#ifndef FSCTL_SET_EXTERNAL_BACKING
#define FSCTL_SET_EXTERNAL_BACKING CTL_CODE(FILE_DEVICE_FILE_SYSTEM, 195, METHOD_BUFFERED, FILE_SPECIAL_ACCESS)
#endif
#ifndef FSCTL_GET_EXTERNAL_BACKING
#define FSCTL_GET_EXTERNAL_BACKING CTL_CODE(FILE_DEVICE_FILE_SYSTEM, 196, METHOD_BUFFERED, FILE_ANY_ACCESS)
#endif
#ifndef FSCTL_DELETE_EXTERNAL_BACKING
#define FSCTL_DELETE_EXTERNAL_BACKING CTL_CODE(FILE_DEVICE_FILE_SYSTEM, 197, METHOD_BUFFERED, FILE_SPECIAL_ACCESS)
#endif
#ifndef ERROR_COMPRESSION_NOT_BENEFICIAL
#define ERROR_COMPRESSION_NOT_BENEFICIAL 344L
#endif
#ifndef ERROR_OBJECT_NOT_FOUND
#define ERROR_OBJECT_NOT_FOUND 4312L
#endif

inline constexpr ULONG kWofCurrentVersion          = 1;
inline constexpr ULONG kWofProviderFile            = 2;
inline constexpr ULONG kFileProviderCurrentVersion = 1;

struct VoidWofExternalInfo {
    ULONG Version;
    ULONG Provider;
};

struct VoidFileProviderExternalInfoV1 {
    ULONG Version;
    ULONG Algorithm;
    ULONG Flags;
};

struct VoidWofSetFilePayload {
    VoidWofExternalInfo            WofInfo;
    VoidFileProviderExternalInfoV1 FileInfo;
};

struct CompressionState {
    bool     is_compressed   = false;
    bool     is_wof          = false;
    bool     is_legacy_lznt1 = false;
    uint32_t wof_algorithm   = 0;
    uint64_t logical_size    = 0;
    uint64_t on_disk_size    = 0;
};

struct WofOpResult {
    bool     ok             = false;
    bool     not_beneficial = false;
    bool     skipped        = false;
    uint64_t logical_size   = 0;
    uint64_t size_before    = 0; // On-disk allocated size before operation
    uint64_t size_after     = 0; // On-disk allocated size after operation
    DWORD    win32_error    = 0;
};

// Fix #3: Zero-leak RAII Windows Job Object guard (unconditionally closes kernel handle).
class JobObjectGuard {
public:
    JobObjectGuard() noexcept = default;
    ~JobObjectGuard() noexcept { reset(); }

    JobObjectGuard(const JobObjectGuard&)            = delete;
    JobObjectGuard& operator=(const JobObjectGuard&) = delete;

    JobObjectGuard(JobObjectGuard&& other) noexcept : handle_(other.handle_) {
        other.handle_ = nullptr;
    }
    JobObjectGuard& operator=(JobObjectGuard&& other) noexcept {
        if (this != &other) {
            reset();
            handle_       = other.handle_;
            other.handle_ = nullptr;
        }
        return *this;
    }

    bool attach_ram_limit(HANDLE process_handle, uint32_t limit_mb) noexcept {
        reset();
        if (!process_handle || limit_mb == 0) return false;
        HANDLE job = CreateJobObjectW(nullptr, nullptr);
        if (!job) return false;

        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_JOB_MEMORY;
        info.JobMemoryLimit = static_cast<SIZE_T>(limit_mb) * 1024ULL * 1024ULL;
        if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof(info))) {
            CloseHandle(job);
            return false;
        }
        if (!AssignProcessToJobObject(job, process_handle)) {
            CloseHandle(job);
            return false;
        }
        handle_ = job;
        return true;
    }

    void reset() noexcept {
        if (handle_) {
            CloseHandle(handle_);
            handle_ = nullptr;
        }
    }

    [[nodiscard]] bool valid() const noexcept { return handle_ != nullptr; }

private:
    HANDLE handle_ = nullptr;
};

// Dynamic loader for wofutil.dll (available on all Windows 10/11 systems)
class WofApiLoader {
public:
    using FnWofIsExternalFile = HRESULT(WINAPI*)(
        LPCWSTR Filepath,
        PBOOL   IsExternalFile,
        PULONG  Provider,
        PVOID   ExternalFileInfo,
        PULONG  BufferLength);

    using FnWofSetFileDataLocation = HRESULT(WINAPI*)(
        HANDLE FileHandle,
        ULONG  Provider,
        PVOID  ExternalFileInfo,
        ULONG  Length);

    static const WofApiLoader& instance() noexcept {
        static const WofApiLoader kInst;
        return kInst;
    }

    FnWofIsExternalFile      wof_is_external_file      = nullptr;
    FnWofSetFileDataLocation wof_set_file_data_location = nullptr;
    bool                     available                  = false;

private:
    WofApiLoader() noexcept {
        HMODULE mod = LoadLibraryW(L"wofutil.dll");
        if (mod) {
            wof_is_external_file = reinterpret_cast<FnWofIsExternalFile>(
                reinterpret_cast<void*>(GetProcAddress(mod, "WofIsExternalFile")));
            wof_set_file_data_location = reinterpret_cast<FnWofSetFileDataLocation>(
                reinterpret_cast<void*>(GetProcAddress(mod, "WofSetFileDataLocation")));
            available = (wof_is_external_file != nullptr || wof_set_file_data_location != nullptr);
        }
    }
};

// Fix #1: Real NTFS physical on-disk allocated size via GetCompressedFileSizeW.
inline uint64_t get_on_disk_size(const std::wstring& path, uint64_t fallback_logical = 0) noexcept {
    DWORD high = 0;
    const std::wstring lp = to_long_path(path);
    SetLastError(NO_ERROR);
    const DWORD low = GetCompressedFileSizeW(lp.c_str(), &high);
    if (low == INVALID_FILE_SIZE && GetLastError() != NO_ERROR) {
        return fallback_logical;
    }
    return (static_cast<uint64_t>(high) << 32) | static_cast<uint64_t>(low);
}

inline uint64_t get_logical_size(const std::wstring& path) noexcept {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(to_long_path(path).c_str(), GetFileExInfoStandard, &fad)) {
        return 0;
    }
    return (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | static_cast<uint64_t>(fad.nFileSizeLow);
}

// Fix #2: Accurate WOF/CompactOS + legacy LZNT1 compression state detection.
inline CompressionState query_compression_state(const std::wstring& path,
                                                DWORD known_attrs = INVALID_FILE_ATTRIBUTES,
                                                uint64_t known_logical = UINT64_MAX) noexcept {
    CompressionState st{};
    const std::wstring lp = to_long_path(path);

    if (known_attrs == INVALID_FILE_ATTRIBUTES || known_logical == UINT64_MAX) {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(lp.c_str(), GetFileExInfoStandard, &fad)) {
            known_attrs   = fad.dwFileAttributes;
            known_logical = (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) |
                            static_cast<uint64_t>(fad.nFileSizeLow);
        } else {
            known_attrs   = 0;
            known_logical = 0;
        }
    }

    st.logical_size = known_logical;
    st.on_disk_size = get_on_disk_size(path, known_logical);

    if (known_attrs & FILE_ATTRIBUTE_COMPRESSED) {
        st.is_compressed   = true;
        st.is_legacy_lznt1 = true;
    }

    // Fast path: WofIsExternalFile via wofutil.dll
    const auto& api = WofApiLoader::instance();
    if (api.wof_is_external_file) {
        BOOL  is_ext   = FALSE;
        ULONG provider = 0;
        VoidFileProviderExternalInfoV1 fpei{};
        ULONG buf_len  = sizeof(fpei);
        const HRESULT hr = api.wof_is_external_file(lp.c_str(), &is_ext, &provider, &fpei, &buf_len);
        if (SUCCEEDED(hr) && is_ext && provider == kWofProviderFile) {
            st.is_compressed = true;
            st.is_wof        = true;
            st.wof_algorithm = fpei.Algorithm;
            return st;
        }
    }

    // Direct FSCTL_GET_EXTERNAL_BACKING fallback (works even without wofutil.dll)
    HANDLE h = CreateFileW(lp.c_str(), FILE_READ_ATTRIBUTES,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        alignas(8) uint8_t out_buf[64]{};
        DWORD returned = 0;
        if (DeviceIoControl(h, FSCTL_GET_EXTERNAL_BACKING, nullptr, 0,
                            out_buf, sizeof(out_buf), &returned, nullptr) &&
            returned >= sizeof(VoidWofExternalInfo)) {
            VoidWofExternalInfo wof{};
            std::memcpy(&wof, out_buf, sizeof(wof));
            if (wof.Provider == kWofProviderFile) {
                st.is_compressed = true;
                st.is_wof        = true;
                if (returned >= sizeof(VoidWofSetFilePayload)) {
                    VoidFileProviderExternalInfoV1 fpei{};
                    std::memcpy(&fpei, out_buf + sizeof(VoidWofExternalInfo), sizeof(fpei));
                    st.wof_algorithm = fpei.Algorithm;
                }
            }
        }
        CloseHandle(h);
    }

    return st;
}

inline WofOpResult compress_file_compact_exe(const std::wstring& path,
                                             Algorithm algo,
                                             uint32_t ram_limit_mb,
                                             bool decompress = false) {
    WofOpResult res{};
    res.logical_size = get_logical_size(path);
    res.size_before  = get_on_disk_size(path, res.logical_size);

    std::wstring cmd;
    if (decompress) {
        cmd = std::format(L"compact.exe /u /i \"{}\"", path);
    } else {
        cmd = std::format(L"compact.exe /c /i /exe:{} \"{}\"", algorithm_name(algo), path);
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    const DWORD flags = CREATE_NO_WINDOW | (ram_limit_mb > 0 ? CREATE_SUSPENDED : 0U);
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, flags,
                        nullptr, nullptr, &si, &pi)) {
        res.win32_error = GetLastError();
        res.size_after  = res.size_before;
        return res;
    }

    JobObjectGuard job;
    if (ram_limit_mb > 0) {
        job.attach_ram_limit(pi.hProcess, ram_limit_mb);
        ResumeThread(pi.hThread);
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    // RAII JobObjectGuard closes Job handle automatically here -> 0 leaked handles!

    res.ok         = (exit_code == 0);
    res.size_after = get_on_disk_size(path, res.logical_size);
    return res;
}

// Fix #4: Direct in-process WOF compression (zero per-file compact.exe spawn overhead).
inline WofOpResult compress_file_direct_wof(const std::wstring& path, Algorithm algo) {
    WofOpResult res{};
    const std::wstring lp = to_long_path(path);
    res.logical_size      = get_logical_size(path);
    res.size_before       = get_on_disk_size(path, res.logical_size);

    if (res.logical_size == 0) {
        res.ok         = true;
        res.skipped    = true;
        res.size_after = res.size_before;
        return res;
    }

    // Clear read-only attribute temporarily if needed so WOF can write external backing
    const DWORD orig_attrs = GetFileAttributesW(lp.c_str());
    const bool  was_ro     = (orig_attrs != INVALID_FILE_ATTRIBUTES) && (orig_attrs & FILE_ATTRIBUTE_READONLY);
    if (was_ro) {
        SetFileAttributesW(lp.c_str(), orig_attrs & ~FILE_ATTRIBUTE_READONLY);
    }

    HANDLE h = CreateFileW(lp.c_str(), FILE_READ_DATA | FILE_WRITE_DATA | FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES,
                           FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        res.win32_error = GetLastError();
        if (was_ro) SetFileAttributesW(lp.c_str(), orig_attrs);
        res.size_after = res.size_before;
        return res;
    }

    VoidFileProviderExternalInfoV1 fpei{};
    fpei.Version   = kFileProviderCurrentVersion;
    fpei.Algorithm = static_cast<ULONG>(algo);
    fpei.Flags     = 0;

    bool applied = false;
    DWORD err    = 0;

    const auto& api = WofApiLoader::instance();
    if (api.wof_set_file_data_location) {
        const HRESULT hr = api.wof_set_file_data_location(h, kWofProviderFile, &fpei, sizeof(fpei));
        if (SUCCEEDED(hr)) {
            applied = true;
        } else {
            err = static_cast<DWORD>(hr & 0xFFFF);
            if (err == ERROR_COMPRESSION_NOT_BENEFICIAL) {
                res.ok             = true;
                res.not_beneficial = true;
                applied            = true;
            }
        }
    }

    if (!applied) {
        VoidWofSetFilePayload payload{};
        payload.WofInfo.Version  = kWofCurrentVersion;
        payload.WofInfo.Provider = kWofProviderFile;
        payload.FileInfo         = fpei;
        DWORD bytes_ret          = 0;
        if (DeviceIoControl(h, FSCTL_SET_EXTERNAL_BACKING, &payload, sizeof(payload),
                            nullptr, 0, &bytes_ret, nullptr)) {
            applied = true;
        } else {
            err = GetLastError();
            if (err == ERROR_COMPRESSION_NOT_BENEFICIAL) {
                res.ok             = true;
                res.not_beneficial = true;
                applied            = true;
            }
        }
    }

    CloseHandle(h);
    if (was_ro) {
        SetFileAttributesW(lp.c_str(), orig_attrs);
    }

    if (applied) {
        res.ok          = true;
        res.win32_error = 0;
    } else {
        res.ok          = false;
        res.win32_error = err;
    }
    res.size_after = get_on_disk_size(path, res.logical_size);
    return res;
}

// Fix #5: Full lossless Decompression (WOF FSCTL_DELETE_EXTERNAL_BACKING + legacy LZNT1).
inline WofOpResult decompress_file_direct_wof(const std::wstring& path) {
    WofOpResult res{};
    const std::wstring lp = to_long_path(path);
    res.logical_size      = get_logical_size(path);
    res.size_before       = get_on_disk_size(path, res.logical_size);

    const DWORD orig_attrs = GetFileAttributesW(lp.c_str());
    const bool  was_ro     = (orig_attrs != INVALID_FILE_ATTRIBUTES) && (orig_attrs & FILE_ATTRIBUTE_READONLY);
    if (was_ro) {
        SetFileAttributesW(lp.c_str(), orig_attrs & ~FILE_ATTRIBUTE_READONLY);
    }

    bool ok = true;

    // 1. Remove WOF external backing cleanly (open WITHOUT FILE_WRITE_DATA so wof.sys doesn't pre-hydrate on open)
    {
        HANDLE h_wof = CreateFileW(lp.c_str(), FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES | SYNCHRONIZE,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                   FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (h_wof == INVALID_HANDLE_VALUE) {
            res.win32_error = GetLastError();
            ok              = false;
        } else {
            DWORD bytes_ret = 0;
            if (!DeviceIoControl(h_wof, FSCTL_DELETE_EXTERNAL_BACKING, nullptr, 0, nullptr, 0, &bytes_ret, nullptr)) {
                const DWORD e = GetLastError();
                if (e != ERROR_OBJECT_NOT_FOUND && e != ERROR_NOT_FOUND &&
                    e != ERROR_NOT_A_REPARSE_POINT && e != ERROR_INVALID_FUNCTION) {
                    res.win32_error = e;
                    ok              = false;
                }
            }
            CloseHandle(h_wof);
        }
    }

    // 2. Clear legacy NTFS LZNT1 compression if set
    if (ok && (orig_attrs != INVALID_FILE_ATTRIBUTES) && (orig_attrs & FILE_ATTRIBUTE_COMPRESSED)) {
        HANDLE h_lz = CreateFileW(lp.c_str(), FILE_READ_DATA | FILE_WRITE_DATA,
                                  FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                  FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (h_lz == INVALID_HANDLE_VALUE) {
            res.win32_error = GetLastError();
            ok              = false;
        } else {
            DWORD  bytes_ret = 0;
            USHORT fmt       = COMPRESSION_FORMAT_NONE;
            if (!DeviceIoControl(h_lz, FSCTL_SET_COMPRESSION, &fmt, sizeof(fmt), nullptr, 0, &bytes_ret, nullptr)) {
                res.win32_error = GetLastError();
                ok              = false;
            }
            CloseHandle(h_lz);
        }
    }

    // Final ground-truth verification: if WOF/LZNT1 backing is completely gone, treat as succeeded
    if (!ok) {
        const auto st_now = query_compression_state(path);
        if (!st_now.is_compressed && !st_now.is_wof) {
            ok              = true;
            res.win32_error = 0;
        }
    }
    if (was_ro) {
        SetFileAttributesW(lp.c_str(), orig_attrs);
    }

    res.ok         = ok;
    res.size_after = get_on_disk_size(path, res.logical_size);
    return res;
}

} // namespace void_app
