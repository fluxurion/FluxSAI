#pragma once

#include <string>

struct SDL_Window;
namespace Rml { class Context; class ElementDocument; }

namespace flux {

class EditorController;

class AppWindow {
public:
    AppWindow() = default;
    ~AppWindow();

    int Run(bool smoke_test);

private:
    bool Init();
    void Shutdown();
    void LoadFonts();
    void UpdateDpiScale(SDL_Window* window, Rml::Context* context);
};

} // namespace flux
