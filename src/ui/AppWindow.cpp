#include "AppWindow.h"
#include "BackgroundRenderer.h"
#include "EditorController.h"
#include "../platform/WinPlatform.h"

#include <RmlUi/Core.h>
#include <RmlUi/Debugger.h>
#include <RmlUi_Platform_SDL.h>
#include <RmlUi_Renderer_GL3.h>
#include <RmlUi_Include_GL3.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <memory>

namespace flux {

namespace {

void EnablePerMonitorDpiAwareness() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) return;
    using SetDpiCtxFn = BOOL(WINAPI*)(HANDLE);
    if (auto fn = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"))) {
        // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 == (HANDLE)-4
        if (fn(reinterpret_cast<HANDLE>(static_cast<intptr_t>(-4)))) return;
    }
    using SetDpiAwareFn = BOOL(WINAPI*)();
    if (auto fn = reinterpret_cast<SetDpiAwareFn>(GetProcAddress(user32, "SetProcessDPIAware"))) {
        fn();
    }
}

void ApplyNativeWindowTheme(HWND hwnd, bool light) {
    if (!hwnd) return;
    static const auto set_attribute = []() -> HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD) {
        // DWM is optional: keep native window controls on older Windows too.
        const HMODULE dwm = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return dwm ? reinterpret_cast<HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD)>(
                         GetProcAddress(dwm, "DwmSetWindowAttribute")) : nullptr;
    }();
    if (!set_attribute) return;

    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    const bool high_contrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
                               (contrast.dwFlags & HCF_HIGHCONTRASTON);
    const BOOL dark = !light && !high_contrast;
    if (FAILED(set_attribute(hwnd, 20, &dark, sizeof(dark))))
        set_attribute(hwnd, 19, &dark, sizeof(dark)); // Older Windows 10 builds.

    // Windows 11: blend the title bar into the toolbar, or use system colors in high contrast.
    constexpr COLORREF system_color = 0xffffffff;
    const COLORREF caption = dark ? RGB(16, 23, 35) : system_color;
    const COLORREF text = dark ? RGB(230, 237, 243) : system_color;
    set_attribute(hwnd, 35, &caption, sizeof(caption));
    set_attribute(hwnd, 36, &text, sizeof(text));
}

float QueryWindowDpiScale(SDL_Window* window) {
    SDL_SysWMinfo wm{};
    SDL_VERSION(&wm.version);
    if (SDL_GetWindowWMInfo(window, &wm)) {
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        if (user32) {
            using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
            if (auto fn = reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(user32, "GetDpiForWindow"))) {
                UINT dpi = fn(wm.info.win.window);
                if (dpi >= 96) {
                    return std::clamp(static_cast<float>(dpi) / 96.0f, 1.0f, 2.5f);
                }
            }
        }
    }
    return 1.0f;
}

class CountingSystemInterface : public SystemInterface_SDL {
public:
    int error_count = 0;

    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override {
        if (type == Rml::Log::LT_ERROR || type == Rml::Log::LT_ASSERT) {
            ++error_count;
            std::cerr << "[RmlUi ERROR] " << message << std::endl;
        } else if (type == Rml::Log::LT_WARNING) {
            std::cerr << "[RmlUi WARN] " << message << std::endl;
        }
        return true;
    }
};

} // namespace

AppWindow::~AppWindow() {
    Shutdown();
}

void AppWindow::LoadFonts() {
    namespace fs = std::filesystem;
    const std::string fonts_dir = "C:/Windows/Fonts";
    auto try_load = [&](const char* filename, bool fallback = false) {
        fs::path p = fs::path(fonts_dir) / filename;
        if (fs::exists(p)) {
            Rml::LoadFontFace(p.string(), fallback);
        }
    };

    try_load("segoeui.ttf");
    try_load("segoeuib.ttf");
    try_load("segoeuisb.ttf");
    try_load("segoeuii.ttf");
    try_load("consola.ttf");
    try_load("consolab.ttf");
    // Fallback for symbols / missing glyphs
    try_load("seguisym.ttf", true);
    try_load("arial.ttf", true);
}

void AppWindow::UpdateDpiScale(SDL_Window* window, Rml::Context* context) {
    if (!window || !context) return;
    float scale = QueryWindowDpiScale(window);
    int win_w = 0, win_h = 0, draw_w = 0, draw_h = 0;
    SDL_GetWindowSize(window, &win_w, &win_h);
    SDL_GL_GetDrawableSize(window, &draw_w, &draw_h);
    if (win_w > 0 && draw_w > win_w) {
        float ratio = static_cast<float>(draw_w) / static_cast<float>(win_w);
        scale = std::max(scale, std::clamp(ratio, 1.0f, 2.5f));
    }
    context->SetDensityIndependentPixelRatio(scale);
}

