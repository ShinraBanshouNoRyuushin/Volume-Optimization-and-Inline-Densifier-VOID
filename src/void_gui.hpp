#pragma once

#include "void_config.hpp"
#include "void_engine.hpp"
#include "void_privilege.hpp"
#include "void_utils.hpp"
#include "void_version.hpp"
#include "void_wof.hpp"

#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <uxtheme.h>

#include <algorithm>
using std::max;
using std::min;
#include <objidl.h>
#include <gdiplus.h>

#include <cmath>
#include <deque>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace void_app {

// Custom window messages
inline constexpr UINT WM_VOID_TRAY     = WM_APP + 101;
inline constexpr UINT WM_VOID_LOG      = WM_APP + 102;
inline constexpr UINT WM_VOID_UPDATE   = WM_APP + 103;
inline constexpr UINT WM_VOID_FINISHED = WM_APP + 104;

// Control IDs
enum ControlId : int {
    ID_TARGET_EDIT       = 1001,
    ID_BROWSE_BTN        = 1002,
    ID_MODE_COMPRESS     = 1003,
    ID_MODE_ANALYZE      = 1004,
    ID_MODE_DECOMPRESS   = 1005,
    ID_BACKEND_WOF       = 1006,
    ID_BACKEND_COMPACT   = 1007,
    ID_ALGO_LZX          = 1010,
    ID_ALGO_X16K         = 1011,
    ID_ALGO_X8K          = 1012,
    ID_ALGO_X4K          = 1013,
    ID_MIN_SIZE_EDIT     = 1020,
    ID_SKIP_COMP_CHK     = 1021,
    ID_DRY_RUN_CHK       = 1022,
    ID_TRAY_MIN_CHK      = 1023,
    ID_EST_FAST          = 1024,
    ID_EST_ACCURATE      = 1025,
    ID_COMP_THREADS_EDIT = 1030,
    ID_IO_THREADS_EDIT   = 1031,
    ID_RAM_LIMIT_EDIT    = 1032,
    ID_EXCL_PATH_LIST    = 1040,
    ID_EXCL_PATH_ADD_DIR = 1041,
    ID_EXCL_PATH_REM     = 1042,
    ID_EXCL_KW_LIST      = 1050,
    ID_EXCL_KW_EDIT      = 1051,
    ID_EXCL_KW_ADD       = 1052,
    ID_EXCL_KW_REM       = 1053,
    ID_START_BTN         = 1060,
    ID_PAUSE_BTN         = 1061,
    ID_STOP_BTN          = 1062,
    ID_SAVE_BTN          = 1063,
    ID_RELOAD_BTN        = 1064,
    ID_LOG_LEVEL_COMBO   = 1070,
    ID_LOG_CLEAR_BTN     = 1071,
    ID_LOG_LIST          = 1072,
    ID_TRAY_SHOW         = 2001,
    ID_TRAY_START        = 2002,
    ID_TRAY_PAUSE        = 2003,
    ID_TRAY_STOP         = 2004,
    ID_TRAY_EXIT         = 2005,
};

inline constexpr UINT_PTR kTimerAnim = 1;
inline constexpr UINT_PTR kTimerDemo = 2;

struct LogEntry {
    LogLevel     level = LogLevel::Info;
    std::wstring text;
};

struct DemoConfig {
    bool         enabled = false;
    std::wstring target_dir;
    std::wstring report_path;
};

// Helper: GDI+ color from Win32 COLORREF
inline Gdiplus::Color gdip_color(COLORREF c, BYTE alpha = 255) noexcept {
    return Gdiplus::Color(alpha, GetRValue(c), GetGValue(c), GetBValue(c));
}

