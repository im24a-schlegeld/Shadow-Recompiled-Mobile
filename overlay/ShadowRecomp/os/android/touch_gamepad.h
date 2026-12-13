#pragma once
#include <SDL3/SDL_joystick.h>
#include <SDL3/SDL_gamepad.h>
#include <array>
#include <optional>

namespace AndroidTouchGamepad
{
    // Ordinals are shared with TouchControls.Mode.
    enum class Mode : int { Hidden, Cinematic, Title, Menu, LegacyMenu, StageSelect, Gameplay, GameData };

    enum class MenuScreen { Main, StageSelect, Pause, Options, Achievements, Dialog };

    void SetTapViewport(float width, float height, float viewportWidth, float viewportHeight);
    void RegisterTapTarget(MenuScreen screen, uint32_t owner, int choice,
        float left, float top, float right, float bottom);
    void RestrictTapTargets(MenuScreen screen);
    std::optional<int> TakeTap(MenuScreen screen, uint32_t owner);
    void PressMenuButton(SDL_GamepadButton button);
    void RegisterGuestMenuTarget(MenuScreen screen, uint32_t owner, int choice, float left, float top, float right, float bottom);

    void BeginFrame();
    void SetFrameMode(Mode mode);
    void EndFrame(Mode fallback);
    bool TakeGameDataExit();
    bool Owns(SDL_JoystickID id);
    void Update();

    bool ReadState(
        Uint32& buttons,
        std::array<Sint16, SDL_GAMEPAD_AXIS_COUNT>& axes);
}
