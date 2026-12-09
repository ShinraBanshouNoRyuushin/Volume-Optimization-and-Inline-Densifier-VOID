#include "../src/void_config.hpp"
#include "../src/void_engine.hpp"
#include "../src/void_exclusions.hpp"
#include "../src/void_privilege.hpp"
#include "../src/void_utils.hpp"
#include "../src/void_version.hpp"
#include "../src/void_wof.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace void_app;

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, msg)                                                           \
    do {                                                                           \
        if (cond) {                                                                \
            ++g_passed;                                                            \
            std::cout << "[PASS] " << (msg) << "\n";                               \
        } else {                                                                   \
            ++g_failed;                                                            \
            std::cerr << "[FAIL] " << (msg) << " (line " << __LINE__ << ")\n";     \
        }                                                                          \
    } while (0)

static std::string make_compressible_payload(size_t bytes) {
    std::string out;
    out.reserve(bytes);
    const std::string block =
        "VOID_NTFS_WOF_TRANSPARENT_DENSIFIER_TEST_BLOCK_0123456789_ABCDEFGHIJKLMNOPQRSTUVWXYZ\n";
    while (out.size() < bytes) {
        out.append(block);
    }
    out.resize(bytes);
    return out;
}

static std::string read_file_bytes(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
}

int main() {
    std::cout << "=== VOID C++23 Native Unit & Live NTFS/WOF Integration Suite (v"
              << "1.1.0" << ") ===\n";

    // 1. Formatters & utilities
    CHECK(format_bytes(0) == L"0 B", "format_bytes(0)");
    CHECK(format_bytes(1024) == L"1.00 KB", "format_bytes(1024)");
    CHECK(format_bytes(1024ULL * 1024ULL * 512ULL) == L"512.00 MB", "format_bytes(512 MB)");
    CHECK(format_eta(65.0) == L"01:05", "format_eta(65s)");
    CHECK(format_eta(3661.0) == L"1h 01m 01s", "format_eta(3661s)");
    CHECK(format_count(1234567) == L"1,234,567", "format_count(1,234,567)");
    CHECK(parse_hex_color(L"#8b5cf6", 0) == RGB(139, 92, 246), "parse_hex_color(#8b5cf6)");

    // 1b. Privilege level helpers & User baseline switch
    CHECK(std::wstring(privilege_level_name(PrivilegeLevel::User)) == L"user" && std::wstring(privilege_level_label(PrivilegeLevel::User)) == L"User",
          "privilege_level_name(User)");
    CHECK(std::wstring(privilege_level_name(PrivilegeLevel::System)) == L"system" && std::wstring(privilege_level_label(PrivilegeLevel::System)) == L"System",
          "privilege_level_name(System)");
    CHECK(std::wstring(privilege_level_name(PrivilegeLevel::TrustedInstaller)) == L"trustedinstaller" && std::wstring(privilege_level_label(PrivilegeLevel::TrustedInstaller)) == L"TrustedInstaller",
          "privilege_level_name(TrustedInstaller)");
    {
        const auto priv_res = PrivilegeManager::instance().switch_to(PrivilegeLevel::User);
        CHECK(priv_res.ok && priv_res.active == PrivilegeLevel::User,
              "PrivilegeManager::switch_to(User) succeeds cleanly");
    }

    const auto m = detect_machine_info();
    CHECK(m.cpu_count >= 1 && m.total_ram_mb >= 512 && m.ram_detected, "detect_machine_info()");

    // 2. Exclusions & LZ77 estimator
    const auto rules = CompiledExclusions::compile({L"C:\\SkipMe"}, {L"razer", L"cache"});
    CHECK(rules.is_excluded(L"c:\\skipme\\sub\\file.txt", L"file.txt"), "Exclusion path subtree match");
    CHECK(rules.is_excluded(L"c:\\app\\razer_driver.dll", L"razer_driver.dll"), "Exclusion keyword match");
    CHECK(!rules.is_excluded(L"c:\\app\\normal_game.pak", L"normal_game.pak"), "Non-excluded path passes");
    CHECK(incompressible_extensions().contains(L".mkv"), "Incompressible extension filter (.mkv)");
    CHECK(!incompressible_extensions().contains(L".txt"), "Compressible extension passes (.txt)");

    // 3. Create live NTFS test sandbox directory
    const fs::path sandbox = fs::temp_directory_path() / L"void_lbbdsa_unit_sandbox";
    std::error_code ec;
    fs::remove_all(sandbox, ec);
    fs::remove(fs::temp_directory_path() / L"void_unit_test_settings.ini", ec);
    fs::create_directories(sandbox / L"sub", ec);
    fs::create_directories(sandbox / L"excluded_razer", ec);

    const std::string payload = make_compressible_payload(512 * 1024); // 512 KiB highly compressible
    const fs::path f_lzx      = sandbox / L"sample_lzx.txt";
    const fs::path f_x16      = sandbox / L"sub" / L"sample_x16k.json";
    const fs::path f_excl     = sandbox / L"excluded_razer" / L"skip.txt";
    {
        std::ofstream(f_lzx, std::ios::binary) << payload;
        std::ofstream(f_x16, std::ios::binary) << payload;
        std::ofstream(f_excl, std::ios::binary) << payload;
    }

    // 4. LZ77 compresstimation accuracy check
    const uint64_t est = estimate_compressed_size(f_lzx.wstring(), payload.size());
    CHECK(est < payload.size() / 2, "Pure C++23 64 KiB LZ77 estimator predicts >50% compression");

    // 5. Atomic VOID.ini round-trip (including v1.1.0 privilege_level)
    {
        VoidSettings s{};
        s.ini_path            = (fs::temp_directory_path() / L"void_unit_test_settings.ini").wstring();
        s.target_path         = sandbox.wstring();
        s.algorithm           = Algorithm::Xpress16K;
        s.operation_mode      = OperationMode::Analyze;
        s.privilege_level     = PrivilegeLevel::TrustedInstaller;
        s.exclude_keywords    = {L"Razer", L"Temp"};
        s.compression_threads = 12;
        CHECK(s.save(), "VoidSettings::save() atomic write");

        VoidSettings s2{};
        CHECK(s2.load(s.ini_path), "VoidSettings::load() round-trip");
        CHECK(s2.algorithm == Algorithm::Xpress16K && s2.operation_mode == OperationMode::Analyze &&
                  s2.privilege_level == PrivilegeLevel::TrustedInstaller &&
                  s2.compression_threads == 12u && s2.exclude_keywords.size() == 2,
              "VoidSettings fields (incl. privilege_level) preserved verbatim");
    }

    // 6. Live NTFS/WOF Direct API Test — Fixes #1 (GetCompressedFileSizeW), #2 (WofIsExternalFile), #4 (Direct WOF), #5 (Decompress)
    const uint64_t disk_before = get_on_disk_size(f_lzx.wstring());
    CHECK(disk_before >= payload.size(), "Baseline on-disk size >= logical size");

    const auto c_res = compress_file_direct_wof(f_lzx.wstring(), Algorithm::Lzx);
    CHECK(c_res.ok && !c_res.not_beneficial, "Direct WOF LZX compression succeeded");
    CHECK(c_res.size_after < c_res.size_before / 4,
          "Fix #1: GetCompressedFileSizeW confirms >75% real on-disk reduction");
    CHECK(get_logical_size(f_lzx.wstring()) == payload.size(),
          "Logical size remains 100% unchanged (transparent WOF)");

    const auto st_after = query_compression_state(f_lzx.wstring());
    CHECK(st_after.is_compressed && st_after.is_wof,
          "Fix #2: query_compression_state detects WOF/CompactOS backing");
    CHECK(read_file_bytes(f_lzx) == payload,
          "Compressed file reads back 100% byte-for-byte identical");

    // 7. Decompression round-trip (Fix #5)
    const auto d_res = decompress_file_direct_wof(f_lzx.wstring());
    CHECK(d_res.ok, "Fix #5: Direct WOF Decompression succeeded");
    const auto st_decomp = query_compression_state(f_lzx.wstring());
    CHECK(!st_decomp.is_compressed && !st_decomp.is_wof,
          "Decompressed file has WOF backing cleanly removed");
    CHECK(read_file_bytes(f_lzx) == payload,
          "Decompressed file is 100% byte-for-byte identical");

    // 8. JobObjectGuard RAII zero-handle-leak test (Fix #3)
    DWORD h_before = 0, h_after = 0;
    GetProcessHandleCount(GetCurrentProcess(), &h_before);
    for (int i = 0; i < 25; ++i) {
        JobObjectGuard g;
        HANDLE j = CreateJobObjectW(nullptr, nullptr);
        if (j) CloseHandle(j);
    }
    GetProcessHandleCount(GetCurrentProcess(), &h_after);
    CHECK(h_after <= h_before + 2, "Fix #3: Zero Job Object kernel handle leaks");

    // 9. Full End-to-End VoidEngine pipeline test (Compress -> Skip already compressed -> Decompress)
    {
        VoidSettings cfg{};
        cfg.target_path         = sandbox.wstring();
        cfg.algorithm           = Algorithm::Lzx;
        cfg.operation_mode      = OperationMode::Compress;
        cfg.engine_backend      = EngineBackend::DirectWof;
        cfg.min_size_kb         = 1;
        cfg.skip_compressed     = true;
        cfg.exclude_keywords    = {L"razer"};
        cfg.compression_threads = 4;
        cfg.disk_io_threads     = 4;

        EngineSummary sum1{};
        VoidEngine eng;
        eng.start(cfg, EngineCallbacks{nullptr, nullptr, [&](const EngineSummary& s) { sum1 = s; }});
        eng.join();

        CHECK(!sum1.failed && sum1.files_succeeded >= 2 && sum1.actual_saved > 500000,
              "VoidEngine Phase 1+2 compressed 2 files & reclaimed >500 KB real on-disk space");
        CHECK(sum1.potential_savings > 200000,
              "Issue #9: VoidEngine reports positive Estimated Space Reclaimable (>200 KB)");

        // Second pass with skip_compressed=true should find 0 compressible candidates (Fix #2 live proof!)
        EngineSummary sum2{};
        eng.start(cfg, EngineCallbacks{nullptr, nullptr, [&](const EngineSummary& s) { sum2 = s; }});
        eng.join();
        CHECK(sum2.candidates_total == 0,
              "Fix #2 E2E: Second VoidEngine pass skips 100% of already WOF-compressed files");

        // Third pass: Decompress all
        cfg.operation_mode = OperationMode::Decompress;
        EngineSummary sum3{};
        eng.start(cfg, EngineCallbacks{nullptr, nullptr, [&](const EngineSummary& s) { sum3 = s; }});
        eng.join();
        CHECK(!sum3.failed && sum3.files_succeeded >= 2,
              "VoidEngine Decompress mode restored all WOF-compressed files cleanly");
    }

    fs::remove_all(sandbox, ec);
    std::cout << "\nSummary: " << g_passed << " PASSED, " << g_failed << " FAILED.\n";
    return g_failed == 0 ? 0 : 1;
}
