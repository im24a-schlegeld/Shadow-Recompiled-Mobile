#include <stdafx.h>
#include <jni.h>
#include <chrono>
#include <utility>
#include <vector>
#include "touch_gamepad.h"

namespace
{
    struct TouchState
    {
        bool enabled = false;
        Uint32 buttons{};
        std::array<Sint16, SDL_GAMEPAD_AXIS_COUNT> axes{
            0, 0, 0, 0, SDL_JOYSTICK_AXIS_MIN, SDL_JOYSTICK_AXIS_MIN
        };
    };

    std::mutex stateMutex;
    TouchState pendingState;
    Uint32 latchedButtons{};
    bool gameDataExitRequested{};
    constexpr Uint32 yButton = 1u << SDL_GAMEPAD_BUTTON_NORTH;
    std::chrono::steady_clock::time_point lastPress{};
    SDL_Joystick* joystick{};
    std::atomic<SDL_JoystickID> joystickId{};
    bool attachAttempted{};
    AndroidTouchGamepad::Mode frameMode{};
    std::atomic<AndroidTouchGamepad::Mode> activeMode{};
    struct CameraPulse
    {
        Sint16 x{}, y{};
        std::chrono::steady_clock::time_point until{};
    };

    CameraPulse camera;

    struct TapTarget
    {
        AndroidTouchGamepad::MenuScreen screen;
        uint32_t owner;
        int choice;
        float left, top, right, bottom;
    };

    std::vector<TapTarget> frameTargets, presentedTargets;
    std::optional<TapTarget> pendingTap;
    std::chrono::steady_clock::time_point tapTime{};
    float surfaceWidth{}, surfaceHeight{}, offsetX{}, offsetY{};

    void SampleCamera(std::array<Sint16, SDL_GAMEPAD_AXIS_COUNT>& axes)
    {
        const bool active = std::chrono::steady_clock::now() < camera.until;
        axes[SDL_GAMEPAD_AXIS_RIGHTX] = active ? camera.x : 0;
        axes[SDL_GAMEPAD_AXIS_RIGHTY] = active ? camera.y : 0;
    }

    bool Attach()
    {
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.vendor_id = 0x045e;
        desc.product_id = 0x028e;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1u;
        desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1u;
        desc.name = "Shadow Recompiled Touch Controls";

        const auto id = SDL_AttachVirtualJoystick(&desc);
        if (!id)
            return false;

        joystick = SDL_OpenJoystick(id);
        if (!joystick)
        {
            SDL_DetachVirtualJoystick(id);
            return false;
        }

        joystickId.store(id, std::memory_order_relaxed);
        return true;
    }
}

void AndroidTouchGamepad::BeginFrame()
{
    frameMode = Mode::Hidden;
    frameTargets.clear();
}

void AndroidTouchGamepad::SetTapViewport(
    float width, float height, float viewportWidth, float viewportHeight)
{
    surfaceWidth = width;
    surfaceHeight = height;
    offsetX = (width - viewportWidth) * 0.5f;
    offsetY = (height - viewportHeight) * 0.5f;
}

void AndroidTouchGamepad::RegisterTapTarget(MenuScreen screen, uint32_t owner, int choice,
    float left, float top, float right, float bottom)
{
    if (surfaceWidth <= 0 || surfaceHeight <= 0 || !(left < right && top < bottom))
        return;

    frameTargets.push_back({screen, owner, choice,
        (left + offsetX) / surfaceWidth, (top + offsetY) / surfaceHeight,
        (right + offsetX) / surfaceWidth, (bottom + offsetY) / surfaceHeight});
}

void AndroidTouchGamepad::RestrictTapTargets(MenuScreen screen)
{
    std::erase_if(frameTargets, [screen](const TapTarget& target) { return target.screen != screen; });
}

std::optional<int> AndroidTouchGamepad::TakeTap(MenuScreen screen, uint32_t owner)
{
    std::lock_guard lock(stateMutex);
    if (!pendingTap || pendingTap->screen != screen || pendingTap->owner != owner)
        return {};

    const auto tapped = std::exchange(pendingTap, std::nullopt);
    if (std::chrono::steady_clock::now() - tapTime > std::chrono::milliseconds(250))
        return {};

    return tapped->choice;
}

