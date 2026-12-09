#pragma once

#include "void_utils.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace void_app {

inline const std::unordered_set<std::wstring_view>& incompressible_extensions() {
    static const std::unordered_set<std::wstring_view> kSet = {
        L".zip", L".7z", L".rar", L".gz", L".tgz", L".bz2", L".xz", L".zst", L".cab", L".lz4", L".lzh",
        L".jpg", L".jpeg", L".png", L".gif", L".webp", L".heic", L".heif", L".avif", L".jxl",
        L".mp3", L".m4a", L".aac", L".ogg", L".opus", L".flac", L".wma",
        L".mp4", L".mkv", L".avi", L".mov", L".webm", L".wmv", L".m4v",
        L".docx", L".xlsx", L".pptx", L".odt", L".ods", L".odp", L".epub",
        L".woff", L".woff2",
        L".iso", L".vhd", L".vhdx",
    };
    return kSet;
}

inline double fast_estimate_ratio(std::wstring_view ext_lower) {
    static const std::unordered_map<std::wstring_view, double> kRatios = {
        {L".txt", 0.35}, {L".log", 0.30}, {L".csv", 0.35}, {L".json", 0.30}, {L".xml", 0.30},
        {L".html", 0.35}, {L".htm", 0.35}, {L".md", 0.35}, {L".c", 0.35}, {L".cpp", 0.35},
        {L".h", 0.35}, {L".hpp", 0.35}, {L".py", 0.35}, {L".js", 0.35}, {L".ts", 0.35},
        {L".css", 0.35}, {L".java", 0.35}, {L".cs", 0.35}, {L".sql", 0.30}, {L".yaml", 0.30},
        {L".yml", 0.30}, {L".ini", 0.35}, {L".cfg", 0.35}, {L".conf", 0.35}, {L".xaml", 0.35},
        {L".manifest", 0.35}, {L".ps1", 0.35}, {L".bat", 0.35}, {L".sh", 0.35}, {L".svg", 0.35},
        {L".exe", 0.55}, {L".dll", 0.55}, {L".sys", 0.55}, {L".ocx", 0.55}, {L".pdb", 0.45},
        {L".lib", 0.55}, {L".obj", 0.48}, {L".map", 0.35}, {L".bmp", 0.35}, {L".tif", 0.45},
        {L".tiff", 0.45}, {L".wav", 0.65}, {L".dat", 0.55}, {L".bin", 0.55}, {L".db", 0.55},
        {L".sqlite", 0.50}, {L".pak", 0.60}, {L".pdf", 0.85},
    };
    auto it = kRatios.find(ext_lower);
    return it != kRatios.end() ? it->second : 0.60;
}

inline std::wstring extract_ext_lower(std::wstring_view path) {
    const size_t slash = path.find_last_of(L"\\/");
    const size_t dot   = path.rfind(L'.');
    if (dot == std::wstring_view::npos || (slash != std::wstring_view::npos && dot < slash)) {
        return {};
    }
    return to_lower_str(path.substr(dot));
}

struct CompiledExclusions {
    std::vector<std::wstring> norm_paths;
    std::vector<std::wstring> keywords;

    static CompiledExclusions compile(const std::vector<std::wstring>& paths,
                                      const std::vector<std::wstring>& kws) {
        CompiledExclusions out;
        for (const auto& p : paths) {
            auto t = trim_ws(p);
            if (t.empty()) continue;
            std::error_code ec;
            auto abs_p = std::filesystem::weakly_canonical(std::filesystem::path(t), ec);
            std::wstring norm = ec ? std::filesystem::absolute(std::filesystem::path(t), ec).wstring()
                                   : abs_p.wstring();
            std::replace(norm.begin(), norm.end(), L'/', L'\\');
            while (norm.size() > 3 && norm.back() == L'\\') norm.pop_back();
            out.norm_paths.push_back(to_lower_str(norm));
        }
        for (const auto& k : kws) {
            auto t = to_lower_str(trim_ws(k));
            if (!t.empty()) out.keywords.push_back(std::move(t));
        }
        return out;
    }

    bool is_excluded(std::wstring_view norm_abs_lower, std::wstring_view name_lower) const noexcept {
        for (const auto& cand : norm_paths) {
            if (norm_abs_lower == cand) return true;
            if (norm_abs_lower.size() > cand.size() &&
                norm_abs_lower.starts_with(cand) &&
                norm_abs_lower[cand.size()] == L'\\') {
                return true;
            }
        }
        for (const auto& kw : keywords) {
            if (norm_abs_lower.find(kw) != std::wstring_view::npos ||
                name_lower.find(kw) != std::wstring_view::npos) {
                return true;
            }
        }
        return false;
    }
};

// Pure C++23 zero-dependency 64 KiB LZ77 hash-chain compressibility estimator.
// Approximates LZX/DEFLATE output size in microseconds without opening third-party libs.
inline uint64_t estimate_compressed_size(const std::wstring& path,
                                         uint64_t size_before,
                                         size_t sample_size = 65536) {
    if (size_before == 0) return 0;
    const size_t to_read = static_cast<size_t>(std::min<uint64_t>(sample_size, size_before));
    std::vector<uint8_t> buf(to_read);

    HANDLE h = CreateFileW(to_long_path(path).c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return size_before;
    DWORD read_bytes = 0;
    const BOOL ok = ReadFile(h, buf.data(), static_cast<DWORD>(to_read), &read_bytes, nullptr);
    CloseHandle(h);
    if (!ok || read_bytes < 16) return size_before;

    const size_t n = static_cast<size_t>(read_bytes);
    // 4096-bucket 3-byte LZ77 hash table
    std::array<int32_t, 4096> head;
    head.fill(-1);

    size_t estimated_bits = 0;
    size_t i = 0;
    while (i + 3 <= n) {
        const uint32_t hval =
            ((static_cast<uint32_t>(buf[i]) << 10) ^
             (static_cast<uint32_t>(buf[i + 1]) << 5) ^
             static_cast<uint32_t>(buf[i + 2])) & 0xFFFU;
        const int32_t prev = head[hval];
        head[hval] = static_cast<int32_t>(i);

        size_t match_len = 0;
        if (prev >= 0 && (i - static_cast<size_t>(prev)) <= 32768) {
            const size_t p = static_cast<size_t>(prev);
            const size_t max_m = std::min<size_t>(258, n - i);
            while (match_len < max_m && buf[p + match_len] == buf[i + match_len]) {
                ++match_len;
            }
        }
        if (match_len >= 4) {
            // Match token ~18 bits on average in LZX/DEFLATE
            estimated_bits += 18;
            i += match_len;
        } else {
            // Literal byte ~8.2 bits on average
            estimated_bits += 8;
            ++i;
        }
    }
    estimated_bits += (n - i) * 8;

    const double raw_ratio = static_cast<double>(estimated_bits) / static_cast<double>(n * 8);
    const double adjusted  = std::clamp(raw_ratio * 0.92, 0.05, 1.0);
    return static_cast<uint64_t>(static_cast<double>(size_before) * adjusted);
}

} // namespace void_app
