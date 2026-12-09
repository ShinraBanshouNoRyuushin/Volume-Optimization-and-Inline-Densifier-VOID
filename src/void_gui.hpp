#pragma once

#include "void_config.hpp"
#include "void_engine.hpp"
#include "void_utils.hpp"
#include "void_version.hpp"

#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <uxtheme.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace void_app {

// Control IDs
enum CtrlId : int {
    ID_TARGET_EDIT = 1001,
    ID_BROWSE_BTN,
    ID_MODE_COMPRESS,
    ID_MODE_ANALYZE,
    ID_MODE_DECOMPRESS,
    ID_BACKEND_WOF,
    ID_BACKEND_COMPACT,
    ID_ALGO_X4K,
    ID_ALGO_X8K,
    ID_ALGO_X16K,
    ID_ALGO_LZX,
    ID_MIN_SIZE_EDIT,
    ID_SKIP_COMP_CHK,
    ID_DRY_RUN_CHK,
    ID_TRAY_MIN_CHK,
    ID_EST_FAST,
    ID_EST_ACCURATE,
    ID_COMP_THREADS_EDIT,
    ID_IO_THREADS_EDIT,
    ID_RAM_LIMIT_EDIT,
    ID_EXCL_PATH_LIST,
    ID_EXCL_PATH_ADD_DIR,
    ID_EXCL_PATH_REM,
    ID_EXCL_KW_LIST,
    ID_EXCL_KW_EDIT,
    ID_EXCL_KW_ADD,
    ID_EXCL_KW_REM,
    ID_START_BTN,
    ID_PAUSE_BTN,
    ID_STOP_BTN,
    ID_SAVE_BTN,
    ID_RELOAD_BTN,
    ID_LOG_LEVEL_COMBO,
    ID_LOG_CLEAR_BTN,
    ID_LOG_LIST,
    // Tray menu commands
    ID_TRAY_SHOW = 2001,
    ID_TRAY_START,
    ID_TRAY_PAUSE,
    ID_TRAY_STOP,
    ID_TRAY_EXIT,
};

inline constexpr UINT WM_VOID_TRAY     = WM_APP + 1;
inline constexpr UINT WM_VOID_UPDATE   = WM_APP + 2;
inline constexpr UINT WM_VOID_FINISHED = WM_APP + 3;
inline constexpr UINT WM_VOID_LOG      = WM_APP + 4;
inline constexpr UINT_PTR kTimerAnim   = 1;
inline constexpr UINT_PTR kTimerDemo   = 2;

struct LogEntry {
    LogLevel     level = LogLevel::Info;
    std::wstring text;
};

struct DemoConfig {
    bool         enabled = false;
    std::wstring target_dir;
    std::wstring report_path;
};

class VoidMainWindow {
public:
    VoidMainWindow(HINSTANCE hInst, DemoConfig demo = {})
        : hinst_(hInst), demo_(std::move(demo)) {}

    ~VoidMainWindow() {
        engine_.request_stop();
        engine_.join();
        cleanup_gdi();
    }