void AndroidTouchGamepad::PressMenuButton(SDL_GamepadButton button)
{
    std::lock_guard lock(stateMutex);
    if (pendingState.enabled)
    {
        latchedButtons |= 1u << button;
        lastPress = std::chrono::steady_clock::now();
    }
}

void AndroidTouchGamepad::RegisterGuestMenuTarget(MenuScreen screen, uint32_t owner, int choice,
    float left, float top, float right, float bottom)
{
    const float viewportWidth = surfaceWidth - 2.f * offsetX;
    const float viewportHeight = surfaceHeight - 2.f * offsetY;
    RegisterTapTarget(screen, owner, choice,
        left * viewportWidth, top * viewportHeight, right * viewportWidth, bottom * viewportHeight);
}

extern "C" JNIEXPORT void JNICALL
Java_io_github_foxworkshop_shadowrecomp_TouchControls_tapMenu(JNIEnv*, jclass, jfloat x, jfloat y)
{
    std::lock_guard lock(stateMutex);
    if (!pendingState.enabled)
        return;

    // Later controls can overlap earlier decorative rows or tabs.
    for (auto it = presentedTargets.rbegin(); it != presentedTargets.rend(); ++it)
    {
        if (x >= it->left && x <= it->right && y >= it->top && y <= it->bottom)
        {
            pendingTap = *it;
            tapTime = std::chrono::steady_clock::now();
            break;
        }
    }
}

void AndroidTouchGamepad::SetFrameMode(Mode mode)
{
    // A Game Data prompt takes precedence over the parent menu and generic modal handling.
    if (frameMode != Mode::GameData)
        frameMode = mode;
}

void AndroidTouchGamepad::EndFrame(Mode fallback)
{
    const auto mode = frameMode == Mode::Hidden ? fallback : frameMode;
    const auto previous = activeMode.exchange(mode, std::memory_order_relaxed);
    std::lock_guard lock(stateMutex);
    if (mode != Mode::Gameplay && mode != Mode::Hidden && mode != Mode::Cinematic)
        presentedTargets.swap(frameTargets);
    else
        presentedTargets.clear();

    if (previous != mode)
    {
        pendingTap.reset();
        latchedButtons = 0;
        gameDataExitRequested = false;
        pendingState.buttons = 0;
        pendingState.axes = TouchState{}.axes;
        camera = {};
        SDL_Log("Shadow touch mode %d", int(mode));
    }
}

extern "C" JNIEXPORT jint JNICALL
Java_io_github_foxworkshop_shadowrecomp_TouchControls_getMode(JNIEnv*, jclass)
{
    return static_cast<jint>(activeMode.load(std::memory_order_relaxed));
}

extern "C" JNIEXPORT void JNICALL
Java_io_github_foxworkshop_shadowrecomp_TouchControls_addCameraSwipe(
    JNIEnv*, jclass, jfloat dx, jfloat dy)
{
    std::lock_guard lock(stateMutex);
    if (!pendingState.enabled ||
        activeMode.load(std::memory_order_relaxed) != AndroidTouchGamepad::Mode::Gameplay)
        return;

    const float distance = std::hypot(dx, dy);
    if (distance < 0.012f)
        return;

    const auto now = std::chrono::steady_clock::now();
    // Keep fast, short gestures through asynchronous XInput sampling. Direction comes
    // from the latest motion, so resting or reversing the finger never holds the old axis.
    const float strength = std::clamp(0.74f + distance * 0.30f, 0.74f, 1.f);
    const float gain = SDL_JOYSTICK_AXIS_MAX * strength / distance;
    const auto duration = std::chrono::milliseconds(40 + int(std::min(distance, 1.f) * 35));
    camera = { static_cast<Sint16>(dx * gain), static_cast<Sint16>(dy * gain), now + duration };
}

