#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace void_app {

struct MachineInfo {
    uint32_t cpu_count    = 4;
    uint64_t total_ram_mb = 8192;
    bool     ram_detected = false;
};

inline std::wstring utf8_to_wide(std::string_view s) {
    if (s.empty()) return {};
    const int needed = MultiByteToWideChar(
        CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

inline std::string wide_to_utf8(std::wstring_view s) {
    if (s.empty()) return {};
    const int needed = WideCharToMultiByte(
        CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(
        CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

inline std::wstring trim_ws(std::wstring_view s) {
    size_t start = 0;
    while (start < s.size() && std::iswspace(s[start])) ++start;
    size_t end = s.size();
    while (end > start && std::iswspace(s[end - 1])) --end;
    return std::wstring(s.substr(start, end - start));
}

inline std::wstring to_lower_str(std::wstring_view s) {
    std::wstring out(s);
    for (wchar_t& ch : out) {
        ch = static_cast<wchar_t>(std::towlower(ch));
    }
    return out;
}

inline std::wstring to_upper_str(std::wstring_view s) {
    std::wstring out(s);
    for (wchar_t& ch : out) {
        ch = static_cast<wchar_t>(std::towupper(ch));
    }
    return out;
}

inline std::vector<std::wstring> split_csv(std::wstring_view s) {
    std::vector<std::wstring> out;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t comma = s.find(L',', pos);
        if (comma == std::wstring_view::npos) comma = s.size();
        auto item = trim_ws(s.substr(pos, comma - pos));
        if (!item.empty()) out.push_back(std::move(item));
        if (comma == s.size()) break;
        pos = comma + 1;
    }
    return out;
}

inline std::wstring join_csv(const std::vector<std::wstring>& items) {
    std::wstring out;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) out += L", ";
        out += items[i];
    }
    return out;
}

inline std::wstring to_long_path(std::wstring_view path) {
    if (path.empty()) return {};
    if (path.starts_with(L"\\\\?\\") || path.starts_with(L"\\\\.\\")) {
        return std::wstring(path);
    }
    std::wstring norm(path);
    std::replace(norm.begin(), norm.end(), L'/', L'\\');
    if (norm.starts_with(L"\\\\")) {
        return L"\\\\?\\UNC\\" + norm.substr(2);
    }
    if (norm.size() >= 2 && norm[1] == L':') {
        return L"\\\\?\\" + norm;
    }
    return norm;
}

inline std::wstring app_base_dir() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (len == 0) return std::filesystem::current_path().wstring();
        if (len < buf.size() - 1) {
            buf.resize(len);
            break;
        }
        buf.resize(buf.size() * 2);
    }
    return std::filesystem::path(buf).parent_path().wstring();
}

inline MachineInfo detect_machine_info() {
    MachineInfo info{};
    DWORD cpus = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    if (cpus == 0) {
        SYSTEM_INFO si{};
        GetNativeSystemInfo(&si);
        cpus = si.dwNumberOfProcessors ? si.dwNumberOfProcessors : 4;
    }
    info.cpu_count = cpus;

    MEMORYSTATUSEX st{};
    st.dwLength = sizeof(st);
    if (GlobalMemoryStatusEx(&st)) {
        info.total_ram_mb = st.ullTotalPhys / (1024ULL * 1024ULL);
        info.ram_detected = true;
    }
    return info;
}

inline std::wstring format_bytes(uint64_t bytes) {
    static constexpr const wchar_t* kUnits[] = {L"B", L"KB", L"MB", L"GB", L"TB", L"PB"};
    double val = static_cast<double>(bytes);
    size_t u   = 0;
    while (val >= 1024.0 && u < 5) {
        val /= 1024.0;
        ++u;
    }
    if (u == 0) {
        return std::format(L"{} B", bytes);
    }
    return std::format(L"{:.2f} {}", val, kUnits[u]);
}

inline std::wstring format_bytes_signed(int64_t bytes) {
    if (bytes < 0) {
        return L"-" + format_bytes(static_cast<uint64_t>(-bytes));
    }
    return format_bytes(static_cast<uint64_t>(bytes));
}

inline std::wstring format_eta(double seconds) {
    if (!std::isfinite(seconds) || seconds <= 0.0) return L"--:--";
    const uint64_t total = static_cast<uint64_t>(seconds);
    const uint64_t h     = total / 3600;
    const uint64_t m     = (total % 3600) / 60;
    const uint64_t s     = total % 60;
    if (h > 0) {
        return std::format(L"{}h {:02d}m {:02d}s", h, m, s);
    }
    return std::format(L"{:02d}:{:02d}", m, s);
}

inline std::wstring format_rate(double bytes_per_sec) {
    if (!std::isfinite(bytes_per_sec) || bytes_per_sec <= 0.0) return L"0.0 MB/s";
    const double mb = bytes_per_sec / (1024.0 * 1024.0);
    if (mb >= 1024.0) {
        return std::format(L"{:.2f} GB/s", mb / 1024.0);
    }
    return std::format(L"{:.1f} MB/s", mb);
}

inline std::wstring format_count(uint64_t n) {
    std::wstring raw = std::to_wstring(n);
    std::wstring out;
    out.reserve(raw.size() + raw.size() / 3);
    const size_t len = raw.size();
    for (size_t i = 0; i < len; ++i) {
        if (i > 0 && (len - i) % 3 == 0) out.push_back(L',');
        out.push_back(raw[i]);
    }
    return out;
}

inline COLORREF parse_hex_color(std::wstring_view hex, COLORREF fallback) noexcept {
    if (!hex.empty() && hex.front() == L'#') hex.remove_prefix(1);
    if (hex.size() != 6) return fallback;
    uint32_t v = 0;
    for (wchar_t c : hex) {
        v <<= 4;
        if (c >= L'0' && c <= L'9')      v |= static_cast<uint32_t>(c - L'0');
        else if (c >= L'a' && c <= L'f') v |= static_cast<uint32_t>(10 + (c - L'a'));
        else if (c >= L'A' && c <= L'F') v |= static_cast<uint32_t>(10 + (c - L'A'));
        else return fallback;
    }
    const BYTE r = static_cast<BYTE>((v >> 16) & 0xFF);
    const BYTE g = static_cast<BYTE>((v >> 8) & 0xFF);
    const BYTE b = static_cast<BYTE>(v & 0xFF);
    return RGB(r, g, b);
}

inline COLORREF lighten_color(COLORREF c, double factor = 0.28) noexcept {
    auto ch = [factor](BYTE v) -> BYTE {
        return static_cast<BYTE>(std::min(255.0, v + (255.0 - v) * factor));
    };
    return RGB(ch(GetRValue(c)), ch(GetGValue(c)), ch(GetBValue(c)));
}

inline std::wstring current_time_hms() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    return std::format(L"{:02d}:{:02d}:{:02d}", st.wHour, st.wMinute, st.wSecond);
}

} // namespace void_app
