#pragma once

#include "void_utils.hpp"
#include "void_version.hpp"

#include <algorithm>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace void_app {

struct VoidSettings {
    // [General]
    std::wstring  target_path{};
    Algorithm     algorithm        = Algorithm::Lzx;
    OperationMode operation_mode   = OperationMode::Compress;
    EngineBackend  engine_backend   = EngineBackend::DirectWof;
    PrivilegeLevel privilege_level  = PrivilegeLevel::User;
    uint32_t      min_size_kb      = 4;
    bool          skip_compressed  = true;
    bool          dry_run          = false;
    EstimateMode  estimate_mode    = EstimateMode::Fast;
    bool          minimize_to_tray = false;

    // [Logging]
    LogLevel log_level = LogLevel::Info;

    // [Exclusions]
    std::vector<std::wstring> exclude_paths{};
    std::vector<std::wstring> exclude_keywords{};

    // [Resources]
    std::optional<uint32_t> compression_threads{};
    std::optional<uint32_t> disk_io_threads{};
    std::optional<uint32_t> ram_limit_mb{};

    // [Appearance] — VOID Singularity Dark Palette matching hero-banner.svg
    std::wstring bg_color        = L"#070913";
    std::wstring panel_color     = L"#11162b";
    std::wstring card_color      = L"#161d36";
    std::wstring border_color    = L"#263252";
    std::wstring fg_color        = L"#f8fafc";
    std::wstring muted_color     = L"#94a3b8";
    std::wstring accent_color    = L"#8b5cf6";
    std::wstring accent2_color   = L"#06b6d4";
    std::wstring font_family     = L"Segoe UI";
    uint32_t     font_size       = 10;
    std::wstring log_bg_color    = L"#090d1a";
    std::wstring log_fg_color    = L"#cbd5e1";
    std::wstring color_running   = L"#38bdf8";
    std::wstring color_paused    = L"#f59e0b";
    std::wstring color_stopped   = L"#64748b";
    std::wstring color_failed    = L"#ef4444";
    std::wstring color_complete  = L"#10b981";
    std::wstring color_trough    = L"#1e293b";
    std::wstring log_color_error = L"#f87171";
    std::wstring log_color_warn  = L"#fbbf24";
    std::wstring log_color_info  = L"#e2e8f0";
    std::wstring log_color_trace = L"#64748b";

    std::wstring ini_path{};

    void apply_smart_defaults(const MachineInfo& m) {
        if (!compression_threads.has_value()) {
            compression_threads = std::clamp(m.cpu_count * 2U, 2U, 24U);
        }
        if (!disk_io_threads.has_value()) {
            disk_io_threads = std::clamp(m.cpu_count * 8U, 4U, 64U);
        }
        if (!ram_limit_mb.has_value()) {
            ram_limit_mb = static_cast<uint32_t>(std::max<uint64_t>(512ULL, m.total_ram_mb / 4ULL));
        }
    }

    static bool parse_bool(std::wstring_view v, bool fallback) {
        auto low = to_lower_str(trim_ws(v));
        if (low == L"true" || low == L"1" || low == L"yes" || low == L"on") return true;
        if (low == L"false" || low == L"0" || low == L"no" || low == L"off") return false;
        return fallback;
    }

    static std::optional<uint32_t> parse_u32(std::wstring_view v) {
        auto t = trim_ws(v);
        if (t.empty()) return std::nullopt;
        try {
            unsigned long val = std::stoul(t);
            return static_cast<uint32_t>(val);
        } catch (...) {
            return std::nullopt;
        }
    }

