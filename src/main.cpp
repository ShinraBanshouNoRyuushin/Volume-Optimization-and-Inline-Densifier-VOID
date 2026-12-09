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

    void_app::DemoConfig demo{};
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            std::wstring_view arg(argv[i]);
            if (arg == L"--self-test") {
                const auto m = void_app::detect_machine_info();
                LocalFree(argv);
                CoUninitialize();
                return (m.cpu_count > 0 && m.total_ram_mb > 0) ? 0 : 2;
            }
            if (arg == L"--lbbdsa-demo" && i + 2 < argc) {
                demo.enabled     = true;
                demo.target_dir  = argv[++i];
                demo.report_path = argv[++i];
            }
        }
        LocalFree(argv);
    }

    void_app::VoidMainWindow app(hInstance, std::move(demo));
    const int rc = app.run(nCmdShow);
    CoUninitialize();
    return rc;
}
