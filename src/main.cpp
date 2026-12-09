#include "void_gui.hpp"

#include <commctrl.h>
#include <objbase.h>
#include <shellapi.h>

#include <string>

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC  = ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES;
    InitCommonControlsEx(&icc);

    Gdiplus::GdiplusStartupInput gdip_in{};
    ULONG_PTR                    gdip_tok = 0;
    Gdiplus::GdiplusStartup(&gdip_tok, &gdip_in, nullptr);

    void_app::DemoConfig                   demo{};
    std::optional<void_app::PrivilegeLevel> startup_priv{};
    int                                    argc = 0;
    LPWSTR*                                argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            std::wstring_view arg(argv[i]);
            if (arg == L"--self-test") {
                const auto m = void_app::detect_machine_info();
                LocalFree(argv);
                Gdiplus::GdiplusShutdown(gdip_tok);
                CoUninitialize();
                return (m.cpu_count > 0 && m.total_ram_mb > 0) ? 0 : 2;
            }
            if (arg == L"--lbbdsa-demo" && i + 2 < argc) {
                demo.enabled     = true;
                demo.target_dir  = argv[++i];
                demo.report_path = argv[++i];
            } else if (arg == L"--privilege" && i + 1 < argc) {
                auto v = void_app::to_lower_str(argv[++i]);
                if (v == L"system") {
                    startup_priv = void_app::PrivilegeLevel::System;
                } else if (v == L"trustedinstaller" || v == L"ti") {
                    startup_priv = void_app::PrivilegeLevel::TrustedInstaller;
                } else {
                    startup_priv = void_app::PrivilegeLevel::User;
                }
            }
        }
        LocalFree(argv);
    }

    int rc = 0;
    {
        void_app::VoidMainWindow app(hInstance, std::move(demo), startup_priv);
        rc = app.run(nCmdShow);
    }

    Gdiplus::GdiplusShutdown(gdip_tok);
    CoUninitialize();
    return rc;
}