    bool load(const std::wstring& path_override = {}) {
        if (!path_override.empty()) {
            ini_path = path_override;
        } else if (ini_path.empty()) {
            ini_path = (std::filesystem::path(app_base_dir()) / kIniFileName).wstring();
        }

        std::ifstream ifs(std::filesystem::path(ini_path), std::ios::binary);
        if (!ifs.is_open()) return false;

        std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        // Strip UTF-8 BOM if present
        if (raw.size() >= 3 &&
            static_cast<unsigned char>(raw[0]) == 0xEF &&
            static_cast<unsigned char>(raw[1]) == 0xBB &&
            static_cast<unsigned char>(raw[2]) == 0xBF) {
            raw.erase(0, 3);
        }

        std::wstringstream wss(utf8_to_wide(raw));
        std::wstring line;
        std::wstring section;
        while (std::getline(wss, line)) {
            if (!line.empty() && line.back() == L'\r') line.pop_back();
            auto trimmed = trim_ws(line);
            if (trimmed.empty() || trimmed.front() == L';' || trimmed.front() == L'#') continue;
            if (trimmed.front() == L'[' && trimmed.back() == L']') {
                section = to_lower_str(trim_ws(trimmed.substr(1, trimmed.size() - 2)));
                continue;
            }
            const size_t eq = trimmed.find(L'=');
            if (eq == std::wstring::npos) continue;
            auto key = to_lower_str(trim_ws(trimmed.substr(0, eq)));
            auto val = trim_ws(trimmed.substr(eq + 1));

            if (section == L"general") {
                if (key == L"target_path") target_path = val;
                else if (key == L"algorithm") {
                    auto up = to_upper_str(val);
                    if (up == L"XPRESS4K")       algorithm = Algorithm::Xpress4K;
                    else if (up == L"XPRESS8K")  algorithm = Algorithm::Xpress8K;
                    else if (up == L"XPRESS16K") algorithm = Algorithm::Xpress16K;
                    else                         algorithm = Algorithm::Lzx;
                } else if (key == L"operation_mode") {
                    auto low = to_lower_str(val);
                    if (low == L"analyze")         operation_mode = OperationMode::Analyze;
                    else if (low == L"decompress") operation_mode = OperationMode::Decompress;
                    else                           operation_mode = OperationMode::Compress;
                } else if (key == L"engine_backend") {
                    auto low = to_lower_str(val);
                    engine_backend = (low == L"compact") ? EngineBackend::CompactExe : EngineBackend::DirectWof;
                } else if (key == L"privilege_level") {
                    auto low = to_lower_str(val);
                    if (low == L"system") privilege_level = PrivilegeLevel::System;
                    else if (low == L"trustedinstaller") privilege_level = PrivilegeLevel::TrustedInstaller;
                    else privilege_level = PrivilegeLevel::User;
                } else if (key == L"min_size_kb") {
                    if (auto n = parse_u32(val)) min_size_kb = *n;
                } else if (key == L"skip_compressed") {
                    skip_compressed = parse_bool(val, skip_compressed);
                } else if (key == L"dry_run") {
                    dry_run = parse_bool(val, dry_run);
                } else if (key == L"estimate_mode") {
                    estimate_mode = (to_lower_str(val) == L"accurate") ? EstimateMode::Accurate : EstimateMode::Fast;
                } else if (key == L"minimize_to_tray") {
                    minimize_to_tray = parse_bool(val, minimize_to_tray);
                }
            } else if (section == L"logging") {
                if (key == L"log_level") {
                    auto up = to_upper_str(val);
                    if (up == L"ERROR")      log_level = LogLevel::Error;
                    else if (up == L"WARN")  log_level = LogLevel::Warn;
                    else if (up == L"TRACE") log_level = LogLevel::Trace;
                    else                     log_level = LogLevel::Info;
                }
            } else if (section == L"exclusions") {
                if (key == L"paths")         exclude_paths = split_csv(val);
                else if (key == L"keywords") exclude_keywords = split_csv(val);
            } else if (section == L"resources") {
                if (key == L"compression_threads")  compression_threads = parse_u32(val);
                else if (key == L"disk_io_threads") disk_io_threads = parse_u32(val);
                else if (key == L"ram_limit_mb")    ram_limit_mb = parse_u32(val);
            } else if (section == L"appearance") {
                if (key == L"bg_color")             bg_color = val;
                else if (key == L"panel_color")     panel_color = val;
                else if (key == L"card_color")      card_color = val;
                else if (key == L"border_color")    border_color = val;
                else if (key == L"fg_color")        fg_color = val;
                else if (key == L"muted_color")     muted_color = val;
                else if (key == L"accent_color")    accent_color = val;
                else if (key == L"accent2_color")   accent2_color = val;
                else if (key == L"font_family")     font_family = val;
                else if (key == L"font_size") {
                    if (auto n = parse_u32(val)) font_size = std::clamp(*n, 8U, 16U);
                } else if (key == L"log_bg_color")    log_bg_color = val;
                else if (key == L"log_fg_color")    log_fg_color = val;
                else if (key == L"color_running")   color_running = val;
                else if (key == L"color_paused")    color_paused = val;
                else if (key == L"color_stopped")   color_stopped = val;
                else if (key == L"color_failed")    color_failed = val;
                else if (key == L"color_complete")  color_complete = val;
                else if (key == L"color_trough")    color_trough = val;
                else if (key == L"log_color_error") log_color_error = val;
                else if (key == L"log_color_warn")  log_color_warn = val;
                else if (key == L"log_color_info")  log_color_info = val;
                else if (key == L"log_color_trace") log_color_trace = val;
            }
        }
        return true;
    }

