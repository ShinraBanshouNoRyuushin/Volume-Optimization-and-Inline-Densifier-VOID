#pragma once

#include <cstdint>
#include <string_view>

namespace void_app {

inline constexpr std::wstring_view kAppShortName   = L"VOID";
inline constexpr std::wstring_view kAppFullName    = L"Volume Optimization and Inline Densifier";
inline constexpr std::wstring_view kAppVersion     = L"1.1.0";
inline constexpr std::wstring_view kWindowTitle    = L"VOID \u2014 Volume Optimization and Inline Densifier v1.1.0";
inline constexpr std::wstring_view kIniFileName    = L"VOID.ini";
inline constexpr uint32_t          kResourceIconId = 101;

enum class Algorithm : uint32_t {
    Xpress4K  = 0,
    Lzx       = 1,
    Xpress8K  = 2,
    Xpress16K = 3,
};

enum class OperationMode : uint32_t {
    Compress   = 0,
    Analyze    = 1,
    Decompress = 2,
};

enum class EstimateMode : uint32_t {
    Fast     = 0,
    Accurate = 1,
};

enum class EngineBackend : uint32_t {
    DirectWof  = 0,
    CompactExe = 1,
};

enum class PrivilegeLevel : uint32_t {
    User             = 0,
    System           = 1,
    TrustedInstaller = 2,
};

enum class LogLevel : uint32_t {
    Error = 0,
    Warn  = 1,
    Info  = 2,
    Trace = 3,
};

inline constexpr std::wstring_view algorithm_name(Algorithm a) noexcept {
    switch (a) {
        case Algorithm::Xpress4K:  return L"XPRESS4K";
        case Algorithm::Xpress8K:  return L"XPRESS8K";
        case Algorithm::Xpress16K: return L"XPRESS16K";
        case Algorithm::Lzx:       return L"LZX";
    }
    return L"LZX";
}

inline constexpr std::wstring_view algorithm_desc(Algorithm a) noexcept {
    switch (a) {
        case Algorithm::Xpress4K:  return L"XPRESS4K  \u2014  Fastest, lowest ratio";
        case Algorithm::Xpress8K:  return L"XPRESS8K  \u2014  Fast, low-medium ratio";
        case Algorithm::Xpress16K: return L"XPRESS16K \u2014  Balanced speed & ratio";
        case Algorithm::Lzx:       return L"LZX       \u2014  Maximum ratio (default)";
    }
    return L"LZX       \u2014  Maximum ratio (default)";
}

inline constexpr std::wstring_view operation_mode_name(OperationMode m) noexcept {
    switch (m) {
        case OperationMode::Compress:   return L"compress";
        case OperationMode::Analyze:    return L"analyze";
        case OperationMode::Decompress: return L"decompress";
    }
    return L"compress";
}

inline constexpr std::wstring_view estimate_mode_name(EstimateMode m) noexcept {
    return m == EstimateMode::Accurate ? L"accurate" : L"fast";
}

inline constexpr std::wstring_view engine_backend_name(EngineBackend b) noexcept {
    return b == EngineBackend::CompactExe ? L"compact" : L"wof";
}

inline constexpr std::wstring_view privilege_level_name(PrivilegeLevel p) noexcept {
    switch (p) {
        case PrivilegeLevel::User:             return L"user";
        case PrivilegeLevel::System:           return L"system";
        case PrivilegeLevel::TrustedInstaller: return L"trustedinstaller";
    }
    return L"user";
}

inline constexpr std::wstring_view privilege_level_label(PrivilegeLevel p) noexcept {
    switch (p) {
        case PrivilegeLevel::User:             return L"User";
        case PrivilegeLevel::System:           return L"System";
        case PrivilegeLevel::TrustedInstaller: return L"TrustedInstaller";
    }
    return L"User";
}

inline constexpr std::wstring_view log_level_name(LogLevel l) noexcept {
    switch (l) {
        case LogLevel::Error: return L"ERROR";
        case LogLevel::Warn:  return L"WARN";
        case LogLevel::Info:  return L"INFO";
        case LogLevel::Trace: return L"TRACE";
    }
    return L"INFO";
}

} // namespace void_app