int AppWindow::Run(bool smoke_test) {
    EnablePerMonitorDpiAwareness();
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    SDL_SetHint(SDL_HINT_VIDEO_HIGHDPI_DISABLED, "0");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_EVENTS) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << std::endl;
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    SDL_Rect usable{0, 0, 1920, 1080};
    if (SDL_GetDisplayUsableBounds(0, &usable) != 0) {
        usable = {0, 0, 1920, 1080};
    }
    int init_w = std::clamp(usable.w * 88 / 100, 1100, 1920);
    int init_h = std::clamp(usable.h * 88 / 100, 700, 1080);

    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_HIDDEN;

    SDL_Window* window = SDL_CreateWindow(
        "FluxSAI — SmartAI Studio",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        init_w,
        init_h,
        flags);
    if (!window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << std::endl;
        SDL_Quit();
        return 1;
    }

    SDL_SetWindowMinimumSize(window, 1024, 660);

    // Set Win32 window icon from embedded resource
    HWND hwnd = nullptr;
    SDL_SysWMinfo wm{};
    SDL_VERSION(&wm.version);
    if (SDL_GetWindowWMInfo(window, &wm)) {
        hwnd = wm.info.win.window;
        HICON hicon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
        if (!hicon) hicon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), L"IDI_ICON1", IMAGE_ICON, 0, 0, LR_DEFAULTSIZE));
        if (hicon) {
            SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hicon));
            SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hicon));
        }
    }

    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    if (!gl_context) {
        std::cerr << "SDL_GL_CreateContext failed: " << SDL_GetError() << std::endl;
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_GL_MakeCurrent(window, gl_context);
    SDL_GL_SetSwapInterval(1);

    Rml::String gl_msg;
    if (!RmlGL3::Initialize(&gl_msg)) {
        std::cerr << "RmlGL3::Initialize failed: " << gl_msg << std::endl;
        SDL_GL_DeleteContext(gl_context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    auto sys_iface = std::make_unique<CountingSystemInterface>();
    sys_iface->SetWindow(window);
    auto render_iface = std::make_unique<RenderInterface_GL3>();

    Rml::SetSystemInterface(sys_iface.get());
    Rml::SetRenderInterface(render_iface.get());
    Rml::Initialise();

    LoadFonts();

    int win_w = init_w, win_h = init_h;
    SDL_GL_GetDrawableSize(window, &win_w, &win_h);
    render_iface->SetViewport(win_w, win_h);

    Rml::Context* context = Rml::CreateContext("main", Rml::Vector2i(win_w, win_h));
    if (!context) {
        std::cerr << "Failed to create RmlUi context" << std::endl;
        Rml::Shutdown();
        RmlGL3::Shutdown();
        SDL_GL_DeleteContext(gl_context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    UpdateDpiScale(window, context);

    bool is_fullscreen = false;
    auto toggle_fullscreen = [&]() {
        is_fullscreen = !is_fullscreen;
        if (is_fullscreen) {
            SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN_DESKTOP);
        } else {
            SDL_SetWindowFullscreen(window, 0);
            SDL_MaximizeWindow(window);
        }
    };

    BackgroundRenderer bg;
    bg.Initialize();

    std::string ui_root = (std::filesystem::path(GetExeDir()) / "ui").string();
    if (!std::filesystem::exists(ui_root)) {
        ui_root = "ui";
    }

    auto controller = std::make_unique<EditorController>(context, ui_root);
    controller->SetFullscreenHandler(toggle_fullscreen, [&]() { return is_fullscreen; });
    if (!controller->Initialize()) {
        std::cerr << "Failed to initialize EditorController (ui_root=" << ui_root << ")" << std::endl;
        controller.reset();
        bg.Shutdown();
        Rml::Shutdown();
        RmlGL3::Shutdown();
        SDL_GL_DeleteContext(gl_context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    bool light_theme = controller->IsLightTheme();
    ApplyNativeWindowTheme(hwnd, light_theme);
    if (!smoke_test) {
        SDL_MaximizeWindow(window);
        SDL_ShowWindow(window);
    }

    if (smoke_test) {
        auto render_frame = [&](float t) {
            controller->Tick();
            context->Update();
            bg.Render(win_w, win_h, t, controller->IsLightTheme(), controller->IsWelcomeView());
            render_iface->BeginFrame();
            context->Render();
            render_iface->EndFrame();
            SDL_GL_SwapWindow(window);
        };
        render_frame(0.1f);
        controller->RunSmokeExercise();
        render_frame(0.5f);

        int errs = sys_iface->error_count;
        std::cout << "Smoke test completed. RmlUi errors: " << errs << std::endl;

        controller.reset();
        bg.Shutdown();
        Rml::Shutdown();
        RmlGL3::Shutdown();
        SDL_GL_DeleteContext(gl_context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return errs == 0 ? 0 : 2;
    }

    bool running = true;
    uint64_t start_ticks = SDL_GetTicks64();

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                running = false;
                break;
            }
            if (ev.type == SDL_WINDOWEVENT) {
                if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                    ev.window.event == SDL_WINDOWEVENT_RESIZED ||
                    ev.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED) {
                    SDL_GL_GetDrawableSize(window, &win_w, &win_h);
                    render_iface->SetViewport(win_w, win_h);
                    context->SetDimensions(Rml::Vector2i(win_w, win_h));
                    UpdateDpiScale(window, context);
                }
            }
            if (ev.type == SDL_KEYDOWN) {
                if (ev.key.keysym.sym == SDLK_F11) {
                    toggle_fullscreen();
                    controller->RenderTopbarPublic();
                    continue;
                }
                bool ctrl = (ev.key.keysym.mod & KMOD_CTRL) != 0;
                bool shift = (ev.key.keysym.mod & KMOD_SHIFT) != 0;
                if (controller->HandleGlobalKey(ev.key.keysym.sym, ctrl, shift)) {
                    continue;
                }
            }
            RmlSDL::InputEventHandler(context, ev);
        }

        controller->Tick();
        if (const bool current = controller->IsLightTheme(); current != light_theme) {
            light_theme = current;
            ApplyNativeWindowTheme(hwnd, light_theme);
        }
        context->Update();

        float elapsed = static_cast<float>(SDL_GetTicks64() - start_ticks) / 1000.0f;
        bg.Render(win_w, win_h, elapsed, controller->IsLightTheme(), controller->IsWelcomeView());
        render_iface->BeginFrame();
        context->Render();
        render_iface->EndFrame();

        SDL_GL_SwapWindow(window);
    }

    controller.reset();
    bg.Shutdown();
    Rml::Shutdown();
    RmlGL3::Shutdown();
    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}

bool AppWindow::Init() { return true; }
void AppWindow::Shutdown() {}

} // namespace flux