    bool save() const {
        if (ini_path.empty()) return false;
        std::wostringstream out;
        out << L"; VOID (Volume Optimization and Inline Densifier) v" << kAppVersion << L" settings\r\n"
            << L"; Hand-editable INI; click 'Reload Theme' in VOID to apply [Appearance] live.\r\n\r\n"
            << L"[General]\r\n"
            << L"target_path = " << target_path << L"\r\n"
            << L"algorithm = " << algorithm_name(algorithm) << L"\r\n"
            << L"operation_mode = " << operation_mode_name(operation_mode) << L"\r\n"
            << L"engine_backend = " << engine_backend_name(engine_backend) << L"\r\n"
            << L"privilege_level = " << privilege_level_name(privilege_level) << L"\r\n"
            << L"min_size_kb = " << min_size_kb << L"\r\n"
            << L"skip_compressed = " << (skip_compressed ? L"True" : L"False") << L"\r\n"
            << L"dry_run = " << (dry_run ? L"True" : L"False") << L"\r\n"
            << L"estimate_mode = " << estimate_mode_name(estimate_mode) << L"\r\n"
            << L"minimize_to_tray = " << (minimize_to_tray ? L"True" : L"False") << L"\r\n\r\n"
            << L"[Logging]\r\n"
            << L"log_level = " << log_level_name(log_level) << L"\r\n\r\n"
            << L"[Exclusions]\r\n"
            << L"paths = " << join_csv(exclude_paths) << L"\r\n"
            << L"keywords = " << join_csv(exclude_keywords) << L"\r\n\r\n"
            << L"[Resources]\r\n"
            << L"compression_threads = " << compression_threads.value_or(8) << L"\r\n"
            << L"disk_io_threads = " << disk_io_threads.value_or(16) << L"\r\n"
            << L"ram_limit_mb = " << ram_limit_mb.value_or(512) << L"\r\n\r\n"
            << L"[Appearance]\r\n"
            << L"bg_color = " << bg_color << L"\r\n"
            << L"panel_color = " << panel_color << L"\r\n"
            << L"card_color = " << card_color << L"\r\n"
            << L"border_color = " << border_color << L"\r\n"
            << L"fg_color = " << fg_color << L"\r\n"
            << L"muted_color = " << muted_color << L"\r\n"
            << L"accent_color = " << accent_color << L"\r\n"
            << L"accent2_color = " << accent2_color << L"\r\n"
            << L"font_family = " << font_family << L"\r\n"
            << L"font_size = " << font_size << L"\r\n"
            << L"log_bg_color = " << log_bg_color << L"\r\n"
            << L"log_fg_color = " << log_fg_color << L"\r\n"
            << L"color_running = " << color_running << L"\r\n"
            << L"color_paused = " << color_paused << L"\r\n"
            << L"color_stopped = " << color_stopped << L"\r\n"
            << L"color_failed = " << color_failed << L"\r\n"
            << L"color_complete = " << color_complete << L"\r\n"
            << L"color_trough = " << color_trough << L"\r\n"
            << L"log_color_error = " << log_color_error << L"\r\n"
            << L"log_color_warn = " << log_color_warn << L"\r\n"
            << L"log_color_info = " << log_color_info << L"\r\n"
            << L"log_color_trace = " << log_color_trace << L"\r\n";

        const std::wstring tmp_path = ini_path + L".tmp";
        {
            std::ofstream ofs(std::filesystem::path(tmp_path), std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) return false;
            const std::string utf8 = wide_to_utf8(out.str());
            ofs.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
            ofs.flush();
            if (!ofs.good()) return false;
        }
        return MoveFileExW(tmp_path.c_str(), ini_path.c_str(),
                           MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    }
};

} // namespace void_app