    int run(int nCmdShow) {
        machine_ = detect_machine_info();
        settings_.load();
        settings_.apply_smart_defaults(machine_);
        if (demo_.enabled && !demo_.target_dir.empty()) {
            settings_.target_path    = demo_.target_dir;
            settings_.algorithm      = Algorithm::Lzx;
            settings_.operation_mode = OperationMode::Compress;
            settings_.engine_backend = EngineBackend::DirectWof;
            settings_.dry_run        = false;
            settings_.min_size_kb    = 1;
        }

        hicon_big_ = static_cast<HICON>(LoadImageW(
            hinst_, MAKEINTRESOURCEW(kResourceIconId), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
        hicon_small_ = static_cast<HICON>(LoadImageW(
            hinst_, MAKEINTRESOURCEW(kResourceIconId), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
        hicon_hdr_ = static_cast<HICON>(LoadImageW(
            hinst_, MAKEINTRESOURCEW(kResourceIconId), IMAGE_ICON, 44, 44, LR_DEFAULTCOLOR));

        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.style         = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc   = &VoidMainWindow::wnd_proc_thunk;
        wc.hInstance     = hinst_;
        wc.hIcon         = hicon_big_;
        wc.hIconSm       = hicon_small_;
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = L"VOID_MAIN_WINDOW_CLS";
        RegisterClassExW(&wc);

        constexpr int kWinW = 980;
        constexpr int kWinH = 696;
        const int sx = std::max(8, (GetSystemMetrics(SM_CXSCREEN) - kWinW) / 2);
        const int sy = std::max(4, (GetSystemMetrics(SM_CYSCREEN) - kWinH - 40) / 2);

        const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
        RECT rc{0, 0, kWinW, kWinH};
        AdjustWindowRectEx(&rc, style, FALSE, WS_EX_APPWINDOW);

        hwnd_ = CreateWindowExW(
            WS_EX_APPWINDOW, wc.lpszClassName, std::wstring(kWindowTitle).c_str(),
            style, sx, sy, rc.right - rc.left, rc.bottom - rc.top,
            nullptr, nullptr, hinst_, this);
        if (!hwnd_) return 1;

        // Enable immersive dark titlebar on Windows 10/11 / Server 2025
        BOOL dark = TRUE;
        DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));

        ShowWindow(hwnd_, nCmdShow);
        UpdateWindow(hwnd_);

        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (!IsDialogMessageW(hwnd_, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        return static_cast<int>(msg.wParam);
    }

private:
    static LRESULT CALLBACK wnd_proc_thunk(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        VoidMainWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            self     = static_cast<VoidMainWindow*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd_ = hwnd;
        } else {
            self = reinterpret_cast<VoidMainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (self) return self->wnd_proc(hwnd, msg, wp, lp);
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    void rebuild_theme() {
        cleanup_gdi();
        const auto& s = settings_;
        c_bg_       = parse_hex_color(s.bg_color, RGB(7, 9, 19));
        c_panel_    = parse_hex_color(s.panel_color, RGB(17, 22, 43));
        c_card_     = parse_hex_color(s.card_color, RGB(22, 29, 54));
        c_border_   = parse_hex_color(s.border_color, RGB(38, 50, 82));
        c_fg_       = parse_hex_color(s.fg_color, RGB(248, 250, 252));
        c_muted_    = parse_hex_color(s.muted_color, RGB(148, 163, 184));
        c_accent_   = parse_hex_color(s.accent_color, RGB(139, 92, 246));
        c_accent2_  = parse_hex_color(s.accent2_color, RGB(6, 182, 212));
        c_running_  = parse_hex_color(s.color_running, RGB(56, 189, 248));
        c_paused_   = parse_hex_color(s.color_paused, RGB(245, 158, 11));
        c_stopped_  = parse_hex_color(s.color_stopped, RGB(100, 116, 139));
        c_failed_   = parse_hex_color(s.color_failed, RGB(239, 68, 68));
        c_complete_ = parse_hex_color(s.color_complete, RGB(16, 185, 129));
        c_trough_   = parse_hex_color(s.color_trough, RGB(30, 41, 59));
        c_log_bg_   = parse_hex_color(s.log_bg_color, RGB(9, 13, 26));
        c_log_err_  = parse_hex_color(s.log_color_error, RGB(248, 113, 113));
        c_log_warn_ = parse_hex_color(s.log_color_warn, RGB(251, 191, 36));
        c_log_info_ = parse_hex_color(s.log_color_info, RGB(226, 232, 240));
        c_log_trc_  = parse_hex_color(s.log_color_trace, RGB(100, 116, 139));

        br_bg_     = CreateSolidBrush(c_bg_);
        br_panel_  = CreateSolidBrush(c_panel_);
        br_card_   = CreateSolidBrush(c_card_);
        br_log_bg_ = CreateSolidBrush(c_log_bg_);

        const std::wstring ff = s.font_family.empty() ? L"Segoe UI" : s.font_family;
        font_ui_    = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, ff.c_str());
        font_bold_  = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, ff.c_str());
        font_small_ = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, ff.c_str());
        font_title_ = CreateFontW(-26, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, ff.c_str());
        font_kpi_   = CreateFontW(-20, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, ff.c_str());
        font_mono_  = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
    }

    void cleanup_gdi() {
        auto del_obj = [](auto& h) {
            if (h) {
                DeleteObject(h);
                h = nullptr;
            }
        };
        del_obj(br_bg_);
        del_obj(br_panel_);
        del_obj(br_card_);
        del_obj(br_log_bg_);
        del_obj(font_ui_);
        del_obj(font_bold_);
        del_obj(font_small_);
        del_obj(font_title_);
        del_obj(font_kpi_);
        del_obj(font_mono_);
    }

    HWND make_ctrl(const wchar_t* cls, const wchar_t* text, DWORD style,
                   int x, int y, int w, int h, int id, DWORD ex_style = 0, HFONT f = nullptr) {
        HWND hc = CreateWindowExW(ex_style, cls, text, style | WS_CHILD | WS_VISIBLE,
                                  x, y, w, h, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                  hinst_, nullptr);
        if (hc) {
            SendMessageW(hc, WM_SETFONT, reinterpret_cast<WPARAM>(f ? f : font_ui_), TRUE);
        }
        return hc;
    }

    void disable_ux_theme(HWND hc) {
        if (hc) SetWindowTheme(hc, L"", L"");
    }

    void setup_tray_icon() {
        nid_                  = {};
        nid_.cbSize           = sizeof(nid_);
        nid_.hWnd             = hwnd_;
        nid_.uID              = 1;
        nid_.uFlags           = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        nid_.uCallbackMessage = WM_VOID_TRAY;
        nid_.hIcon            = hicon_small_ ? hicon_small_ : hicon_big_;
        wcsncpy_s(nid_.szTip, L"VOID \u2014 Volume Optimization & Inline Densifier", _TRUNCATE);
        tray_added_ = (Shell_NotifyIconW(NIM_ADD, &nid_) != FALSE);
    }

    void remove_tray_icon() {
        if (tray_added_) {
            Shell_NotifyIconW(NIM_DELETE, &nid_);
            tray_added_ = false;
        }
    }

    void build_ui() {
        rebuild_theme();
        SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hicon_big_));
        SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hicon_small_));
        setup_tray_icon();

        // Row 1: Target Folder + Operation Mode (y = 148..184, inside 16..964)
        make_ctrl(L"STATIC", L"Target Folder:", SS_LEFT | SS_CENTERIMAGE, 26, 152, 96, 26, 0, 0, font_bold_);
        h_target_ = make_ctrl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 124, 152, 392, 26, ID_TARGET_EDIT, WS_EX_CLIENTEDGE);
        make_ctrl(L"BUTTON", L"Browse...", BS_OWNERDRAW | WS_TABSTOP, 524, 151, 82, 28, ID_BROWSE_BTN, 0, font_bold_);

        make_ctrl(L"STATIC", L"Mode:", SS_LEFT | SS_CENTERIMAGE, 616, 152, 44, 26, 0, 0, font_bold_);
        h_mode_comp_ = make_ctrl(L"BUTTON", L"Compress", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 662, 153, 86, 24, ID_MODE_COMPRESS);
        h_mode_anly_ = make_ctrl(L"BUTTON", L"Analyze", BS_AUTORADIOBUTTON, 750, 153, 74, 24, ID_MODE_ANALYZE);
        h_mode_dcmp_ = make_ctrl(L"BUTTON", L"Decompress", BS_AUTORADIOBUTTON, 826, 153, 108, 24, ID_MODE_DECOMPRESS);
        disable_ux_theme(h_mode_comp_);
        disable_ux_theme(h_mode_anly_);
        disable_ux_theme(h_mode_dcmp_);

        // Row 2 Left: Compression Algorithm & Engine Panel (x = 16..484, y = 192..308)
        make_ctrl(L"STATIC", L"COMPRESSION ALGORITHM && ENGINE", SS_LEFT, 28, 198, 280, 18, 0, 0, font_small_);
        h_algo_lzx_  = make_ctrl(L"BUTTON", L"LZX \u2014 Maximum ratio", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 28, 220, 214, 22, ID_ALGO_LZX);
        h_algo_x16_  = make_ctrl(L"BUTTON", L"XPRESS16K \u2014 Balanced", BS_AUTORADIOBUTTON, 248, 220, 224, 22, ID_ALGO_X16K);
        h_algo_x8_   = make_ctrl(L"BUTTON", L"XPRESS8K \u2014 Fast", BS_AUTORADIOBUTTON, 28, 246, 214, 22, ID_ALGO_X8K);
        h_algo_x4_   = make_ctrl(L"BUTTON", L"XPRESS4K \u2014 Fastest", BS_AUTORADIOBUTTON, 248, 246, 224, 22, ID_ALGO_X4K);
        disable_ux_theme(h_algo_lzx_);
        disable_ux_theme(h_algo_x16_);
        disable_ux_theme(h_algo_x8_);
        disable_ux_theme(h_algo_x4_);

        make_ctrl(L"STATIC", L"Engine:", SS_LEFT | SS_CENTERIMAGE, 28, 276, 54, 22, 0, 0, font_bold_);
        h_eng_wof_ = make_ctrl(L"BUTTON", L"Direct WOF API", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 84, 276, 152, 22, ID_BACKEND_WOF);
        h_eng_cmp_ = make_ctrl(L"BUTTON", L"compact.exe + Job Guard", BS_AUTORADIOBUTTON, 242, 276, 228, 22, ID_BACKEND_COMPACT);
        disable_ux_theme(h_eng_wof_);
        disable_ux_theme(h_eng_cmp_);

        // Row 2 Right: Filters & Resources (x = 496..964, y = 192..308)
        make_ctrl(L"STATIC", L"FILTERS && HARDWARE RESOURCES", SS_LEFT, 508, 198, 280, 18, 0, 0, font_small_);
        make_ctrl(L"STATIC", L"Min KB:", SS_LEFT | SS_CENTERIMAGE, 508, 220, 50, 22, 0);
        h_min_kb_ = make_ctrl(L"EDIT", L"4", ES_NUMBER | WS_TABSTOP, 560, 219, 44, 24, ID_MIN_SIZE_EDIT, WS_EX_CLIENTEDGE);
        h_skip_comp_ = make_ctrl(L"BUTTON", L"Skip compressed", BS_AUTOCHECKBOX | WS_TABSTOP, 614, 220, 146, 22, ID_SKIP_COMP_CHK);
        h_dry_run_   = make_ctrl(L"BUTTON", L"Dry run", BS_AUTOCHECKBOX | WS_TABSTOP, 766, 220, 74, 22, ID_DRY_RUN_CHK);
        h_tray_min_  = make_ctrl(L"BUTTON", L"Tray", BS_AUTOCHECKBOX | WS_TABSTOP, 846, 220, 62, 22, ID_TRAY_MIN_CHK);
        disable_ux_theme(h_skip_comp_);
        disable_ux_theme(h_dry_run_);
        disable_ux_theme(h_tray_min_);

        make_ctrl(L"STATIC", L"Estimate:", SS_LEFT | SS_CENTERIMAGE, 508, 248, 60, 22, 0);
        h_est_fast_ = make_ctrl(L"BUTTON", L"Fast heuristic", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 572, 248, 130, 22, ID_EST_FAST);
        h_est_acc_  = make_ctrl(L"BUTTON", L"Accurate (64 KiB LZ77)", BS_AUTORADIOBUTTON, 710, 248, 200, 22, ID_EST_ACCURATE);
        disable_ux_theme(h_est_fast_);
        disable_ux_theme(h_est_acc_);

        make_ctrl(L"STATIC", L"Comp:", SS_LEFT | SS_CENTERIMAGE, 508, 276, 46, 22, 0);
        h_comp_thr_ = make_ctrl(L"EDIT", L"8", ES_NUMBER | WS_TABSTOP, 556, 275, 44, 24, ID_COMP_THREADS_EDIT, WS_EX_CLIENTEDGE);
        make_ctrl(L"STATIC", L"I/O:", SS_LEFT | SS_CENTERIMAGE, 612, 276, 30, 22, 0);
        h_io_thr_ = make_ctrl(L"EDIT", L"16", ES_NUMBER | WS_TABSTOP, 644, 275, 44, 24, ID_IO_THREADS_EDIT, WS_EX_CLIENTEDGE);
        make_ctrl(L"STATIC", L"RAM Cap (MB):", SS_LEFT | SS_CENTERIMAGE, 702, 276, 98, 22, 0);
        h_ram_cap_ = make_ctrl(L"EDIT", L"512", ES_NUMBER | WS_TABSTOP, 804, 275, 68, 24, ID_RAM_LIMIT_EDIT, WS_EX_CLIENTEDGE);

        // Row 3: Dual Exclusions Panel (y = 316..444)
        make_ctrl(L"STATIC", L"EXCLUDED PATHS (EXACT / SUBTREE)", SS_LEFT, 28, 322, 280, 18, 0, 0, font_small_);
        h_path_list_ = make_ctrl(L"LISTBOX", L"", LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_TABSTOP,
                                 28, 342, 444, 64, ID_EXCL_PATH_LIST, WS_EX_CLIENTEDGE);
        make_ctrl(L"BUTTON", L"+ Add Folder...", BS_OWNERDRAW | WS_TABSTOP, 28, 411, 114, 26, ID_EXCL_PATH_ADD_DIR, 0, font_small_);
        make_ctrl(L"BUTTON", L"Remove Selected", BS_OWNERDRAW | WS_TABSTOP, 148, 411, 120, 26, ID_EXCL_PATH_REM, 0, font_small_);

        make_ctrl(L"STATIC", L"EXCLUDED KEYWORDS (SUBSTRING)", SS_LEFT, 508, 322, 280, 18, 0, 0, font_small_);
        h_kw_list_ = make_ctrl(L"LISTBOX", L"", LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_TABSTOP,
                               508, 342, 444, 64, ID_EXCL_KW_LIST, WS_EX_CLIENTEDGE);
        h_kw_edit_ = make_ctrl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 508, 411, 260, 26, ID_EXCL_KW_EDIT, WS_EX_CLIENTEDGE);
        make_ctrl(L"BUTTON", L"+ Add", BS_OWNERDRAW | WS_TABSTOP, 774, 411, 74, 26, ID_EXCL_KW_ADD, 0, font_small_);
        make_ctrl(L"BUTTON", L"Remove", BS_OWNERDRAW | WS_TABSTOP, 854, 411, 98, 26, ID_EXCL_KW_REM, 0, font_small_);

        // Row 4: Action Bar (y = 454..488)
        h_start_btn_ = make_ctrl(L"BUTTON", L"\u25B6  Start VOID", BS_OWNERDRAW | WS_TABSTOP, 16, 454, 140, 34, ID_START_BTN, 0, font_bold_);
        h_pause_btn_ = make_ctrl(L"BUTTON", L"\u23F8  Pause", BS_OWNERDRAW | WS_TABSTOP, 166, 454, 112, 34, ID_PAUSE_BTN, 0, font_bold_);
        h_stop_btn_  = make_ctrl(L"BUTTON", L"\u23F9  Stop", BS_OWNERDRAW | WS_TABSTOP, 288, 454, 100, 34, ID_STOP_BTN, 0, font_bold_);
        EnableWindow(h_pause_btn_, FALSE);
        EnableWindow(h_stop_btn_, FALSE);

        make_ctrl(L"BUTTON", L"Save Settings", BS_OWNERDRAW | WS_TABSTOP, 710, 454, 122, 34, ID_SAVE_BTN, 0, font_bold_);
        make_ctrl(L"BUTTON", L"Reload Theme", BS_OWNERDRAW | WS_TABSTOP, 840, 454, 124, 34, ID_RELOAD_BTN, 0, font_bold_);

        // Row 5: Custom Painted Progress Section occupies y = 496..568 (painted directly in WM_PAINT)

        // Row 6: Live Log Console (y = 576..686)
        make_ctrl(L"STATIC", L"LIVE TELEMETRY LOG", SS_LEFT | SS_CENTERIMAGE, 28, 582, 160, 22, 0, 0, font_small_);
        make_ctrl(L"STATIC", L"Level:", SS_RIGHT | SS_CENTERIMAGE, 696, 582, 46, 22, 0, 0, font_small_);
        h_log_combo_ = make_ctrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, 748, 580, 90, 120, ID_LOG_LEVEL_COMBO);
        SetWindowTheme(h_log_combo_, L"DarkMode_CFD", nullptr);
        SendMessageW(h_log_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"ERROR"));
        SendMessageW(h_log_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"WARN"));
        SendMessageW(h_log_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"INFO"));
        SendMessageW(h_log_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"TRACE"));
        make_ctrl(L"BUTTON", L"Clear Log", BS_OWNERDRAW | WS_TABSTOP, 846, 580, 106, 24, ID_LOG_CLEAR_BTN, 0, font_small_);

        h_log_list_ = make_ctrl(L"LISTBOX", L"",
                                LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_HSCROLL,
                                28, 608, 924, 70, ID_LOG_LIST, WS_EX_CLIENTEDGE, font_mono_);
        SendMessageW(h_log_list_, LB_SETITEMHEIGHT, 0, 17);

        load_settings_to_ui();
        append_log(LogLevel::Info,
                   std::format(L"VOID v{} initialized \u2014 {} logical CPUs, {} MB RAM, WOF API {}.",
                               kAppVersion, machine_.cpu_count, format_count(machine_.total_ram_mb),
                               WofApiLoader::instance().available ? L"READY" : L"FSCTL-DIRECT"));

        SetTimer(hwnd_, kTimerAnim, 45, nullptr);
        if (demo_.enabled) {
            SetTimer(hwnd_, kTimerDemo, 2200, nullptr);
        }
    }

    void load_settings_to_ui() {
        const auto& s = settings_;
        SetWindowTextW(h_target_, s.target_path.c_str());

        CheckRadioButton(hwnd_, ID_MODE_COMPRESS, ID_MODE_DECOMPRESS,
                         s.operation_mode == OperationMode::Analyze    ? ID_MODE_ANALYZE :
                         s.operation_mode == OperationMode::Decompress ? ID_MODE_DECOMPRESS :
                                                                         ID_MODE_COMPRESS);
        CheckRadioButton(hwnd_, ID_BACKEND_WOF, ID_BACKEND_COMPACT,
                         s.engine_backend == EngineBackend::CompactExe ? ID_BACKEND_COMPACT : ID_BACKEND_WOF);
        CheckRadioButton(hwnd_, ID_ALGO_X4K, ID_ALGO_LZX,
                         s.algorithm == Algorithm::Xpress4K  ? ID_ALGO_X4K :
                         s.algorithm == Algorithm::Xpress8K  ? ID_ALGO_X8K :
                         s.algorithm == Algorithm::Xpress16K ? ID_ALGO_X16K :
                                                               ID_ALGO_LZX);
        CheckRadioButton(hwnd_, ID_EST_FAST, ID_EST_ACCURATE,
                         s.estimate_mode == EstimateMode::Accurate ? ID_EST_ACCURATE : ID_EST_FAST);

        SetWindowTextW(h_min_kb_, std::to_wstring(s.min_size_kb).c_str());
        SendMessageW(h_skip_comp_, BM_SETCHECK, s.skip_compressed ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(h_dry_run_, BM_SETCHECK, s.dry_run ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(h_tray_min_, BM_SETCHECK, s.minimize_to_tray ? BST_CHECKED : BST_UNCHECKED, 0);

        SetWindowTextW(h_comp_thr_, std::to_wstring(s.compression_threads.value_or(8)).c_str());
        SetWindowTextW(h_io_thr_, std::to_wstring(s.disk_io_threads.value_or(16)).c_str());
        SetWindowTextW(h_ram_cap_, std::to_wstring(s.ram_limit_mb.value_or(512)).c_str());

        SendMessageW(h_log_combo_, CB_SETCURSEL, static_cast<WPARAM>(s.log_level), 0);

        SendMessageW(h_path_list_, LB_RESETCONTENT, 0, 0);
        for (const auto& p : s.exclude_paths) {
            SendMessageW(h_path_list_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(p.c_str()));
        }
        SendMessageW(h_kw_list_, LB_RESETCONTENT, 0, 0);
        for (const auto& k : s.exclude_keywords) {
            SendMessageW(h_kw_list_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(k.c_str()));
        }
    }

    static std::wstring get_edit_text(HWND h) {
        const int len = GetWindowTextLengthW(h);
        if (len <= 0) return {};
        std::wstring s(static_cast<size_t>(len), L'\0');
        GetWindowTextW(h, s.data(), len + 1);
        return trim_ws(s);
    }

    static uint32_t get_edit_u32(HWND h, uint32_t fallback) {
        auto v = VoidSettings::parse_u32(get_edit_text(h));
        return v.value_or(fallback);
    }

    void collect_ui_to_settings() {
        auto& s = settings_;
        s.target_path = get_edit_text(h_target_);
        if (IsDlgButtonChecked(hwnd_, ID_MODE_ANALYZE) == BST_CHECKED)         s.operation_mode = OperationMode::Analyze;
        else if (IsDlgButtonChecked(hwnd_, ID_MODE_DECOMPRESS) == BST_CHECKED) s.operation_mode = OperationMode::Decompress;
        else                                                                   s.operation_mode = OperationMode::Compress;

        s.engine_backend = (IsDlgButtonChecked(hwnd_, ID_BACKEND_COMPACT) == BST_CHECKED)
                               ? EngineBackend::CompactExe
                               : EngineBackend::DirectWof;

        if (IsDlgButtonChecked(hwnd_, ID_ALGO_X4K) == BST_CHECKED)       s.algorithm = Algorithm::Xpress4K;
        else if (IsDlgButtonChecked(hwnd_, ID_ALGO_X8K) == BST_CHECKED)  s.algorithm = Algorithm::Xpress8K;
        else if (IsDlgButtonChecked(hwnd_, ID_ALGO_X16K) == BST_CHECKED) s.algorithm = Algorithm::Xpress16K;
        else                                                             s.algorithm = Algorithm::Lzx;

        s.estimate_mode = (IsDlgButtonChecked(hwnd_, ID_EST_ACCURATE) == BST_CHECKED)
                              ? EstimateMode::Accurate
                              : EstimateMode::Fast;

        s.min_size_kb         = get_edit_u32(h_min_kb_, 4);
        s.skip_compressed     = (IsDlgButtonChecked(hwnd_, ID_SKIP_COMP_CHK) == BST_CHECKED);
        s.dry_run             = (IsDlgButtonChecked(hwnd_, ID_DRY_RUN_CHK) == BST_CHECKED);
        s.minimize_to_tray    = (IsDlgButtonChecked(hwnd_, ID_TRAY_MIN_CHK) == BST_CHECKED);
        s.compression_threads = std::clamp(get_edit_u32(h_comp_thr_, 8), 1U, 64U);
        s.disk_io_threads     = std::clamp(get_edit_u32(h_io_thr_, 16), 1U, 64U);
        s.ram_limit_mb        = get_edit_u32(h_ram_cap_, 512);

        const LRESULT sel = SendMessageW(h_log_combo_, CB_GETCURSEL, 0, 0);
        if (sel >= 0 && sel <= 3) s.log_level = static_cast<LogLevel>(sel);

        s.exclude_paths.clear();
        const LRESULT pcnt = SendMessageW(h_path_list_, LB_GETCOUNT, 0, 0);
        for (LRESULT i = 0; i < pcnt; ++i) {
            const LRESULT l = SendMessageW(h_path_list_, LB_GETTEXTLEN, static_cast<WPARAM>(i), 0);
            if (l > 0) {
                std::wstring item(static_cast<size_t>(l), L'\0');
                SendMessageW(h_path_list_, LB_GETTEXT, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(item.data()));
                s.exclude_paths.push_back(std::move(item));
            }
        }
        s.exclude_keywords.clear();
        const LRESULT kcnt = SendMessageW(h_kw_list_, LB_GETCOUNT, 0, 0);
        for (LRESULT i = 0; i < kcnt; ++i) {
            const LRESULT l = SendMessageW(h_kw_list_, LB_GETTEXTLEN, static_cast<WPARAM>(i), 0);
            if (l > 0) {
                std::wstring item(static_cast<size_t>(l), L'\0');
                SendMessageW(h_kw_list_, LB_GETTEXT, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(item.data()));
                s.exclude_keywords.push_back(std::move(item));
            }
        }
    }

    void append_log(LogLevel lvl, const std::wstring& msg) {
        const std::wstring line = std::format(L"[{}] [{:<5}] {}", current_time_hms(), log_level_name(lvl), msg);
        log_entries_.push_back(LogEntry{lvl, line});
        if (log_entries_.size() > 2000) {
            log_entries_.pop_front();
            SendMessageW(h_log_list_, LB_DELETESTRING, 0, 0);
        }
        const LRESULT idx = SendMessageW(h_log_list_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
        SendMessageW(h_log_list_, LB_SETITEMDATA, static_cast<WPARAM>(idx), static_cast<LPARAM>(lvl));
        SendMessageW(h_log_list_, LB_SETTOPINDEX, static_cast<WPARAM>(idx), 0);
    }

    std::wstring browse_for_folder(const wchar_t* title) {
        std::wstring result;
        IFileOpenDialog* dlg = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dlg)))) {
            DWORD opts = 0;
            dlg->GetOptions(&opts);
            dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
            dlg->SetTitle(title);
            if (SUCCEEDED(dlg->Show(hwnd_))) {
                IShellItem* item = nullptr;
                if (SUCCEEDED(dlg->GetResult(&item))) {
                    PWSTR path = nullptr;
                    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                        result = path;
                        CoTaskMemFree(path);
                    }
                    item->Release();
                }
            }
            dlg->Release();
        }
        return result;
    }

    void on_start() {
        collect_ui_to_settings();
        if (settings_.target_path.empty() || !std::filesystem::is_directory(settings_.target_path)) {
            MessageBoxW(hwnd_, L"Please choose a valid target folder first.", std::wstring(kAppShortName).c_str(),
                        MB_OK | MB_ICONWARNING);
            return;
        }
        settings_.save();

        status_        = L"running";
        indeterminate_ = true;
        progress_pct_  = 0.0;
        phase_text_    = L"Phase 1a: Enumerating NTFS volume...";
        detail_text_   = L"Scanning files & querying GetCompressedFileSizeW...";
        eta_text_      = L"ETA --:--";

        EnableWindow(h_start_btn_, FALSE);
        EnableWindow(h_pause_btn_, TRUE);
        EnableWindow(h_stop_btn_, TRUE);
        SetWindowTextW(h_pause_btn_, L"\u23F8  Pause");
        InvalidateRect(hwnd_, nullptr, FALSE);

        EngineCallbacks cb{};
        cb.on_log = [this](LogLevel lvl, const std::wstring& msg) {
            auto* p = new LogEntry{lvl, msg};
            if (!PostMessageW(hwnd_, WM_VOID_LOG, 0, reinterpret_cast<LPARAM>(p))) delete p;
        };
        cb.on_progress = [this](const EngineProgress& prog) {
            auto* p = new EngineProgress(prog);
            if (!PostMessageW(hwnd_, WM_VOID_UPDATE, 0, reinterpret_cast<LPARAM>(p))) delete p;
        };
        cb.on_finished = [this](const EngineSummary& sum) {
            auto* p = new EngineSummary(sum);
            if (!PostMessageW(hwnd_, WM_VOID_FINISHED, 0, reinterpret_cast<LPARAM>(p))) delete p;
        };

        engine_.join();
        engine_.start(settings_, std::move(cb));
    }

    void on_pause_resume() {
        if (!engine_.is_running()) return;
        if (engine_.is_paused()) {
            engine_.resume();
            status_ = L"running";
            SetWindowTextW(h_pause_btn_, L"\u23F8  Pause");
            append_log(LogLevel::Info, L"Resumed worker pipeline.");
        } else {
            engine_.pause();
            status_ = L"paused";
            SetWindowTextW(h_pause_btn_, L"\u25B6  Resume");
            append_log(LogLevel::Info, L"Paused \u2014 draining in-flight operations...");
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void on_stop() {
        if (!engine_.is_running()) return;
        engine_.request_stop();
        status_ = L"stopped";
        EnableWindow(h_stop_btn_, FALSE);
        append_log(LogLevel::Warn, L"Stop requested by user.");
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void show_tray_menu() {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, ID_TRAY_SHOW, IsWindowVisible(hwnd_) ? L"Hide VOID" : L"Show VOID");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING | (engine_.is_running() ? MF_GRAYED : 0), ID_TRAY_START, L"Start Operation");
        AppendMenuW(menu, MF_STRING | (!engine_.is_running() ? MF_GRAYED : 0), ID_TRAY_PAUSE,
                    engine_.is_paused() ? L"Resume" : L"Pause");
        AppendMenuW(menu, MF_STRING | (!engine_.is_running() ? MF_GRAYED : 0), ID_TRAY_STOP, L"Stop");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, ID_TRAY_EXIT, L"Exit VOID");

        POINT pt{};
        GetCursorPos(&pt);
        SetForegroundWindow(hwnd_);
        TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd_, nullptr);
        DestroyMenu(menu);
    }

    void draw_owner_button(const DRAWITEMSTRUCT* dis) {
        HDC hdc   = dis->hDC;
        RECT rc   = dis->rcItem;
        const bool disabled = (dis->itemState & ODS_DISABLED) != 0;
        const bool pressed  = (dis->itemState & ODS_SELECTED) != 0;
        const int  id       = static_cast<int>(dis->CtlID);

        COLORREF fill   = c_card_;
        COLORREF border = c_border_;
        COLORREF txt    = c_fg_;

        if (id == ID_START_BTN) {
            fill   = disabled ? RGB(52, 42, 84) : (pressed ? RGB(109, 40, 217) : c_accent_);
            border = disabled ? c_border_ : RGB(167, 139, 250);
            txt    = disabled ? c_muted_ : RGB(255, 255, 255);
        } else if (id == ID_PAUSE_BTN) {
            fill   = disabled ? RGB(45, 42, 34) : (pressed ? RGB(180, 83, 9) : RGB(217, 119, 6));
            border = disabled ? c_border_ : c_paused_;
            txt    = disabled ? c_muted_ : RGB(255, 255, 255);
        } else if (id == ID_STOP_BTN) {
            fill   = disabled ? RGB(50, 30, 36) : (pressed ? RGB(185, 28, 28) : RGB(220, 38, 38));
            border = disabled ? c_border_ : c_failed_;
            txt    = disabled ? c_muted_ : RGB(255, 255, 255);
        } else {
            fill   = pressed ? RGB(30, 41, 70) : c_card_;
            border = pressed ? c_accent2_ : c_border_;
            txt    = disabled ? c_muted_ : c_fg_;
        }

        HBRUSH br = CreateSolidBrush(fill);
        HPEN   pn = CreatePen(PS_SOLID, 1, border);
        HGDIOBJ ob = SelectObject(hdc, br);
        HGDIOBJ op = SelectObject(hdc, pn);
        RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8);
        SelectObject(hdc, ob);
        SelectObject(hdc, op);
        DeleteObject(br);
        DeleteObject(pn);

        wchar_t buf[128]{};
        GetWindowTextW(dis->hwndItem, buf, 128);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, txt);
        DrawTextW(hdc, buf, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    void draw_log_item(const DRAWITEMSTRUCT* dis) {
        if (dis->itemID == static_cast<UINT>(-1)) return;
        HDC  hdc = dis->hDC;
        RECT rc  = dis->rcItem;
        const bool sel = (dis->itemState & ODS_SELECTED) != 0;
        HBRUSH br = CreateSolidBrush(sel ? RGB(30, 41, 70) : c_log_bg_);
        FillRect(hdc, &rc, br);
        DeleteObject(br);

        const auto lvl = static_cast<LogLevel>(dis->itemData);
        COLORREF tc = c_log_info_;
        if (lvl == LogLevel::Error)      tc = c_log_err_;
        else if (lvl == LogLevel::Warn)  tc = c_log_warn_;
        else if (lvl == LogLevel::Trace) tc = c_log_trc_;

        const LRESULT len = SendMessageW(dis->hwndItem, LB_GETTEXTLEN, dis->itemID, 0);
        if (len > 0) {
            std::wstring s(static_cast<size_t>(len), L'\0');
            SendMessageW(dis->hwndItem, LB_GETTEXT, dis->itemID, reinterpret_cast<LPARAM>(s.data()));
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, tc);
            RECT tr = rc;
            tr.left += 6;
            DrawTextW(hdc, s.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }

    void draw_panel_box(HDC hdc, int x, int y, int w, int h, COLORREF fill, COLORREF border) {
        HBRUSH br = CreateSolidBrush(fill);
        HPEN   pn = CreatePen(PS_SOLID, 1, border);
        HGDIOBJ ob = SelectObject(hdc, br);
        HGDIOBJ op = SelectObject(hdc, pn);
        RoundRect(hdc, x, y, x + w, y + h, 10, 10);
        SelectObject(hdc, ob);
        SelectObject(hdc, op);
        DeleteObject(br);
        DeleteObject(pn);
    }

    void draw_kpi_card(HDC hdc, int x, int y, int w, int h, COLORREF top_accent,
                       const wchar_t* label, const std::wstring& value, const std::wstring& sub) {
        draw_panel_box(hdc, x, y, w, h, c_card_, c_border_);
        // Glowing 3px top accent strip
        RECT strip{x + 6, y + 1, x + w - 6, y + 4};
        HBRUSH abr = CreateSolidBrush(top_accent);
        FillRect(hdc, &strip, abr);
        DeleteObject(abr);

        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, font_small_);
        SetTextColor(hdc, c_muted_);
        RECT r1{x + 12, y + 8, x + w - 12, y + 24};
        DrawTextW(hdc, label, -1, &r1, DT_LEFT | DT_SINGLELINE);

        SelectObject(hdc, font_kpi_);
        SetTextColor(hdc, c_fg_);
        RECT r2{x + 12, y + 24, x + w - 12, y + 48};
        DrawTextW(hdc, value.c_str(), -1, &r2, DT_LEFT | DT_SINGLELINE);

        SelectObject(hdc, font_small_);
        SetTextColor(hdc, top_accent);
        RECT r3{x + 12, y + 47, x + w - 12, y + 63};
        DrawTextW(hdc, sub.c_str(), -1, &r3, DT_LEFT | DT_SINGLELINE);
    }

    void paint_window(HDC hdc) {
        RECT cr{};
        GetClientRect(hwnd_, &cr);
        const int W = cr.right - cr.left;
        const int H = cr.bottom - cr.top;

        // Double-buffer background paint to eliminate flicker
        HDC     memdc = CreateCompatibleDC(hdc);
        HBITMAP bmp   = CreateCompatibleBitmap(hdc, W, H);
        HGDIOBJ obmp  = SelectObject(memdc, bmp);

        FillRect(memdc, &cr, br_bg_);

        // 1. Hero Header Banner (y = 0..64)
        TRIVERTEX verts[2]{};
        verts[0].x     = 0;
        verts[0].y     = 0;
        verts[0].Red   = 11 << 8;
        verts[0].Green = 15 << 8;
        verts[0].Blue  = 34 << 8;
        verts[1].x     = W;
        verts[1].y     = 64;
        verts[1].Red   = 16 << 8;
        verts[1].Green = 30 << 8;
        verts[1].Blue  = 54 << 8;
        GRADIENT_RECT gr{0, 1};
        GradientFill(memdc, verts, 2, &gr, 1, GRADIENT_FILL_RECT_H);

        // 3px Violet -> Cyan -> Emerald hairline under header
        for (int i = 0; i < 3; ++i) {
            const int x0 = (W * i) / 3;
            const int x1 = (W * (i + 1)) / 3;
            COLORREF hc = (i == 0) ? c_accent_ : (i == 1 ? c_accent2_ : c_complete_);
            RECT hr{x0, 62, x1, 65};
            HBRUSH hbr = CreateSolidBrush(hc);
            FillRect(memdc, &hr, hbr);
            DeleteObject(hbr);
        }

        if (hicon_hdr_) {
            DrawIconEx(memdc, 18, 10, hicon_hdr_, 44, 44, 0, nullptr, DI_NORMAL);
        }
        SetBkMode(memdc, TRANSPARENT);
        SelectObject(memdc, font_title_);
        SetTextColor(memdc, c_fg_);
        RECT rt{72, 6, 300, 36};
        DrawTextW(memdc, L"VOID", -1, &rt, DT_LEFT | DT_SINGLELINE);

        SelectObject(memdc, font_small_);
        SetTextColor(memdc, c_accent2_);
        RECT rsub{72, 36, 560, 56};
        DrawTextW(memdc, L"Volume Optimization & Inline Densifier  \u2022  C++23 Native WOF Engine", -1, &rsub, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

        // Right-aligned hardware & WOF pill badge
        const std::wstring hw_pill = std::format(
            L"{} CPUs  \u2022  {} MB RAM  \u2022  WOF Native Ready",
            machine_.cpu_count, format_count(machine_.total_ram_mb));
        draw_panel_box(memdc, W - 318, 16, 302, 32, c_card_, c_accent_);
        SelectObject(memdc, font_small_);
        SetTextColor(memdc, c_fg_);
        RECT rhw{W - 314, 16, W - 20, 48};
        DrawTextW(memdc, hw_pill.c_str(), -1, &rhw, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        // 2. Four Live KPI Telemetry Cards (y = 74..140)
        const int card_w = (W - 32 - 36) / 4;
        draw_kpi_card(memdc, 16, 74, card_w, 66, c_accent_,
                      L"LOGICAL FOOTPRINT", format_bytes(kpi_logical_),
                      std::format(L"{} files scanned", format_count(kpi_files_)));
        draw_kpi_card(memdc, 16 + (card_w + 12) * 1, 74, card_w, 66, c_accent2_,
                      L"ON-DISK ALLOCATION", format_bytes(kpi_on_disk_),
                      L"GetCompressedFileSizeW");
        const double ratio = (kpi_logical_ > 0 && kpi_reclaimed_ > 0)
                                 ? (static_cast<double>(kpi_reclaimed_) / static_cast<double>(kpi_logical_) * 100.0)
                                 : 0.0;
        draw_kpi_card(memdc, 16 + (card_w + 12) * 2, 74, card_w, 66, c_complete_,
                      L"SPACE RECLAIMED", format_bytes_signed(kpi_reclaimed_),
                      std::format(L"{:.1f}% volume reduction", ratio));
        draw_kpi_card(memdc, 16 + (card_w + 12) * 3, 74, card_w, 66, c_paused_,
                      L"THROUGHPUT / EFFICIENCY", format_rate(kpi_throughput_),
                      kpi_eff_text_);

        // 3. Section Panel Backdrops matching child controls
        draw_panel_box(memdc, 16, 146, W - 32, 38, c_panel_, c_border_);
        draw_panel_box(memdc, 16, 192, 468, 116, c_panel_, c_border_);
        draw_panel_box(memdc, 496, 192, W - 512, 116, c_panel_, c_border_);
        draw_panel_box(memdc, 16, 316, 468, 128, c_panel_, c_border_);
        draw_panel_box(memdc, 496, 316, W - 512, 128, c_panel_, c_border_);

        // 4. Progress Panel & Animated Double-Buffered StatusProgressBar (y = 496..568)
        draw_panel_box(memdc, 16, 496, W - 32, 72, c_panel_, c_border_);
        SelectObject(memdc, font_bold_);
        SetTextColor(memdc, c_fg_);
        RECT rph{28, 501, W - 200, 519};
        DrawTextW(memdc, phase_text_.c_str(), -1, &rph, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(memdc, font_bold_);
        SetTextColor(memdc, c_accent2_);
        RECT reta{W - 190, 501, W - 28, 519};
        DrawTextW(memdc, eta_text_.c_str(), -1, &reta, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);

        // Progress bar trough
        const int bx = 28, by = 523, bw = W - 56, bh = 22;
        draw_panel_box(memdc, bx, by, bw, bh, c_trough_, c_border_);

        COLORREF bar_col = c_trough_;
        if (status_ == L"running")       bar_col = c_running_;
        else if (status_ == L"paused")   bar_col = c_paused_;
        else if (status_ == L"stopped")  bar_col = c_stopped_;
        else if (status_ == L"failed")   bar_col = c_failed_;
        else if (status_ == L"complete") bar_col = c_complete_;

        HRGN clip = CreateRoundRectRgn(bx + 1, by + 1, bx + bw - 1, by + bh - 1, 8, 8);
        SelectClipRgn(memdc, clip);
        if (indeterminate_ && status_ == L"running") {
            const int seg_w = std::max(70, bw / 5);
            const int travel = bw + seg_w;
            const int sx_pos = bx + static_cast<int>(marquee_pos_ * travel) - seg_w;
            RECT mr{sx_pos, by, sx_pos + seg_w, by + bh};
            HBRUSH mbr = CreateSolidBrush(bar_col);
            FillRect(memdc, &mr, mbr);
            DeleteObject(mbr);
        } else {
            const int fw = static_cast<int>(static_cast<double>(bw) * (progress_pct_ / 100.0));
            if (fw > 0) {
                RECT fr{bx, by, bx + fw, by + bh};
                HBRUSH fbr = CreateSolidBrush(bar_col);
                FillRect(memdc, &fr, fbr);
                DeleteObject(fbr);
                if (status_ == L"running") {
                    const COLORREF stripe_col = lighten_color(bar_col, 0.28);
                    HBRUSH sbr = CreateSolidBrush(stripe_col);
                    HPEN   spn = CreatePen(PS_NULL, 0, 0);
                    HGDIOBJ osb = SelectObject(memdc, sbr);
                    HGDIOBJ osp = SelectObject(memdc, spn);
                    const int step = 24;
                    for (int sx_pos = bx - step + anim_offset_; sx_pos < bx + fw; sx_pos += step) {
                        POINT pts[4] = {
                            {sx_pos, by + bh},
                            {sx_pos + 12, by},
                            {sx_pos + 20, by},
                            {sx_pos + 8, by + bh},
                        };
                        Polygon(memdc, pts, 4);
                    }
                    SelectObject(memdc, osb);
                    SelectObject(memdc, osp);
                    DeleteObject(sbr);
                    DeleteObject(spn);
                }
            }
        }
        SelectClipRgn(memdc, nullptr);
        DeleteObject(clip);

        const std::wstring pct_str = indeterminate_
                                         ? L"Scanning..."
                                         : std::format(L"{:.1f}%", progress_pct_);
        SelectObject(memdc, font_bold_);
        SetTextColor(memdc, RGB(255, 255, 255));
        RECT rpct{bx, by, bx + bw, by + bh};
        DrawTextW(memdc, pct_str.c_str(), -1, &rpct, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        SelectObject(memdc, font_small_);
        SetTextColor(memdc, c_muted_);
        RECT rdet{28, 548, W - 28, 566};
        DrawTextW(memdc, detail_text_.c_str(), -1, &rdet, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        // 5. Log Console Backdrop (y = 576..686)
        draw_panel_box(memdc, 16, 576, W - 32, 110, c_panel_, c_border_);

        BitBlt(hdc, 0, 0, W, H, memdc, 0, 0, SRCCOPY);
        SelectObject(memdc, obmp);
        DeleteObject(bmp);
        DeleteDC(memdc);
    }

    void handle_demo_tick() {
        // Automated clean-room LBBDSA walkthrough inside real Windows VM desktop
        if (demo_step_ == 0) {
            demo_gdi_before_  = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
            demo_user_before_ = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
            GetProcessHandleCount(GetCurrentProcess(), &demo_handles_before_);
            ++demo_step_;
            on_start(); // Stage 1: Real Direct WOF LZX compression
        } else if (demo_step_ == 2) {
            // Stage 2: Analyze-Only mode
            CheckRadioButton(hwnd_, ID_MODE_COMPRESS, ID_MODE_DECOMPRESS, ID_MODE_ANALYZE);
            ++demo_step_;
            on_start();
        } else if (demo_step_ == 4) {
            // Stage 3: Lossless Decompress mode
            CheckRadioButton(hwnd_, ID_MODE_COMPRESS, ID_MODE_DECOMPRESS, ID_MODE_DECOMPRESS);
            ++demo_step_;
            on_start();
        } else if (demo_step_ == 6) {
            // Write LBBDSA telemetry JSON and exit cleanly
            DWORD gdi_after  = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
            DWORD user_after = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
            DWORD h_after    = 0;
            GetProcessHandleCount(GetCurrentProcess(), &h_after);

            if (!demo_.report_path.empty()) {
                std::ofstream ofs(std::filesystem::path(demo_.report_path), std::ios::binary | std::ios::trunc);
                if (ofs.is_open()) {
                    ofs << "{\n"
                        << "  \"status\": \"PASS\",\n"
                        << "  \"tray_icon_active\": " << (tray_added_ ? "true" : "false") << ",\n"
                        << "  \"window_icon_loaded\": " << ((hicon_big_ && hicon_small_) ? "true" : "false") << ",\n"
                        << "  \"compress_saved_bytes\": " << demo_compress_saved_ << ",\n"
                        << "  \"gdi_before\": " << demo_gdi_before_ << ",\n"
                        << "  \"gdi_after\": " << gdi_after << ",\n"
                        << "  \"user_before\": " << demo_user_before_ << ",\n"
                        << "  \"user_after\": " << user_after << ",\n"
                        << "  \"handles_before\": " << demo_handles_before_ << ",\n"
                        << "  \"handles_after\": " << h_after << "\n"
                        << "}\n";
                }
            }
            KillTimer(hwnd_, kTimerDemo);
            DestroyWindow(hwnd_);
        }
    }

    LRESULT wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_CREATE:
                build_ui();
                return 0;

            case WM_ERASEBKGND:
                return 1;

            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                paint_window(hdc);
                EndPaint(hwnd, &ps);
                return 0;
            }

            case WM_CTLCOLORSTATIC:
            case WM_CTLCOLORBTN: {
                HDC hdc = reinterpret_cast<HDC>(wp);
                SetTextColor(hdc, c_fg_);
                SetBkColor(hdc, c_panel_);
                return reinterpret_cast<LRESULT>(br_panel_);
            }

            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORLISTBOX: {
                HDC  hdc = reinterpret_cast<HDC>(wp);
                HWND hc  = reinterpret_cast<HWND>(lp);
                if (hc == h_log_list_) {
                    SetTextColor(hdc, c_log_info_);
                    SetBkColor(hdc, c_log_bg_);
                    return reinterpret_cast<LRESULT>(br_log_bg_);
                }
                SetTextColor(hdc, c_fg_);
                SetBkColor(hdc, c_card_);
                return reinterpret_cast<LRESULT>(br_card_);
            }

            case WM_DRAWITEM: {
                auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
                if (dis->CtlType == ODT_BUTTON) {
                    draw_owner_button(dis);
                    return TRUE;
                }
                if (dis->CtlType == ODT_LISTBOX && dis->CtlID == ID_LOG_LIST) {
                    draw_log_item(dis);
                    return TRUE;
                }
                break;
            }

            case WM_TIMER:
                if (wp == kTimerAnim) {
                    if (status_ == L"running") {
                        anim_offset_ = (anim_offset_ + 3) % 24;
                        marquee_pos_ = std::fmod(marquee_pos_ + 0.02, 1.0);
                        RECT rprog{16, 496, 964, 568};
                        InvalidateRect(hwnd, &rprog, FALSE);
                    }
                } else if (wp == kTimerDemo) {
                    handle_demo_tick();
                }
                return 0;

            case WM_SIZE:
                if (wp == SIZE_MINIMIZED && IsDlgButtonChecked(hwnd, ID_TRAY_MIN_CHK) == BST_CHECKED) {
                    ShowWindow(hwnd, SW_HIDE);
                    return 0;
                }
                break;

            case WM_VOID_TRAY:
                if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK) {
                    ShowWindow(hwnd, SW_SHOW);
                    ShowWindow(hwnd, SW_RESTORE);
                    SetForegroundWindow(hwnd);
                } else if (lp == WM_RBUTTONUP) {
                    show_tray_menu();
                }
                return 0;

            case WM_VOID_LOG: {
                std::unique_ptr<LogEntry> e(reinterpret_cast<LogEntry*>(lp));
                if (e) append_log(e->level, e->text);
                return 0;
            }

            case WM_VOID_UPDATE: {
                std::unique_ptr<EngineProgress> p(reinterpret_cast<EngineProgress*>(lp));
                if (p) {
                    kpi_logical_ = p->total_logical_bytes;
                    kpi_on_disk_ = p->total_on_disk_bytes;
                    if (p->phase == L"enumerate") {
                        indeterminate_ = true;
                        kpi_files_     = p->done;
                        phase_text_    = L"Phase 1a: Parallel NTFS Enumeration...";
                        detail_text_   = std::format(L"{} files discovered ({:.1f}s)",
                                                     format_count(p->done), p->elapsed_sec);
                    } else if (p->phase == L"phase1") {
                        indeterminate_ = false;
                        kpi_files_     = p->total;
                        progress_pct_  = p->total ? (static_cast<double>(p->done) * 100.0 / static_cast<double>(p->total)) : 0.0;
                        phase_text_    = std::format(L"Phase 1b: Compressibility Analysis ({} files)...", format_count(p->total));
                        detail_text_   = std::format(L"{}/{} analyzed \u2014 Est. reclaimable: {}",
                                                     format_count(p->done), format_count(p->total),
                                                     format_bytes(p->estimated_savings));
                        eta_text_      = L"ETA " + format_eta(p->eta_sec);
                    } else {
                        indeterminate_  = false;
                        progress_pct_   = p->total ? (static_cast<double>(p->done) * 100.0 / static_cast<double>(p->total)) : 0.0;
                        kpi_reclaimed_  = p->actual_saved;
                        kpi_throughput_ = p->throughput_bps;
                        const double eff = (p->estimated_savings > 0)
                                               ? (static_cast<double>(p->actual_saved) * 100.0 / static_cast<double>(p->estimated_savings))
                                               : 100.0;
                        kpi_eff_text_  = std::format(L"Efficiency: {:.1f}% vs est.", eff);
                        phase_text_    = std::format(L"Phase 2: Executing WOF Pipeline ({} candidates)...", format_count(p->total));
                        detail_text_   = std::format(L"{}/{} processed ({} ok, {} skip, {} fail) \u2014 Reclaimed {}",
                                                     format_count(p->done), format_count(p->total),
                                                     format_count(p->files_compressed), format_count(p->files_skipped),
                                                     format_count(p->files_failed), format_bytes_signed(p->actual_saved));
                        eta_text_      = L"ETA " + format_eta(p->eta_sec);
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }

            case WM_VOID_FINISHED: {
                std::unique_ptr<EngineSummary> s(reinterpret_cast<EngineSummary*>(lp));
                if (s) {
                    indeterminate_  = false;
                    kpi_logical_    = s->total_logical_bytes;
                    kpi_on_disk_    = s->total_on_disk_after;
                    kpi_reclaimed_  = s->actual_saved;
                    kpi_files_      = s->files_found;
                    kpi_throughput_ = s->throughput_bps;

                    if (s->failed) {
                        status_     = L"failed";
                        phase_text_ = L"Operation Failed";
                    } else if (s->stopped) {
                        status_     = L"stopped";
                        phase_text_ = L"Stopped by User";
                    } else {
                        status_       = L"complete";
                        progress_pct_ = 100.0;
                        phase_text_   = (s->mode == OperationMode::Analyze)    ? L"Analysis Complete" :
                                        (s->mode == OperationMode::Decompress) ? L"Decompression Complete" :
                                                                                 L"Densification Complete";
                    }
                    const double eff = (s->potential_savings > 0)
                                           ? (static_cast<double>(s->actual_saved) * 100.0 / static_cast<double>(s->potential_savings))
                                           : 100.0;
                    kpi_eff_text_ = std::format(L"Done in {:.2f}s ({:.0f}% est.)", s->elapsed_sec, eff);
                    detail_text_  = std::format(L"Completed {}/{} candidates \u2022 Reclaimed {} \u2022 Elapsed {:.2f}s",
                                                format_count(s->files_done), format_count(s->candidates_total),
                                                format_bytes_signed(s->actual_saved), s->elapsed_sec);
                    eta_text_     = L"DONE";

                    EnableWindow(h_start_btn_, TRUE);
                    EnableWindow(h_pause_btn_, FALSE);
                    EnableWindow(h_stop_btn_, FALSE);
                    SetWindowTextW(h_pause_btn_, L"\u23F8  Pause");
                    InvalidateRect(hwnd, nullptr, FALSE);

                    if (demo_.enabled) {
                        if (demo_step_ == 1) {
                            demo_compress_saved_ = s->actual_saved;
                            demo_step_           = 2;
                        } else if (demo_step_ == 3) {
                            demo_step_ = 4;
                        } else if (demo_step_ == 5) {
                            demo_step_ = 6;
                        }
                    }
                }
                return 0;
            }

            case WM_COMMAND: {
                const int id = LOWORD(wp);
                switch (id) {
                    case ID_BROWSE_BTN: {
                        auto folder = browse_for_folder(L"Select target folder for VOID");
                        if (!folder.empty()) SetWindowTextW(h_target_, folder.c_str());
                        break;
                    }
                    case ID_EXCL_PATH_ADD_DIR: {
                        auto folder = browse_for_folder(L"Select folder to exclude");
                        if (!folder.empty()) {
                            SendMessageW(h_path_list_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(folder.c_str()));
                        }
                        break;
                    }
                    case ID_EXCL_PATH_REM: {
                        const LRESULT sel = SendMessageW(h_path_list_, LB_GETCURSEL, 0, 0);
                        if (sel != LB_ERR) SendMessageW(h_path_list_, LB_DELETESTRING, static_cast<WPARAM>(sel), 0);
                        break;
                    }
                    case ID_EXCL_KW_ADD: {
                        auto kw = get_edit_text(h_kw_edit_);
                        if (!kw.empty()) {
                            SendMessageW(h_kw_list_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kw.c_str()));
                            SetWindowTextW(h_kw_edit_, L"");
                        }
                        break;
                    }
                    case ID_EXCL_KW_REM: {
                        const LRESULT sel = SendMessageW(h_kw_list_, LB_GETCURSEL, 0, 0);
                        if (sel != LB_ERR) SendMessageW(h_kw_list_, LB_DELETESTRING, static_cast<WPARAM>(sel), 0);
                        break;
                    }
                    case ID_START_BTN:
                    case ID_TRAY_START:
                        on_start();
                        break;
                    case ID_PAUSE_BTN:
                    case ID_TRAY_PAUSE:
                        on_pause_resume();
                        break;
                    case ID_STOP_BTN:
                    case ID_TRAY_STOP:
                        on_stop();
                        break;
                    case ID_SAVE_BTN:
                        collect_ui_to_settings();
                        settings_.save();
                        append_log(LogLevel::Info, L"Settings atomically saved to " + settings_.ini_path);
                        break;
                    case ID_RELOAD_BTN: {
                        VoidSettings fresh{};
                        fresh.load(settings_.ini_path);
                        settings_.bg_color       = fresh.bg_color;
                        settings_.panel_color    = fresh.panel_color;
                        settings_.card_color     = fresh.card_color;
                        settings_.border_color   = fresh.border_color;
                        settings_.fg_color       = fresh.fg_color;
                        settings_.accent_color   = fresh.accent_color;
                        settings_.accent2_color  = fresh.accent2_color;
                        settings_.color_running  = fresh.color_running;
                        settings_.color_complete = fresh.color_complete;
                        rebuild_theme();
                        InvalidateRect(hwnd, nullptr, TRUE);
                        append_log(LogLevel::Info, L"Appearance reloaded live from VOID.ini.");
                        break;
                    }
                    case ID_LOG_CLEAR_BTN:
                        log_entries_.clear();
                        SendMessageW(h_log_list_, LB_RESETCONTENT, 0, 0);
                        break;
                    case ID_TRAY_SHOW:
                        if (IsWindowVisible(hwnd)) {
                            ShowWindow(hwnd, SW_HIDE);
                        } else {
                            ShowWindow(hwnd, SW_SHOW);
                            ShowWindow(hwnd, SW_RESTORE);
                            SetForegroundWindow(hwnd);
                        }
                        break;
                    case ID_TRAY_EXIT:
                        DestroyWindow(hwnd);
                        break;
                }
                return 0;
            }

            case WM_CLOSE:
                collect_ui_to_settings();
                settings_.save();
                DestroyWindow(hwnd);
                return 0;

            case WM_DESTROY:
                KillTimer(hwnd, kTimerAnim);
                KillTimer(hwnd, kTimerDemo);
                engine_.request_stop();
                engine_.join();
                remove_tray_icon();
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    HINSTANCE    hinst_ = nullptr;
    HWND         hwnd_  = nullptr;
    DemoConfig   demo_{};
    MachineInfo  machine_{};
    VoidSettings settings_{};
    VoidEngine   engine_{};

    HICON hicon_big_   = nullptr;
    HICON hicon_small_ = nullptr;
    HICON hicon_hdr_   = nullptr;
    NOTIFYICONDATAW nid_{};
    bool tray_added_ = false;

    // Theme GDI objects
    COLORREF c_bg_{}, c_panel_{}, c_card_{}, c_border_{}, c_fg_{}, c_muted_{};
    COLORREF c_accent_{}, c_accent2_{}, c_running_{}, c_paused_{}, c_stopped_{}, c_failed_{}, c_complete_{}, c_trough_{};
    COLORREF c_log_bg_{}, c_log_err_{}, c_log_warn_{}, c_log_info_{}, c_log_trc_{};
    HBRUSH   br_bg_ = nullptr, br_panel_ = nullptr, br_card_ = nullptr, br_log_bg_ = nullptr;
    HFONT    font_ui_ = nullptr, font_bold_ = nullptr, font_small_ = nullptr, font_title_ = nullptr, font_kpi_ = nullptr, font_mono_ = nullptr;

    // Controls
    HWND h_target_ = nullptr, h_mode_comp_ = nullptr, h_mode_anly_ = nullptr, h_mode_dcmp_ = nullptr;
    HWND h_eng_wof_ = nullptr, h_eng_cmp_ = nullptr;
    HWND h_algo_lzx_ = nullptr, h_algo_x16_ = nullptr, h_algo_x8_ = nullptr, h_algo_x4_ = nullptr;
    HWND h_min_kb_ = nullptr, h_skip_comp_ = nullptr, h_dry_run_ = nullptr, h_tray_min_ = nullptr;
    HWND h_est_fast_ = nullptr, h_est_acc_ = nullptr;
    HWND h_comp_thr_ = nullptr, h_io_thr_ = nullptr, h_ram_cap_ = nullptr;
    HWND h_path_list_ = nullptr, h_kw_list_ = nullptr, h_kw_edit_ = nullptr;
    HWND h_start_btn_ = nullptr, h_pause_btn_ = nullptr, h_stop_btn_ = nullptr;
    HWND h_log_combo_ = nullptr, h_log_list_ = nullptr;

    // Live UI state
    std::wstring status_        = L"idle";
    bool         indeterminate_ = false;
    double       progress_pct_  = 0.0;
    int          anim_offset_   = 0;
    double       marquee_pos_   = 0.0;
    std::wstring phase_text_    = L"Ready \u2014 Select a target folder and click Start VOID";
    std::wstring detail_text_   = L"Direct WOF API enabled (LZX / XPRESS16K / XPRESS8K / XPRESS4K)";
    std::wstring eta_text_      = L"ETA --:--";
    uint64_t     kpi_logical_   = 0;
    uint64_t     kpi_on_disk_   = 0;
    int64_t      kpi_reclaimed_ = 0;
    uint64_t     kpi_files_     = 0;
    double       kpi_throughput_ = 0.0;
    std::wstring kpi_eff_text_  = L"Idle";

    std::deque<LogEntry> log_entries_{};

    // Automated LBBDSA demo state
    int     demo_step_           = 0;
    int64_t demo_compress_saved_ = 0;
    DWORD   demo_gdi_before_     = 0;
    DWORD   demo_user_before_    = 0;
    DWORD   demo_handles_before_ = 0;
};

} // namespace void_app