// SHADOW_TOUCH_DIRECT
bool AndroidTouchGamepad::ReadState(
    Uint32& buttons,
    std::array<Sint16, SDL_GAMEPAD_AXIS_COUNT>& axes)
{
    std::lock_guard lock(stateMutex);

    if (!pendingState.enabled)
        return false;

    if (std::chrono::steady_clock::now() - lastPress >
        std::chrono::milliseconds(200))
        latchedButtons = 0;

    buttons = pendingState.buttons | latchedButtons;
    axes = pendingState.axes;
    SampleCamera(axes);
    latchedButtons = 0;

    return true;
}

bool AndroidTouchGamepad::TakeGameDataExit()
{
    std::lock_guard lock(stateMutex);
    return std::exchange(gameDataExitRequested, false);
}

bool AndroidTouchGamepad::Owns(SDL_JoystickID id)
{
    return id != 0 && joystickId.load(std::memory_order_relaxed) == id;
}

void AndroidTouchGamepad::Update()
{
    TouchState state;
    {
        std::lock_guard lock(stateMutex);
        state = pendingState;
        SampleCamera(state.axes);
    }

    if (!state.enabled)
    {
        attachAttempted = false;
        if (joystick)
        {
            SDL_CloseJoystick(joystick);
            joystick = nullptr;
            SDL_DetachVirtualJoystick(joystickId.exchange(0, std::memory_order_relaxed));
        }
        return;
    }

    if (!joystick && !attachAttempted)
    {
        attachAttempted = true;
        if (!Attach())
            SDL_LogError(SDL_LOG_CATEGORY_INPUT, "Could not attach the touch gamepad: %s", SDL_GetError());
    }

    if (!joystick)
        return;

    for (int axis = 0; axis < SDL_GAMEPAD_AXIS_COUNT; ++axis)
        SDL_SetJoystickVirtualAxis(joystick, axis, state.axes[axis]);

    for (int button = 0; button < SDL_GAMEPAD_BUTTON_COUNT; ++button)
        SDL_SetJoystickVirtualButton(joystick, button, (state.buttons & (1u << button)) != 0);

    SDL_UpdateJoysticks();
}

extern "C" JNIEXPORT void JNICALL
Java_io_github_foxworkshop_shadowrecomp_TouchControls_setGamepadState(
    JNIEnv*, jclass, jboolean enabled, jint buttons, jint leftX, jint leftY)
{
    constexpr Uint32 leftTrigger = 1u << 27;
    constexpr Uint32 rightTrigger = 1u << 28;
    std::lock_guard lock(stateMutex);
    const Uint32 newButtons = static_cast<Uint32>(buttons);

    if (!enabled)
    {
        pendingTap.reset();
        latchedButtons = 0;
        gameDataExitRequested = false;
        camera = {};
        pendingState.axes = TouchState{}.axes;
    }
    else
    {
        const auto now = std::chrono::steady_clock::now();

        if (now - lastPress > std::chrono::milliseconds(200))
            latchedButtons = 0;

        const Uint32 pressed = newButtons & ~pendingState.buttons;

        if (pressed)
        {
            if ((pressed & yButton) && activeMode.load(std::memory_order_relaxed) ==
                AndroidTouchGamepad::Mode::GameData)
                gameDataExitRequested = true;
            latchedButtons |= pressed;
            lastPress = now;
        }
    }

    if (pendingState.buttons != newButtons ||
        pendingState.enabled != bool(enabled))
    {
        SDL_Log("SHADOW_TOUCH JNI enabled=%d buttons=%08X",
            int(enabled), unsigned(newButtons));
    }

    pendingState.enabled = enabled;
    pendingState.buttons = static_cast<Uint32>(buttons);
    pendingState.axes[SDL_GAMEPAD_AXIS_LEFTX] = static_cast<Sint16>(leftX);
    pendingState.axes[SDL_GAMEPAD_AXIS_LEFTY] = static_cast<Sint16>(leftY);
    pendingState.axes[SDL_GAMEPAD_AXIS_LEFT_TRIGGER] =
        (buttons & leftTrigger) ? SDL_JOYSTICK_AXIS_MAX : SDL_JOYSTICK_AXIS_MIN;
    pendingState.axes[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER] =
        (buttons & rightTrigger) ? SDL_JOYSTICK_AXIS_MAX : SDL_JOYSTICK_AXIS_MIN;
}