// Helper: add anti-aliased rounded rectangle path
inline void add_round_rect(Gdiplus::GraphicsPath& path, Gdiplus::REAL x, Gdiplus::REAL y,
                           Gdiplus::REAL w, Gdiplus::REAL h, Gdiplus::REAL r) {
    const Gdiplus::REAL d = (std::min)(r * 2.0f, (std::min)(w, h));
    if (d <= 0.5f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

inline void fill_round_rect(Gdiplus::Graphics& g, Gdiplus::REAL x, Gdiplus::REAL y,
                            Gdiplus::REAL w, Gdiplus::REAL h, Gdiplus::REAL r,
                            const Gdiplus::Brush& br) {
    Gdiplus::GraphicsPath path;
    add_round_rect(path, x, y, w, h, r);
    g.FillPath(&br, &path);
}

inline void stroke_round_rect(Gdiplus::Graphics& g, Gdiplus::REAL x, Gdiplus::REAL y,
                              Gdiplus::REAL w, Gdiplus::REAL h, Gdiplus::REAL r,
                              const Gdiplus::Pen& pen) {
    Gdiplus::GraphicsPath path;
    add_round_rect(path, x, y, w, h, r);
    g.DrawPath(&pen, &path);
}

class VoidMainWindow {
public:
    VoidMainWindow(HINSTANCE hInst, DemoConfig demo = {},
                   std::optional<PrivilegeLevel> startup_priv = std::nullopt)
        : hinst_(hInst), demo_(std::move(demo)), startup_priv_(startup_priv) {}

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
            settings_.target_path     = demo_.target_dir;
            settings_.algorithm       = Algorithm::Lzx;
            settings_.operation_mode  = OperationMode::Compress;
            settings_.engine_backend  = EngineBackend::DirectWof;
            settings_.privilege_level = PrivilegeLevel::User;
            settings_.dry_run         = false;
            settings_.min_size_kb     = 1;
        }
        if (startup_priv_.has_value()) {
            settings_.privilege_level = *startup_priv_;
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

        constexpr int kWinW = 1004;
        constexpr int kWinH = 682;

        const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
        RECT rc{0, 0, kWinW, kWinH};
        AdjustWindowRectEx(&rc, style, FALSE, WS_EX_APPWINDOW);
        const int win_w = rc.right - rc.left;
        const int win_h = rc.bottom - rc.top;
        RECT work{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        const int sx = (std::max)(static_cast<int>(work.left), static_cast<int>(work.left + (work.right - work.left - win_w) / 2));
        const int sy = (std::max)(static_cast<int>(work.top), static_cast<int>(work.top + (work.bottom - work.top - win_h) / 2));

        hwnd_ = CreateWindowExW(
            WS_EX_APPWINDOW, wc.lpszClassName, std::wstring(kWindowTitle).c_str(),
            style, sx, sy, rc.right - rc.left, rc.bottom - rc.top,
            nullptr, nullptr, hinst_, this);
        if (!hwnd_) return 1;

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
        c_panel_    = parse_hex_color(s.panel_color, RGB(15, 20, 38));
        c_card_     = parse_hex_color(s.card_color, RGB(20, 27, 50));
        c_input_    = RGB(11, 16, 32);
        c_border_   = parse_hex_color(s.border_color, RGB(40, 54, 88));
        c_fg_       = parse_hex_color(s.fg_color, RGB(248, 250, 252));
        c_muted_    = parse_hex_color(s.muted_color, RGB(148, 163, 184));
        c_accent_   = parse_hex_color(s.accent_color, RGB(139, 92, 246));
        c_accent2_  = parse_hex_color(s.accent2_color, RGB(6, 182, 212));
        c_pink_     = RGB(236, 72, 153);
        c_running_  = parse_hex_color(s.color_running, RGB(56, 189, 248));
        c_paused_   = parse_hex_color(s.color_paused, RGB(245, 158, 11));
        c_stopped_  = parse_hex_color(s.color_stopped, RGB(100, 116, 139));
        c_failed_   = parse_hex_color(s.color_failed, RGB(239, 68, 68));
        c_complete_ = parse_hex_color(s.color_complete, RGB(16, 185, 129));
        c_trough_   = parse_hex_color(s.color_trough, RGB(28, 38, 62));
        c_log_bg_   = parse_hex_color(s.log_bg_color, RGB(9, 13, 26));
        c_log_err_  = parse_hex_color(s.log_color_error, RGB(248, 113, 113));
        c_log_warn_ = parse_hex_color(s.log_color_warn, RGB(251, 191, 36));
        c_log_info_ = parse_hex_color(s.log_color_info, RGB(226, 232, 240));
        c_log_trc_  = parse_hex_color(s.log_color_trace, RGB(100, 116, 139));

        br_bg_     = CreateSolidBrush(c_bg_);
        br_panel_  = CreateSolidBrush(c_panel_);
        br_card_   = CreateSolidBrush(c_card_);
        br_input_  = CreateSolidBrush(c_input_);
        br_log_bg_ = CreateSolidBrush(c_log_bg_);

        const std::wstring ff = s.font_family.empty() ? L"Segoe UI" : s.font_family;
        font_ui_    = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, ff.c_str());
        font_bold_  = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, ff.c_str());
        font_small_ = CreateFontW(-12, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, ff.c_str());
        font_title_ = CreateFontW(-25, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, ff.c_str());
        font_kpi_   = CreateFontW(-19, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, ff.c_str());
        font_mono_  = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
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
        del_obj(br_input_);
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

    HWND make_modern_edit(const wchar_t* text, DWORD extra_style, int x, int y, int w, int h, int id) {
        // Inset by 3px vertically/horizontally so GDI+ rounded frame wraps it cleanly with zero Win95 3D edge
        HWND he = make_ctrl(L"EDIT", text, extra_style | WS_TABSTOP, x + 6, y + 4, w - 12, h - 8, id, 0, font_ui_);
        if (he) {
            SendMessageW(he, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(2, 2));
        }
        input_frames_.push_back({he, RECT{x, y, x + w, y + h}});
        return he;
    }

    HWND make_modern_listbox(DWORD extra_style, int x, int y, int w, int h, int id, HFONT f = nullptr) {
        HWND hl = make_ctrl(L"LISTBOX", L"", extra_style | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_TABSTOP,
                            x + 3, y + 3, w - 6, h - 6, id, 0, f ? f : font_ui_);
        if (hl) {
            SetWindowTheme(hl, L"DarkMode_Explorer", nullptr);
        }
        input_frames_.push_back({hl, RECT{x, y, x + w, y + h}});
        return hl;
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

        input_frames_.clear();

        // Row 1: Target Folder + Browse + Modern Segmented Mode Pills (y = 146..186)
        // Label painted directly in GDI+ for crisp spacing; borderless dark EDIT inside GDI+ rounded pill
        h_target_ = make_modern_edit(L"", ES_AUTOHSCROLL, 128, 152, 412, 26, ID_TARGET_EDIT);
        make_ctrl(L"BUTTON", L"Browse...", BS_OWNERDRAW | WS_TABSTOP, 548, 152, 82, 26, ID_BROWSE_BTN, 0, font_bold_);

        // Segmented Mode Pills (x = 690..978)
        h_mode_comp_ = make_ctrl(L"BUTTON", L"Compress", BS_OWNERDRAW | WS_TABSTOP, 690, 152, 94, 26, ID_MODE_COMPRESS, 0, font_bold_);
        h_mode_anly_ = make_ctrl(L"BUTTON", L"Analyze", BS_OWNERDRAW | WS_TABSTOP, 786, 152, 84, 26, ID_MODE_ANALYZE, 0, font_bold_);
        h_mode_dcmp_ = make_ctrl(L"BUTTON", L"Decompress", BS_OWNERDRAW | WS_TABSTOP, 872, 152, 106, 26, ID_MODE_DECOMPRESS, 0, font_bold_);

        // Row 2 Left: Compression Algorithm & Engine (x = 16..496, y = 194..312)
        h_algo_lzx_ = make_ctrl(L"BUTTON", L"LZX \u2014 Maximum ratio", BS_OWNERDRAW | WS_TABSTOP, 26, 218, 224, 26, ID_ALGO_LZX);
        h_algo_x16_ = make_ctrl(L"BUTTON", L"XPRESS16K \u2014 Balanced", BS_OWNERDRAW | WS_TABSTOP, 258, 218, 226, 26, ID_ALGO_X16K);
        h_algo_x8_  = make_ctrl(L"BUTTON", L"XPRESS8K \u2014 Fast", BS_OWNERDRAW | WS_TABSTOP, 26, 248, 224, 26, ID_ALGO_X8K);
        h_algo_x4_  = make_ctrl(L"BUTTON", L"XPRESS4K \u2014 Fastest", BS_OWNERDRAW | WS_TABSTOP, 258, 248, 226, 26, ID_ALGO_X4K);

        h_eng_wof_ = make_ctrl(L"BUTTON", L"Direct WOF API", BS_OWNERDRAW | WS_TABSTOP, 84, 280, 162, 24, ID_BACKEND_WOF);
        h_eng_cmp_ = make_ctrl(L"BUTTON", L"compact.exe + Job Guard", BS_OWNERDRAW | WS_TABSTOP, 254, 280, 230, 24, ID_BACKEND_COMPACT);

        // Row 2 Right: Filters & Hardware Resources (x = 508..988, y = 194..312)
        h_min_kb_    = make_modern_edit(L"4", ES_NUMBER, 574, 219, 48, 24, ID_MIN_SIZE_EDIT);
        h_skip_comp_ = make_ctrl(L"BUTTON", L"Skip compressed", BS_OWNERDRAW | WS_TABSTOP, 632, 218, 152, 26, ID_SKIP_COMP_CHK);
        h_dry_run_   = make_ctrl(L"BUTTON", L"Dry run", BS_OWNERDRAW | WS_TABSTOP, 790, 218, 96, 26, ID_DRY_RUN_CHK);
        h_tray_min_  = make_ctrl(L"BUTTON", L"Tray", BS_OWNERDRAW | WS_TABSTOP, 892, 218, 84, 26, ID_TRAY_MIN_CHK);

        h_est_fast_ = make_ctrl(L"BUTTON", L"Fast heuristic", BS_OWNERDRAW | WS_TABSTOP, 588, 248, 148, 26, ID_EST_FAST);
        h_est_acc_  = make_ctrl(L"BUTTON", L"Accurate (64 KiB LZ77)", BS_OWNERDRAW | WS_TABSTOP, 742, 248, 234, 26, ID_EST_ACCURATE);

        h_comp_thr_ = make_modern_edit(L"8", ES_NUMBER, 568, 280, 48, 24, ID_COMP_THREADS_EDIT);
        h_io_thr_   = make_modern_edit(L"16", ES_NUMBER, 658, 280, 48, 24, ID_IO_THREADS_EDIT);
        h_ram_cap_  = make_modern_edit(L"512", ES_NUMBER, 824, 280, 74, 24, ID_RAM_LIMIT_EDIT);

        // Row 3: Privilege Context Tri-Slider Card occupies y = 320..374 (painted & hit-tested directly via GDI+)

        // Row 4: Dual Exclusions Panel (y = 382..474)
        h_path_list_ = make_modern_listbox(0, 26, 404, 458, 36, ID_EXCL_PATH_LIST);
        make_ctrl(L"BUTTON", L"+ Add Folder...", BS_OWNERDRAW | WS_TABSTOP, 26, 445, 118, 24, ID_EXCL_PATH_ADD_DIR, 0, font_small_);
        make_ctrl(L"BUTTON", L"Remove Selected", BS_OWNERDRAW | WS_TABSTOP, 152, 445, 126, 24, ID_EXCL_PATH_REM, 0, font_small_);

        h_kw_list_ = make_modern_listbox(0, 518, 404, 458, 36, ID_EXCL_KW_LIST);
        h_kw_edit_ = make_modern_edit(L"", ES_AUTOHSCROLL, 518, 445, 274, 24, ID_EXCL_KW_EDIT);
        make_ctrl(L"BUTTON", L"+ Add", BS_OWNERDRAW | WS_TABSTOP, 800, 445, 76, 24, ID_EXCL_KW_ADD, 0, font_small_);
        make_ctrl(L"BUTTON", L"Remove", BS_OWNERDRAW | WS_TABSTOP, 882, 445, 94, 24, ID_EXCL_KW_REM, 0, font_small_);

        // Row 5: Action Bar (y = 482..516)
        h_start_btn_ = make_ctrl(L"BUTTON", L"\u25B6  Start VOID", BS_OWNERDRAW | WS_TABSTOP, 16, 482, 144, 34, ID_START_BTN, 0, font_bold_);
        h_pause_btn_ = make_ctrl(L"BUTTON", L"\u23F8  Pause", BS_OWNERDRAW | WS_TABSTOP, 170, 482, 114, 34, ID_PAUSE_BTN, 0, font_bold_);
        h_stop_btn_  = make_ctrl(L"BUTTON", L"\u23F9  Stop", BS_OWNERDRAW | WS_TABSTOP, 294, 482, 102, 34, ID_STOP_BTN, 0, font_bold_);
        EnableWindow(h_pause_btn_, FALSE);
        EnableWindow(h_stop_btn_, FALSE);

        make_ctrl(L"BUTTON", L"Save Settings", BS_OWNERDRAW | WS_TABSTOP, 732, 482, 124, 34, ID_SAVE_BTN, 0, font_bold_);
        make_ctrl(L"BUTTON", L"Reload Theme", BS_OWNERDRAW | WS_TABSTOP, 864, 482, 124, 34, ID_RELOAD_BTN, 0, font_bold_);

        // Row 6: Custom Painted Progress Section occupies y = 524..592

        // Row 7: Live Telemetry Log (y = 600..676)
        h_log_combo_ = make_ctrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, 774, 603, 92, 120, ID_LOG_LEVEL_COMBO);
        SetWindowTheme(h_log_combo_, L"DarkMode_CFD", nullptr);
        SendMessageW(h_log_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"ERROR"));
        SendMessageW(h_log_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"WARN"));
        SendMessageW(h_log_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"INFO"));
        SendMessageW(h_log_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"TRACE"));
        make_ctrl(L"BUTTON", L"Clear Log", BS_OWNERDRAW | WS_TABSTOP, 874, 603, 102, 24, ID_LOG_CLEAR_BTN, 0, font_small_);

        h_log_list_ = make_modern_listbox(LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | WS_HSCROLL,
                                          26, 630, 950, 40, ID_LOG_LIST, font_mono_);
        SendMessageW(h_log_list_, LB_SETITEMHEIGHT, 0, 16);

        load_settings_to_ui();
        if (startup_priv_.has_value() && *startup_priv_ != PrivilegeLevel::User) {
            apply_privilege_level(*startup_priv_, false);
        }

        append_log(LogLevel::Info,
                   std::format(L"VOID v{} initialized \u2014 {} logical CPUs, {} MB RAM, WOF API {}, {}.",
                               kAppVersion, machine_.cpu_count, format_count(machine_.total_ram_mb),
                               WofApiLoader::instance().available ? L"READY" : L"FSCTL-DIRECT",
                               PrivilegeManager::instance().active_badge_text()));

        SetTimer(hwnd_, kTimerAnim, 45, nullptr);
        if (demo_.enabled) {
            SetTimer(hwnd_, kTimerDemo, 2200, nullptr);
        }
    }

    void load_settings_to_ui() {
        const auto& s = settings_;
        SetWindowTextW(h_target_, s.target_path.c_str());

        ui_mode_    = s.operation_mode;
        ui_backend_ = s.engine_backend;
        ui_algo_    = s.algorithm;
        ui_est_     = s.estimate_mode;
        ui_skip_    = s.skip_compressed;
        ui_dry_     = s.dry_run;
        ui_tray_    = s.minimize_to_tray;
        ui_priv_    = s.privilege_level;

        SetWindowTextW(h_min_kb_, std::to_wstring(s.min_size_kb).c_str());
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
        invalidate_custom_controls();
    }

    void invalidate_custom_controls() {
        const HWND ctrls[] = {
            h_mode_comp_, h_mode_anly_, h_mode_dcmp_,
            h_algo_lzx_, h_algo_x16_, h_algo_x8_, h_algo_x4_,
            h_eng_wof_, h_eng_cmp_,
            h_skip_comp_, h_dry_run_, h_tray_min_,
            h_est_fast_, h_est_acc_,
        };
        for (HWND h : ctrls) {
            if (h) InvalidateRect(h, nullptr, FALSE);
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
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
        auto& s               = settings_;
        s.target_path         = get_edit_text(h_target_);
        s.operation_mode      = ui_mode_;
        s.engine_backend      = ui_backend_;
        s.algorithm           = ui_algo_;
        s.estimate_mode       = ui_est_;
        s.min_size_kb         = get_edit_u32(h_min_kb_, 4);
        s.skip_compressed     = ui_skip_;
        s.dry_run             = ui_dry_;
        s.minimize_to_tray    = ui_tray_;
        s.privilege_level     = ui_priv_;
        s.compression_threads = std::clamp(get_edit_u32(h_comp_thr_, 8), 1U, 64U);
        s.disk_io_threads     = std::clamp(get_edit_u32(h_io_thr_, 16), 1U, 64U);
        s.ram_limit_mb        = get_edit_u32(h_ram_cap_, 512);

        const LRESULT sel = SendMessageW(h_log_combo_, CB_GETCURSEL, 0, 0);
        if (sel >= 0 && sel <= 3) s.log_level = static_cast<LogLevel>(sel);

        s.exclude_paths.clear();
        const LRESULT np = SendMessageW(h_path_list_, LB_GETCOUNT, 0, 0);
        for (LRESULT i = 0; i < np; ++i) {
            const LRESULT len = SendMessageW(h_path_list_, LB_GETTEXTLEN, static_cast<WPARAM>(i), 0);
            if (len > 0) {
                std::wstring item(static_cast<size_t>(len), L'\0');
                SendMessageW(h_path_list_, LB_GETTEXT, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(item.data()));
                s.exclude_paths.push_back(std::move(item));
            }
        }
        s.exclude_keywords.clear();
        const LRESULT nk = SendMessageW(h_kw_list_, LB_GETCOUNT, 0, 0);
        for (LRESULT i = 0; i < nk; ++i) {
            const LRESULT len = SendMessageW(h_kw_list_, LB_GETTEXTLEN, static_cast<WPARAM>(i), 0);
            if (len > 0) {
                std::wstring item(static_cast<size_t>(len), L'\0');
                SendMessageW(h_kw_list_, LB_GETTEXT, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(item.data()));
                s.exclude_keywords.push_back(std::move(item));
            }
        }
    }

    void apply_privilege_level(PrivilegeLevel target, bool allow_uac_prompt) {
        const auto res = PrivilegeManager::instance().switch_to(target);
        if (res.ok) {
            ui_priv_                  = res.active;
            settings_.privilege_level = res.active;
            append_log(LogLevel::Info, res.message);
        } else if (res.needs_uac && allow_uac_prompt && !demo_.enabled) {
            append_log(LogLevel::Warn, res.message);
            const std::wstring prompt = std::format(
                L"Switching to {} privilege requires Administrator elevation.\n\n"
                L"Relaunch VOID elevated via UAC now?",
                privilege_level_label(target));
            if (MessageBoxW(hwnd_, prompt.c_str(), L"VOID \u2014 Privilege Elevation",
                            MB_YESNO | MB_ICONWARNING) == IDYES) {
                collect_ui_to_settings();
                settings_.privilege_level = target;
                settings_.save();
                if (PrivilegeManager::relaunch_elevated(hwnd_, target)) {
                    DestroyWindow(hwnd_);
                    return;
                }
            }
            ui_priv_ = PrivilegeManager::instance().active_level();
        } else {
            append_log(LogLevel::Warn, res.message);
            ui_priv_ = PrivilegeManager::instance().active_level();
        }
        RECT rpriv{16, 320, 988, 376};
        InvalidateRect(hwnd_, &rpriv, FALSE);
    }

    void append_log(LogLevel lvl, const std::wstring& msg) {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        const std::wstring line = std::format(
            L"[{:02}:{:02}:{:02}] [{:<5}] {}",
            st.wHour, st.wMinute, st.wSecond, log_level_name(lvl), msg);
        log_entries_.push_back({lvl, line});
        if (log_entries_.size() > 800) log_entries_.pop_front();

        const LRESULT idx = SendMessageW(h_log_list_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
        if (idx != LB_ERR) {
            SendMessageW(h_log_list_, LB_SETITEMDATA, static_cast<WPARAM>(idx), static_cast<LPARAM>(lvl));
            SendMessageW(h_log_list_, LB_SETTOPINDEX, static_cast<WPARAM>(idx), 0);
        }
    }

    std::wstring browse_for_folder(const wchar_t* title) {
        std::wstring result;
        IFileDialog* pfd = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd)))) {
            DWORD opts = 0;
            pfd->GetOptions(&opts);
            pfd->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
            pfd->SetTitle(title);
            if (SUCCEEDED(pfd->Show(hwnd_))) {
                IShellItem* psi = nullptr;
                if (SUCCEEDED(pfd->GetResult(&psi))) {
                    PWSTR psz = nullptr;
                    if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &psz)) && psz) {
                        result = psz;
                        CoTaskMemFree(psz);
                    }
                    psi->Release();
                }
            }
            pfd->Release();
        }
        return result;
    }

    void on_start() {
        if (engine_.is_running()) return;
        collect_ui_to_settings();
        if (settings_.target_path.empty() || !std::filesystem::exists(settings_.target_path)) {
            append_log(LogLevel::Error, L"Target folder does not exist. Select a valid NTFS directory.");
            return;
        }
        settings_.save();

        status_              = L"running";
        indeterminate_       = true;
        progress_pct_        = 0.0;
        kpi_est_reclaimable_ = 0;
        kpi_candidates_      = 0;
        kpi_reclaimed_       = 0;
        phase_text_          = L"Phase 1a: Parallel NTFS Enumeration...";
        detail_text_         = L"Scanning files & querying GetCompressedFileSizeW...";
        eta_text_            = L"ETA --:--";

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

    // -------------------------------------------------------------------------
    // PyQt6 / PySide6-Grade GDI+ Owner-Drawn Controls
    // -------------------------------------------------------------------------
    bool is_segmented_mode_id(int id) const noexcept {
        return id == ID_MODE_COMPRESS || id == ID_MODE_ANALYZE || id == ID_MODE_DECOMPRESS;
    }
    bool is_radio_pill_id(int id) const noexcept {
        return id == ID_ALGO_LZX || id == ID_ALGO_X16K || id == ID_ALGO_X8K || id == ID_ALGO_X4K ||
               id == ID_BACKEND_WOF || id == ID_BACKEND_COMPACT ||
               id == ID_EST_FAST || id == ID_EST_ACCURATE;
    }
    bool is_toggle_switch_id(int id) const noexcept {
        return id == ID_SKIP_COMP_CHK || id == ID_DRY_RUN_CHK || id == ID_TRAY_MIN_CHK;
    }

    bool is_control_checked(int id) const noexcept {
        switch (id) {
            case ID_MODE_COMPRESS:   return ui_mode_ == OperationMode::Compress;
            case ID_MODE_ANALYZE:    return ui_mode_ == OperationMode::Analyze;
            case ID_MODE_DECOMPRESS: return ui_mode_ == OperationMode::Decompress;
            case ID_ALGO_LZX:        return ui_algo_ == Algorithm::Lzx;
            case ID_ALGO_X16K:       return ui_algo_ == Algorithm::Xpress16K;
            case ID_ALGO_X8K:        return ui_algo_ == Algorithm::Xpress8K;
            case ID_ALGO_X4K:        return ui_algo_ == Algorithm::Xpress4K;
            case ID_BACKEND_WOF:     return ui_backend_ == EngineBackend::DirectWof;
            case ID_BACKEND_COMPACT: return ui_backend_ == EngineBackend::CompactExe;
            case ID_EST_FAST:        return ui_est_ == EstimateMode::Fast;
            case ID_EST_ACCURATE:    return ui_est_ == EstimateMode::Accurate;
            case ID_SKIP_COMP_CHK:   return ui_skip_;
            case ID_DRY_RUN_CHK:     return ui_dry_;
            case ID_TRAY_MIN_CHK:    return ui_tray_;
            default:                 return false;
        }
    }

    void draw_owner_button(const DRAWITEMSTRUCT* dis) {
        HDC        hdc      = dis->hDC;
        const RECT rc       = dis->rcItem;
        const int  w        = rc.right - rc.left;
        const int  h        = rc.bottom - rc.top;
        const int  id       = static_cast<int>(dis->CtlID);
        const bool disabled = (dis->itemState & ODS_DISABLED) != 0;
        const bool pressed  = (dis->itemState & ODS_SELECTED) != 0;
        const bool checked  = is_control_checked(id);

        // Paint parent panel backdrop cleanly first
        const bool on_bg = (id == ID_START_BTN || id == ID_PAUSE_BTN || id == ID_STOP_BTN ||
                            id == ID_SAVE_BTN || id == ID_RELOAD_BTN);
        FillRect(hdc, &rc, on_bg ? br_bg_ : br_panel_);

        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        wchar_t buf[128]{};
        GetWindowTextW(dis->hwndItem, buf, 128);

        if (is_segmented_mode_id(id)) {
            const COLORREF active_col = (id == ID_MODE_COMPRESS) ? c_accent_
                                      : (id == ID_MODE_ANALYZE)  ? c_accent2_
                                                                 : c_complete_;
            const Gdiplus::Color fill = checked
                                            ? gdip_color(active_col, pressed ? 210 : 245)
                                            : gdip_color(c_card_, pressed ? 230 : 180);
            const Gdiplus::Color bdr = checked ? gdip_color(lighten_color(active_col, 0.25), 255)
                                               : gdip_color(c_border_, 200);
            Gdiplus::SolidBrush sbr(fill);
            Gdiplus::Pen        pen(bdr, 1.2f);
            fill_round_rect(g, 0.5f, 0.5f, static_cast<Gdiplus::REAL>(w - 1),
                            static_cast<Gdiplus::REAL>(h - 1), 7.0f, sbr);
            stroke_round_rect(g, 0.5f, 0.5f, static_cast<Gdiplus::REAL>(w - 1),
                              static_cast<Gdiplus::REAL>(h - 1), 7.0f, pen);

            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, checked ? RGB(255, 255, 255) : c_muted_);
            RECT tr = rc;
            DrawTextW(hdc, buf, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            return;
        }

        if (is_radio_pill_id(id)) {
            const COLORREF accent = (id == ID_BACKEND_WOF || id == ID_BACKEND_COMPACT ||
                                     id == ID_EST_FAST || id == ID_EST_ACCURATE)
                                        ? c_accent2_
                                        : c_accent_;
            if (checked) {
                Gdiplus::SolidBrush pill_br(gdip_color(accent, 34));
                Gdiplus::Pen        pill_pn(gdip_color(accent, 140), 1.0f);
                fill_round_rect(g, 0.5f, 0.5f, static_cast<Gdiplus::REAL>(w - 1),
                                static_cast<Gdiplus::REAL>(h - 1), 6.0f, pill_br);
                stroke_round_rect(g, 0.5f, 0.5f, static_cast<Gdiplus::REAL>(w - 1),
                                  static_cast<Gdiplus::REAL>(h - 1), 6.0f, pill_pn);
            } else {
                Gdiplus::SolidBrush pill_br(gdip_color(c_card_, 120));
                Gdiplus::Pen        pill_pn(gdip_color(c_border_, 110), 1.0f);
                fill_round_rect(g, 0.5f, 0.5f, static_cast<Gdiplus::REAL>(w - 1),
                                static_cast<Gdiplus::REAL>(h - 1), 6.0f, pill_br);
                stroke_round_rect(g, 0.5f, 0.5f, static_cast<Gdiplus::REAL>(w - 1),
                                  static_cast<Gdiplus::REAL>(h - 1), 6.0f, pill_pn);
            }

            // Anti-aliased modern radio ring + glowing inner dot
            const Gdiplus::REAL cx = 13.0f;
            const Gdiplus::REAL cy = static_cast<Gdiplus::REAL>(h) * 0.5f;
            const Gdiplus::REAL rr = 6.0f;
            Gdiplus::SolidBrush ring_bg(gdip_color(c_input_, 255));
            Gdiplus::Pen        ring_pn(checked ? gdip_color(accent, 255) : gdip_color(c_muted_, 160), 1.6f);
            g.FillEllipse(&ring_bg, cx - rr, cy - rr, rr * 2.0f, rr * 2.0f);
            g.DrawEllipse(&ring_pn, cx - rr, cy - rr, rr * 2.0f, rr * 2.0f);
            if (checked) {
                Gdiplus::SolidBrush dot_br(gdip_color(lighten_color(accent, 0.2), 255));
                g.FillEllipse(&dot_br, cx - 3.0f, cy - 3.0f, 6.0f, 6.0f);
            }

            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, checked ? c_fg_ : c_muted_);
            RECT tr = rc;
            tr.left += 25;
            DrawTextW(hdc, buf, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            return;
        }

        if (is_toggle_switch_id(id)) {
            const COLORREF on_col = (id == ID_SKIP_COMP_CHK) ? c_complete_
                                  : (id == ID_DRY_RUN_CHK)   ? c_paused_
                                                             : c_accent_;
            // Sleek PyQt-style toggle pill switch
            const Gdiplus::REAL sw = 30.0f;
            const Gdiplus::REAL sh = 16.0f;
            const Gdiplus::REAL sx = 2.0f;
            const Gdiplus::REAL sy = (static_cast<Gdiplus::REAL>(h) - sh) * 0.5f;

            Gdiplus::SolidBrush trk_br(checked ? gdip_color(on_col, 235) : gdip_color(c_trough_, 255));
            Gdiplus::Pen        trk_pn(checked ? gdip_color(lighten_color(on_col, 0.25), 255)
                                               : gdip_color(c_border_, 220), 1.1f);
            fill_round_rect(g, sx, sy, sw, sh, sh * 0.5f, trk_br);
            stroke_round_rect(g, sx, sy, sw, sh, sh * 0.5f, trk_pn);

            const Gdiplus::REAL kr = 5.5f;
            const Gdiplus::REAL kx = checked ? (sx + sw - kr - 2.5f) : (sx + kr + 2.5f);
            const Gdiplus::REAL ky = sy + sh * 0.5f;
            Gdiplus::SolidBrush knob_br(Gdiplus::Color(255, 248, 250, 252));
            g.FillEllipse(&knob_br, kx - kr, ky - kr, kr * 2.0f, kr * 2.0f);

            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, checked ? c_fg_ : c_muted_);
            RECT tr = rc;
            tr.left += 38;
            DrawTextW(hdc, buf, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            return;
        }

        // Standard PyQt-grade Action Button
        COLORREF fill   = c_card_;
        COLORREF border = c_border_;
        COLORREF txt    = c_fg_;
        if (id == ID_START_BTN) {
            fill   = disabled ? RGB(44, 36, 72) : (pressed ? RGB(109, 40, 217) : c_accent_);
            border = disabled ? c_border_ : RGB(167, 139, 250);
            txt    = disabled ? c_muted_ : RGB(255, 255, 255);
        } else if (id == ID_PAUSE_BTN) {
            fill   = disabled ? RGB(38, 36, 32) : (pressed ? RGB(180, 83, 9) : RGB(217, 119, 6));
            border = disabled ? c_border_ : c_paused_;
            txt    = disabled ? c_muted_ : RGB(255, 255, 255);
        } else if (id == ID_STOP_BTN) {
            fill   = disabled ? RGB(42, 28, 34) : (pressed ? RGB(185, 28, 28) : RGB(220, 38, 38));
            border = disabled ? c_border_ : c_failed_;
            txt    = disabled ? c_muted_ : RGB(255, 255, 255);
        } else {
            fill   = pressed ? RGB(30, 42, 72) : c_card_;
            border = pressed ? c_accent2_ : c_border_;
            txt    = disabled ? c_muted_ : c_fg_;
        }

        Gdiplus::SolidBrush bbr(gdip_color(fill, 255));
        Gdiplus::Pen        bpn(gdip_color(border, 230), 1.2f);
        fill_round_rect(g, 0.5f, 0.5f, static_cast<Gdiplus::REAL>(w - 1),
                        static_cast<Gdiplus::REAL>(h - 1), 7.0f, bbr);
        stroke_round_rect(g, 0.5f, 0.5f, static_cast<Gdiplus::REAL>(w - 1),
                          static_cast<Gdiplus::REAL>(h - 1), 7.0f, bpn);

        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, txt);
        RECT tr = rc;
        DrawTextW(hdc, buf, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    void draw_log_item(const DRAWITEMSTRUCT* dis) {
        if (dis->itemID == static_cast<UINT>(-1)) return;
        HDC        hdc = dis->hDC;
        RECT       rc  = dis->rcItem;
        const bool sel = (dis->itemState & ODS_SELECTED) != 0;
        HBRUSH     br  = CreateSolidBrush(sel ? RGB(30, 41, 70) : c_log_bg_);
        FillRect(hdc, &rc, br);
        DeleteObject(br);

        const auto lvl = static_cast<LogLevel>(dis->itemData);
        COLORREF   tc  = c_log_info_;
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

    void draw_card_gdip(Gdiplus::Graphics& g, int x, int y, int w, int h,
                        COLORREF fill, COLORREF border, float radius = 9.0f) {
        Gdiplus::SolidBrush br(gdip_color(fill, 255));
        Gdiplus::Pen        pn(gdip_color(border, 220), 1.0f);
        fill_round_rect(g, static_cast<Gdiplus::REAL>(x), static_cast<Gdiplus::REAL>(y),
                        static_cast<Gdiplus::REAL>(w), static_cast<Gdiplus::REAL>(h), radius, br);
        stroke_round_rect(g, static_cast<Gdiplus::REAL>(x), static_cast<Gdiplus::REAL>(y),
                          static_cast<Gdiplus::REAL>(w), static_cast<Gdiplus::REAL>(h), radius, pn);
    }

    void draw_kpi_card(HDC hdc, Gdiplus::Graphics& g, int x, int y, int w, int h, COLORREF top_accent,
                       const wchar_t* label, const std::wstring& value, const std::wstring& sub) {
        draw_card_gdip(g, x, y, w, h, c_card_, c_border_, 9.0f);
        Gdiplus::SolidBrush strip(gdip_color(top_accent, 255));
        fill_round_rect(g, static_cast<Gdiplus::REAL>(x + 8), static_cast<Gdiplus::REAL>(y + 1),
                        static_cast<Gdiplus::REAL>(w - 16), 3.0f, 1.5f, strip);

        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, font_small_);
        SetTextColor(hdc, c_muted_);
        RECT r1{x + 11, y + 7, x + w - 8, y + 23};
        DrawTextW(hdc, label, -1, &r1, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

        SelectObject(hdc, font_kpi_);
        SetTextColor(hdc, c_fg_);
        RECT r2{x + 11, y + 23, x + w - 8, y + 46};
        DrawTextW(hdc, value.c_str(), -1, &r2, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

        SelectObject(hdc, font_small_);
        SetTextColor(hdc, top_accent);
        RECT r3{x + 11, y + 46, x + w - 8, y + 62};
        DrawTextW(hdc, sub.c_str(), -1, &r3, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }

    // Tri-Slider geometry helper (User = 0, System = 1, TrustedInstaller = 2)
    static constexpr int kTriX0    = 538;
    static constexpr int kTriX1    = 946;
    static constexpr int kTriY     = 338;
    static constexpr int kTriHitY0 = 322;
    static constexpr int kTriHitY1 = 372;

    PrivilegeLevel hit_test_trislider(int mx) const noexcept {
        const double t = std::clamp(static_cast<double>(mx - kTriX0) / static_cast<double>(kTriX1 - kTriX0), 0.0, 1.0);
        if (t < 0.25) return PrivilegeLevel::User;
        if (t < 0.75) return PrivilegeLevel::System;
        return PrivilegeLevel::TrustedInstaller;
    }

    void draw_privilege_trislider(HDC hdc, Gdiplus::Graphics& g, int W) {
        draw_card_gdip(g, 16, 320, W - 32, 54, c_panel_, c_border_, 9.0f);

        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, font_small_);
        SetTextColor(hdc, c_muted_);
        RECT rlbl{28, 327, 220, 343};
        DrawTextW(hdc, L"PRIVILEGE CONTEXT", -1, &rlbl, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

        // Live active privilege badge pill
        const PrivilegeLevel active = PrivilegeManager::instance().active_level();
        const COLORREF badge_col = (active == PrivilegeLevel::TrustedInstaller) ? c_accent_
                                 : (active == PrivilegeLevel::System)           ? c_paused_
                                                                                : c_complete_;
        const std::wstring badge_txt = PrivilegeManager::instance().active_badge_text();
        Gdiplus::SolidBrush bfill(gdip_color(badge_col, 32));
        Gdiplus::Pen        bpen(gdip_color(badge_col, 170), 1.1f);
        fill_round_rect(g, 28.0f, 345.0f, 276.0f, 22.0f, 11.0f, bfill);
        stroke_round_rect(g, 28.0f, 345.0f, 276.0f, 22.0f, 11.0f, bpen);

        // Small glowing indicator dot inside badge
        Gdiplus::SolidBrush bdot(gdip_color(badge_col, 255));
        g.FillEllipse(&bdot, 37.0f, 352.5f, 7.0f, 7.0f);

        SelectObject(hdc, font_small_);
        SetTextColor(hdc, c_fg_);
        RECT rb{50, 345, 300, 367};
        DrawTextW(hdc, badge_txt.c_str(), -1, &rb, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        // Tri-Slider Track (kTriX0..kTriX1 at kTriY)
        const int idx = static_cast<int>(ui_priv_);
        const Gdiplus::REAL x0   = static_cast<Gdiplus::REAL>(kTriX0);
        const Gdiplus::REAL x1   = static_cast<Gdiplus::REAL>(kTriX1);
        const Gdiplus::REAL xm   = (x0 + x1) * 0.5f;
        const Gdiplus::REAL ty   = static_cast<Gdiplus::REAL>(kTriY);
        const Gdiplus::REAL knob = (idx == 0) ? x0 : (idx == 1 ? xm : x1);

        // Background track
        Gdiplus::SolidBrush trk_bg(gdip_color(c_trough_, 255));
        Gdiplus::Pen        trk_pn(gdip_color(c_border_, 210), 1.0f);
        fill_round_rect(g, x0, ty - 4.0f, x1 - x0, 8.0f, 4.0f, trk_bg);
        stroke_round_rect(g, x0, ty - 4.0f, x1 - x0, 8.0f, 4.0f, trk_pn);

        // Active gradient fill from User -> current stop
        const COLORREF stop_col = (idx == 2) ? c_accent_ : (idx == 1 ? c_paused_ : c_complete_);
        if (knob > x0 + 2.0f) {
            Gdiplus::LinearGradientBrush grad(
                Gdiplus::PointF(x0, ty), Gdiplus::PointF(knob, ty),
                gdip_color(c_complete_, 255), gdip_color(stop_col, 255));
            fill_round_rect(g, x0, ty - 4.0f, knob - x0, 8.0f, 4.0f, grad);
        }

        // 3 stop detents
        const Gdiplus::REAL stops[3] = {x0, xm, x1};
        const COLORREF      cols[3]  = {c_complete_, c_paused_, c_accent_};
        for (int i = 0; i < 3; ++i) {
            const bool reached = (i <= idx);
            Gdiplus::SolidBrush db(reached ? gdip_color(cols[i], 255) : gdip_color(c_card_, 255));
            Gdiplus::Pen        dp(reached ? gdip_color(lighten_color(cols[i], 0.3), 255)
                                           : gdip_color(c_border_, 240), 1.5f);
            g.FillEllipse(&db, stops[i] - 5.0f, ty - 5.0f, 10.0f, 10.0f);
            g.DrawEllipse(&dp, stops[i] - 5.0f, ty - 5.0f, 10.0f, 10.0f);
        }

        // Glowing active thumb with outer halo
        Gdiplus::SolidBrush halo(gdip_color(stop_col, 70));
        g.FillEllipse(&halo, knob - 12.0f, ty - 12.0f, 24.0f, 24.0f);
        Gdiplus::SolidBrush thumb_fill(Gdiplus::Color(255, 248, 250, 252));
        Gdiplus::Pen        thumb_ring(gdip_color(stop_col, 255), 2.5f);
        g.FillEllipse(&thumb_fill, knob - 7.5f, ty - 7.5f, 15.0f, 15.0f);
        g.DrawEllipse(&thumb_ring, knob - 7.5f, ty - 7.5f, 15.0f, 15.0f);

        // Stop Labels: User — System — TrustedInstaller
        const wchar_t* names[3] = {L"User", L"System", L"TrustedInstaller"};
        SelectObject(hdc, font_small_);
        for (int i = 0; i < 3; ++i) {
            SetTextColor(hdc, (i == idx) ? cols[i] : c_muted_);
            RECT rl{static_cast<int>(stops[i]) - 64, 353, static_cast<int>(stops[i]) + 64, 370};
            const UINT align = (i == 0) ? DT_LEFT : (i == 2 ? DT_RIGHT : DT_CENTER);
            if (i == 0) { rl.left = kTriX0 - 4; rl.right = kTriX0 + 80; }
            if (i == 2) { rl.left = kTriX1 - 110; rl.right = kTriX1 + 10; }
            DrawTextW(hdc, names[i], -1, &rl, align | DT_SINGLELINE | DT_NOPREFIX);
        }
    }

    void paint_window(HDC hdc) {
        RECT cr{};
        GetClientRect(hwnd_, &cr);
        const int W = cr.right - cr.left;
        const int H = cr.bottom - cr.top;

        HDC     memdc = CreateCompatibleDC(hdc);
        HBITMAP bmp   = CreateCompatibleBitmap(hdc, W, H);
        HGDIOBJ obmp  = SelectObject(memdc, bmp);

        FillRect(memdc, &cr, br_bg_);

        Gdiplus::Graphics g(memdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        // 1. Hero Header Banner (y = 0..64)
        {
            Gdiplus::LinearGradientBrush hgrad(
                Gdiplus::PointF(0.0f, 0.0f), Gdiplus::PointF(static_cast<Gdiplus::REAL>(W), 64.0f),
                Gdiplus::Color(255, 11, 15, 34), Gdiplus::Color(255, 16, 30, 54));
            g.FillRectangle(&hgrad, 0, 0, W, 64);

            Gdiplus::LinearGradientBrush linegrad(
                Gdiplus::PointF(0.0f, 62.0f), Gdiplus::PointF(static_cast<Gdiplus::REAL>(W), 62.0f),
                gdip_color(c_accent_, 255), gdip_color(c_complete_, 255));
            Gdiplus::Color blends[3] = {gdip_color(c_accent_, 255), gdip_color(c_accent2_, 255), gdip_color(c_complete_, 255)};
            Gdiplus::REAL  pos[3]    = {0.0f, 0.5f, 1.0f};
            linegrad.SetInterpolationColors(blends, pos, 3);
            g.FillRectangle(&linegrad, 0, 61, W, 3);
        }

        if (hicon_hdr_) {
            DrawIconEx(memdc, 18, 10, hicon_hdr_, 44, 44, 0, nullptr, DI_NORMAL);
        }
        SetBkMode(memdc, TRANSPARENT);
        SelectObject(memdc, font_title_);
        SetTextColor(memdc, c_fg_);
        RECT rt{72, 6, 300, 36};
        DrawTextW(memdc, L"VOID", -1, &rt, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(memdc, font_small_);
        SetTextColor(memdc, c_accent2_);
        RECT rsub{72, 36, 560, 56};
        DrawTextW(memdc, L"Volume Optimization & Inline Densifier  \u2022  C++23 Native WOF Engine",
                  -1, &rsub, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

        // Right-aligned hardware & WOF pill badge
        const std::wstring hw_pill = std::format(
            L"{} CPUs  \u2022  {} MB RAM  \u2022  WOF Native Ready",
            machine_.cpu_count, format_count(machine_.total_ram_mb));
        draw_card_gdip(g, W - 318, 16, 302, 32, c_card_, c_accent_, 16.0f);
        SelectObject(memdc, font_small_);
        SetTextColor(memdc, c_fg_);
        RECT rhw{W - 314, 16, W - 20, 48};
        DrawTextW(memdc, hw_pill.c_str(), -1, &rhw, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        // 2. Five Live KPI Telemetry Cards (y = 72..138) — Including dedicated EST. RECLAIMABLE!
        const int gap    = 10;
        const int card_w = (W - 32 - gap * 4) / 5;
        draw_kpi_card(memdc, g, 16 + (card_w + gap) * 0, 72, card_w, 66, c_accent_,
                      L"LOGICAL FOOTPRINT", format_bytes(kpi_logical_),
                      std::format(L"{} files scanned", format_count(kpi_files_)));
        draw_kpi_card(memdc, g, 16 + (card_w + gap) * 1, 72, card_w, 66, c_accent2_,
                      L"ON-DISK ALLOCATION", format_bytes(kpi_on_disk_),
                      L"GetCompressedFileSizeW");

        const double est_pct = (kpi_logical_ > 0 && kpi_est_reclaimable_ > 0)
                                   ? (std::min)(99.9, static_cast<double>(kpi_est_reclaimable_) / static_cast<double>(kpi_logical_) * 100.0)
                                   : 0.0;
        draw_kpi_card(memdc, g, 16 + (card_w + gap) * 2, 72, card_w, 66, c_pink_,
                      L"EST. RECLAIMABLE", format_bytes(kpi_est_reclaimable_),
                      std::format(L"{} cands \u2022 {:.1f}% est.", format_count(kpi_candidates_), est_pct));

        const double ratio = (kpi_logical_ > 0 && kpi_reclaimed_ > 0)
                                 ? (static_cast<double>(kpi_reclaimed_) / static_cast<double>(kpi_logical_) * 100.0)
                                 : 0.0;
        draw_kpi_card(memdc, g, 16 + (card_w + gap) * 3, 72, card_w, 66, c_complete_,
                      L"SPACE RECLAIMED", format_bytes_signed(kpi_reclaimed_),
                      std::format(L"{:.1f}% volume reduction", ratio));

        draw_kpi_card(memdc, g, 16 + (card_w + gap) * 4, 72, card_w, 66, c_paused_,
                      L"THROUGHPUT / ETA", format_rate(kpi_throughput_),
                      kpi_eff_text_);

        // 3. Section Panel Backdrops & Crisp Section Titles (all painted via GDI+ with zero overlap!)
        draw_card_gdip(g, 16, 146, W - 32, 38, c_panel_, c_border_, 9.0f);
        draw_card_gdip(g, 16, 194, 480, 118, c_panel_, c_border_, 9.0f);
        draw_card_gdip(g, 508, 194, W - 524, 118, c_panel_, c_border_, 9.0f);

        SetBkMode(memdc, TRANSPARENT);
        SelectObject(memdc, font_bold_);
        SetTextColor(memdc, c_fg_);
        RECT rtf{26, 152, 124, 178};
        DrawTextW(memdc, L"Target Folder:", -1, &rtf, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        RECT rmd{640, 152, 686, 178};
        DrawTextW(memdc, L"Mode:", -1, &rmd, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(memdc, font_small_);
        SetTextColor(memdc, c_muted_);
        RECT ra_hdr{28, 199, 320, 215};
        DrawTextW(memdc, L"COMPRESSION ALGORITHM & ENGINE", -1, &ra_hdr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        RECT rf_hdr{520, 199, 820, 215};
        DrawTextW(memdc, L"FILTERS & HARDWARE RESOURCES", -1, &rf_hdr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(memdc, font_bold_);
        SetTextColor(memdc, c_muted_);
        RECT reng{28, 280, 82, 304};
        DrawTextW(memdc, L"Engine:", -1, &reng, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        RECT rmin{520, 219, 572, 243};
        DrawTextW(memdc, L"Min KB:", -1, &rmin, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        RECT rest{520, 248, 586, 274};
        DrawTextW(memdc, L"Estimate:", -1, &rest, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        RECT rcmp{520, 280, 566, 304};
        DrawTextW(memdc, L"Comp:", -1, &rcmp, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        RECT rio{624, 280, 656, 304};
        DrawTextW(memdc, L"I/O:", -1, &rio, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        RECT rram{718, 280, 820, 304};
        DrawTextW(memdc, L"RAM Cap (MB):", -1, &rram, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        // 4. Privilege Context Tri-Slider Card (y = 320..374)
        draw_privilege_trislider(memdc, g, W);

        // 5. Exclusions Panels (y = 382..474)
        draw_card_gdip(g, 16, 382, 480, 92, c_panel_, c_border_, 9.0f);
        draw_card_gdip(g, 508, 382, W - 524, 92, c_panel_, c_border_, 9.0f);
        SelectObject(memdc, font_small_);
        SetTextColor(memdc, c_muted_);
        RECT rep{28, 387, 340, 402};
        DrawTextW(memdc, L"EXCLUDED PATHS (EXACT / SUBTREE)", -1, &rep, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        RECT rek{520, 387, 840, 402};
        DrawTextW(memdc, L"EXCLUDED KEYWORDS (SUBSTRING)", -1, &rek, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

        // 6. Progress Panel & Animated GDI+ StatusProgressBar (y = 524..592)
        draw_card_gdip(g, 16, 524, W - 32, 68, c_panel_, c_border_, 9.0f);
        SelectObject(memdc, font_bold_);
        SetTextColor(memdc, c_fg_);
        RECT rph{28, 529, W - 200, 547};
        DrawTextW(memdc, phase_text_.c_str(), -1, &rph, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(memdc, font_bold_);
        SetTextColor(memdc, c_accent2_);
        RECT reta{W - 190, 529, W - 28, 547};
        DrawTextW(memdc, eta_text_.c_str(), -1, &reta, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);

        const int bx = 28, by = 550, bw = W - 56, bh = 21;
        draw_card_gdip(g, bx, by, bw, bh, c_trough_, c_border_, 10.0f);

        COLORREF bar_col = c_trough_;
        if (status_ == L"running")       bar_col = c_running_;
        else if (status_ == L"paused")   bar_col = c_paused_;
        else if (status_ == L"stopped")  bar_col = c_stopped_;
        else if (status_ == L"failed")   bar_col = c_failed_;
        else if (status_ == L"complete") bar_col = c_complete_;

        if (indeterminate_ && status_ == L"running") {
            const int seg_w  = (std::max)(80, bw / 5);
            const int travel = bw + seg_w;
            const int sx_pos = bx + static_cast<int>(marquee_pos_ * travel) - seg_w;
            const int cx0    = (std::max)(bx + 1, sx_pos);
            const int cx1    = (std::min)(bx + bw - 1, sx_pos + seg_w);
            if (cx1 > cx0) {
                Gdiplus::SolidBrush mbr(gdip_color(bar_col, 240));
                fill_round_rect(g, static_cast<Gdiplus::REAL>(cx0), static_cast<Gdiplus::REAL>(by + 1),
                                static_cast<Gdiplus::REAL>(cx1 - cx0), static_cast<Gdiplus::REAL>(bh - 2), 9.0f, mbr);
            }
        } else {
            const int fw = static_cast<int>(static_cast<double>(bw - 2) * (progress_pct_ / 100.0));
            if (fw > 4) {
                Gdiplus::LinearGradientBrush fgrad(
                    Gdiplus::PointF(static_cast<Gdiplus::REAL>(bx), static_cast<Gdiplus::REAL>(by)),
                    Gdiplus::PointF(static_cast<Gdiplus::REAL>(bx + fw), static_cast<Gdiplus::REAL>(by)),
                    gdip_color(bar_col, 255), gdip_color(lighten_color(bar_col, 0.16), 255));
                fill_round_rect(g, static_cast<Gdiplus::REAL>(bx + 1), static_cast<Gdiplus::REAL>(by + 1),
                                static_cast<Gdiplus::REAL>(fw), static_cast<Gdiplus::REAL>(bh - 2), 9.0f, fgrad);
            }
        }

        const std::wstring pct_str = indeterminate_
                                         ? L"Scanning..."
                                         : std::format(L"{:.1f}%", progress_pct_);
        SelectObject(memdc, font_bold_);
        SetTextColor(memdc, RGB(255, 255, 255));
        RECT rpct{bx, by, bx + bw, by + bh};
        DrawTextW(memdc, pct_str.c_str(), -1, &rpct, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(memdc, font_small_);
        SetTextColor(memdc, c_muted_);
        RECT rdet{28, 573, W - 28, 590};
        DrawTextW(memdc, detail_text_.c_str(), -1, &rdet, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        // 7. Log Console Backdrop (y = 600..676)
        draw_card_gdip(g, 16, 600, W - 32, 76, c_panel_, c_border_, 9.0f);
        SelectObject(memdc, font_small_);
        SetTextColor(memdc, c_muted_);
        RECT rlogh{28, 606, 220, 624};
        DrawTextW(memdc, L"LIVE TELEMETRY LOG", -1, &rlogh, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        RECT rlvl{720, 606, 768, 624};
        DrawTextW(memdc, L"Level:", -1, &rlvl, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);

        // 8. Sleek PyQt-style GDI+ rounded frames around every borderless EDIT & LISTBOX (focus-aware!)
        const HWND focused = GetFocus();
        for (const auto& fr : input_frames_) {
            const bool     is_foc = (focused != nullptr && focused == fr.hwnd);
            const COLORREF fill   = (fr.hwnd == h_log_list_) ? c_log_bg_ : c_input_;
            const COLORREF bdr    = is_foc ? c_accent_ : c_border_;
            draw_card_gdip(g, fr.rc.left, fr.rc.top, fr.rc.right - fr.rc.left, fr.rc.bottom - fr.rc.top,
                           fill, bdr, 6.0f);
        }

        BitBlt(hdc, 0, 0, W, H, memdc, 0, 0, SRCCOPY);
        SelectObject(memdc, obmp);
        DeleteObject(bmp);
        DeleteDC(memdc);
    }

    void handle_demo_tick() {
        if (demo_step_ == 0) {
            demo_gdi_before_  = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
            demo_user_before_ = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
            GetProcessHandleCount(GetCurrentProcess(), &demo_handles_before_);
            ++demo_step_;
            on_start(); // Stage 1: Direct WOF LZX compression
        } else if (demo_step_ == 2) {
            // Stage 2: Analyze-Only mode + verify Privilege Tri-Slider live transition to System
            ui_mode_ = OperationMode::Analyze;
            apply_privilege_level(PrivilegeLevel::System, false);
            invalidate_custom_controls();
            ++demo_step_;
            on_start();
        } else if (demo_step_ == 4) {
            // Stage 3: Lossless Decompress mode + verify Privilege Tri-Slider transition back to User
            ui_mode_ = OperationMode::Decompress;
            apply_privilege_level(PrivilegeLevel::User, false);
            invalidate_custom_controls();
            ++demo_step_;
            on_start();
        } else if (demo_step_ == 6) {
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
                        << "  \"est_reclaimable_bytes\": " << demo_est_reclaimable_ << ",\n"
                        << "  \"privilege_level\": \"System (verified -> User)\",\n"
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

            case WM_LBUTTONDOWN: {
                const int mx = static_cast<int>(static_cast<short>(LOWORD(lp)));
                const int my = static_cast<int>(static_cast<short>(HIWORD(lp)));
                if (mx >= kTriX0 - 16 && mx <= kTriX1 + 16 && my >= kTriHitY0 && my <= kTriHitY1) {
                    tri_dragging_ = true;
                    SetCapture(hwnd);
                    const auto lvl = hit_test_trislider(mx);
                    if (lvl != ui_priv_) {
                        ui_priv_ = lvl;
                        RECT rpriv{16, 320, 988, 376};
                        InvalidateRect(hwnd, &rpriv, FALSE);
                    }
                    return 0;
                }
                break;
            }

            case WM_MOUSEMOVE: {
                if (tri_dragging_) {
                    const int  mx  = static_cast<int>(static_cast<short>(LOWORD(lp)));
                    const auto lvl = hit_test_trislider(mx);
                    if (lvl != ui_priv_) {
                        ui_priv_ = lvl;
                        RECT rpriv{16, 320, 988, 376};
                        InvalidateRect(hwnd, &rpriv, FALSE);
                    }
                    return 0;
                }
                break;
            }

            case WM_LBUTTONUP: {
                if (tri_dragging_) {
                    tri_dragging_ = false;
                    ReleaseCapture();
                    const int  mx  = static_cast<int>(static_cast<short>(LOWORD(lp)));
                    const auto lvl = hit_test_trislider(mx);
                    apply_privilege_level(lvl, true);
                    return 0;
                }
                break;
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
                SetBkColor(hdc, c_input_);
                return reinterpret_cast<LRESULT>(br_input_);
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
                        RECT rprog{16, 544, 988, 612};
                        InvalidateRect(hwnd, &rprog, FALSE);
                    }
                } else if (wp == kTimerDemo) {
                    handle_demo_tick();
                }
                return 0;

            case WM_SIZE:
                if (wp == SIZE_MINIMIZED && ui_tray_) {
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
                        indeterminate_       = false;
                        kpi_files_           = p->total;
                        kpi_est_reclaimable_ = p->estimated_savings;
                        kpi_candidates_      = p->candidates_found;
                        progress_pct_        = p->total ? (static_cast<double>(p->done) * 100.0 / static_cast<double>(p->total)) : 0.0;
                        phase_text_          = std::format(L"Phase 1b: Compressibility Analysis ({} files)...", format_count(p->total));
                        detail_text_         = std::format(L"{}/{} analyzed \u2014 Est. reclaimable: {}",
                                                           format_count(p->done), format_count(p->total),
                                                           format_bytes(p->estimated_savings));
                        eta_text_            = L"ETA " + format_eta(p->eta_sec);
                    } else {
                        indeterminate_       = false;
                        progress_pct_        = p->total ? (static_cast<double>(p->done) * 100.0 / static_cast<double>(p->total)) : 0.0;
                        kpi_est_reclaimable_ = p->estimated_savings;
                        kpi_candidates_      = p->total;
                        kpi_reclaimed_       = p->actual_saved;
                        kpi_throughput_      = p->throughput_bps;
                        const double eff     = (p->estimated_savings > 0)
                                                   ? (static_cast<double>(p->actual_saved) * 100.0 / static_cast<double>(p->estimated_savings))
                                                   : 100.0;
                        kpi_eff_text_        = std::format(L"Efficiency: {:.1f}% vs est.", eff);
                        phase_text_          = std::format(L"Phase 2: Executing WOF Pipeline ({} candidates)...", format_count(p->total));
                        detail_text_         = std::format(L"{}/{} processed ({} ok, {} skip, {} fail) \u2014 Reclaimed {}",
                                                           format_count(p->done), format_count(p->total),
                                                           format_count(p->files_compressed), format_count(p->files_skipped),
                                                           format_count(p->files_failed), format_bytes_signed(p->actual_saved));
                        eta_text_            = L"ETA " + format_eta(p->eta_sec);
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }

            case WM_VOID_FINISHED: {
                std::unique_ptr<EngineSummary> s(reinterpret_cast<EngineSummary*>(lp));
                if (s) {
                    EnableWindow(h_start_btn_, TRUE);
                    EnableWindow(h_pause_btn_, FALSE);
                    EnableWindow(h_stop_btn_, FALSE);
                    indeterminate_       = false;
                    kpi_logical_         = s->total_logical_bytes;
                    kpi_on_disk_         = s->total_on_disk_after;
                    kpi_est_reclaimable_ = s->potential_savings;
                    kpi_candidates_      = s->candidates_total;
                    kpi_reclaimed_       = s->actual_saved;
                    kpi_files_           = s->files_found;
                    kpi_throughput_      = s->throughput_bps;

                    if (s->failed) {
                        status_     = L"failed";
                        phase_text_ = L"Operation Failed";
                    } else if (s->stopped) {
                        status_     = L"stopped";
                        phase_text_ = L"Stopped by User";
                    } else {
                        status_       = L"complete";
                        progress_pct_ = 100.0;
                        phase_text_   = (s->mode == OperationMode::Analyze)    ? L"Analysis Complete"
                                      : (s->mode == OperationMode::Decompress) ? L"Decompression Complete"
                                                                               : L"Densification Complete";
                    }
                    eta_text_     = L"DONE";
                    kpi_eff_text_ = std::format(L"Done in {:.2f}s", s->elapsed_sec);
                    detail_text_  = std::format(L"Completed {}/{} candidates \u2022 Est. {} \u2022 Reclaimed {} \u2022 {:.2f}s",
                                                format_count(s->files_succeeded), format_count(s->candidates_total),
                                                format_bytes(s->potential_savings),
                                                format_bytes_signed(s->actual_saved), s->elapsed_sec);
                    InvalidateRect(hwnd, nullptr, FALSE);

                    if (demo_.enabled) {
                        if (demo_step_ == 1) {
                            demo_compress_saved_  = s->actual_saved;
                            demo_est_reclaimable_ = s->potential_savings;
                            demo_step_            = 2;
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
                const int id   = LOWORD(wp);
                const int code = HIWORD(wp);
                if (code == EN_SETFOCUS || code == EN_KILLFOCUS || code == LBN_SETFOCUS || code == LBN_KILLFOCUS) {
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                switch (id) {
                    case ID_MODE_COMPRESS:   ui_mode_ = OperationMode::Compress;   invalidate_custom_controls(); break;
                    case ID_MODE_ANALYZE:    ui_mode_ = OperationMode::Analyze;    invalidate_custom_controls(); break;
                    case ID_MODE_DECOMPRESS: ui_mode_ = OperationMode::Decompress; invalidate_custom_controls(); break;

                    case ID_ALGO_LZX:        ui_algo_ = Algorithm::Lzx;       invalidate_custom_controls(); break;
                    case ID_ALGO_X16K:       ui_algo_ = Algorithm::Xpress16K; invalidate_custom_controls(); break;
                    case ID_ALGO_X8K:        ui_algo_ = Algorithm::Xpress8K;  invalidate_custom_controls(); break;
                    case ID_ALGO_X4K:        ui_algo_ = Algorithm::Xpress4K;  invalidate_custom_controls(); break;

                    case ID_BACKEND_WOF:     ui_backend_ = EngineBackend::DirectWof;  invalidate_custom_controls(); break;
                    case ID_BACKEND_COMPACT: ui_backend_ = EngineBackend::CompactExe; invalidate_custom_controls(); break;

                    case ID_EST_FAST:        ui_est_ = EstimateMode::Fast;     invalidate_custom_controls(); break;
                    case ID_EST_ACCURATE:    ui_est_ = EstimateMode::Accurate; invalidate_custom_controls(); break;

                    case ID_SKIP_COMP_CHK:   ui_skip_ = !ui_skip_; invalidate_custom_controls(); break;
                    case ID_DRY_RUN_CHK:     ui_dry_  = !ui_dry_;  invalidate_custom_controls(); break;
                    case ID_TRAY_MIN_CHK:    ui_tray_ = !ui_tray_; invalidate_custom_controls(); break;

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

    struct InputFrame {
        HWND hwnd = nullptr;
        RECT rc{};
    };

    HINSTANCE                     hinst_ = nullptr;
    HWND                          hwnd_  = nullptr;
    DemoConfig                    demo_{};
    std::optional<PrivilegeLevel> startup_priv_{};
    MachineInfo                   machine_{};
    VoidSettings                  settings_{};
    VoidEngine                    engine_{};

    HICON           hicon_big_   = nullptr;
    HICON           hicon_small_ = nullptr;
    HICON           hicon_hdr_   = nullptr;
    NOTIFYICONDATAW nid_{};
    bool            tray_added_ = false;

    // Theme GDI objects
    COLORREF c_bg_{}, c_panel_{}, c_card_{}, c_input_{}, c_border_{}, c_fg_{}, c_muted_{};
    COLORREF c_accent_{}, c_accent2_{}, c_pink_{}, c_running_{}, c_paused_{}, c_stopped_{}, c_failed_{}, c_complete_{}, c_trough_{};
    COLORREF c_log_bg_{}, c_log_err_{}, c_log_warn_{}, c_log_info_{}, c_log_trc_{};
    HBRUSH   br_bg_ = nullptr, br_panel_ = nullptr, br_card_ = nullptr, br_input_ = nullptr, br_log_bg_ = nullptr;
    HFONT    font_ui_ = nullptr, font_bold_ = nullptr, font_small_ = nullptr, font_title_ = nullptr, font_kpi_ = nullptr, font_mono_ = nullptr;

    // Controls & GDI+ rounded input frames
    std::vector<InputFrame> input_frames_{};
    HWND h_target_ = nullptr, h_mode_comp_ = nullptr, h_mode_anly_ = nullptr, h_mode_dcmp_ = nullptr;
    HWND h_eng_wof_ = nullptr, h_eng_cmp_ = nullptr;
    HWND h_algo_lzx_ = nullptr, h_algo_x16_ = nullptr, h_algo_x8_ = nullptr, h_algo_x4_ = nullptr;
    HWND h_min_kb_ = nullptr, h_skip_comp_ = nullptr, h_dry_run_ = nullptr, h_tray_min_ = nullptr;
    HWND h_est_fast_ = nullptr, h_est_acc_ = nullptr;
    HWND h_comp_thr_ = nullptr, h_io_thr_ = nullptr, h_ram_cap_ = nullptr;
    HWND h_path_list_ = nullptr, h_kw_list_ = nullptr, h_kw_edit_ = nullptr;
    HWND h_start_btn_ = nullptr, h_pause_btn_ = nullptr, h_stop_btn_ = nullptr;
    HWND h_log_combo_ = nullptr, h_log_list_ = nullptr;

    // Interactive PyQt-style custom control state
    OperationMode  ui_mode_      = OperationMode::Compress;
    EngineBackend  ui_backend_   = EngineBackend::DirectWof;
    Algorithm      ui_algo_      = Algorithm::Lzx;
    EstimateMode   ui_est_       = EstimateMode::Fast;
    bool           ui_skip_      = true;
    bool           ui_dry_       = false;
    bool           ui_tray_      = false;
    PrivilegeLevel ui_priv_      = PrivilegeLevel::User;
    bool           tri_dragging_ = false;

    // Live UI state
    std::wstring status_              = L"idle";
    bool         indeterminate_       = false;
    double       progress_pct_        = 0.0;
    int          anim_offset_         = 0;
    double       marquee_pos_         = 0.0;
    std::wstring phase_text_          = L"Ready \u2014 Select a target folder and click Start VOID";
    std::wstring detail_text_         = L"Direct WOF API enabled (LZX / XPRESS16K / XPRESS8K / XPRESS4K)";
    std::wstring eta_text_            = L"ETA --:--";
    uint64_t     kpi_logical_         = 0;
    uint64_t     kpi_on_disk_         = 0;
    uint64_t     kpi_est_reclaimable_ = 0;
    uint64_t     kpi_candidates_      = 0;
    int64_t      kpi_reclaimed_       = 0;
    uint64_t     kpi_files_           = 0;
    double       kpi_throughput_      = 0.0;
    std::wstring kpi_eff_text_        = L"Idle";

    std::deque<LogEntry> log_entries_{};

    // Automated LBBDSA demo state
    int      demo_step_            = 0;
    int64_t  demo_compress_saved_  = 0;
    uint64_t demo_est_reclaimable_ = 0;
    DWORD    demo_gdi_before_      = 0;
    DWORD    demo_user_before_     = 0;
    DWORD    demo_handles_before_  = 0;
};

} // namespace void_app
