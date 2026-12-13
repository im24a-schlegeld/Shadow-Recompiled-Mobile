#include "app.h"
#include <gpu/video.h>
#include <kernel/function.h>
#include <ui/game_window.h>
#include <os/process.h>
#include <user/config.h>
#include <audio/audio.h>
#include <volk.h>
#include <user/paths.h>
#include <user/registry.h>
#include <audio/driver/sdl3_driver.h>
#include <cpu/guest_thread.h>
#include <gpu/frame_pacing/timer_resolution.h>
#include <input/input.h>
#include <patches/multiplayer_mod_patches.h>
#include <misc/rich_presence/shadow_rpc.h>
#ifdef __ANDROID__
#include <os/android/touch_gamepad.h>
#include <patches/fps_patches.h>
#include <patches/prompt_patches.h>
#include <ui/options_menu.h>
#include <ui/achievement_menu.h>
#include <ui/message_window.h>
X86_EXTERN_FUNC(sub_28D950);
#endif

static std::thread::id g_mainThreadId = std::this_thread::get_id();

static void CloseAndSaveResources()
{
#ifndef __ANDROID__
	RichPresence::ShadowRpc::Stop();
#endif
	Video::Shutdown();
	AudioShutDown();
	Config::Save();
	TimerResolution::Release();
	if (m_TLS)
	{
		delete(m_TLS);
		m_TLS = nullptr;
	}
}

void App::Restart(std::vector<std::string> restartArgs)
{
	CloseAndSaveResources();
	os::process::StartProcess(os::process::GetExecutablePath(), restartArgs, os::process::GetWorkingDirectory());
	std::_Exit(0);
}

void App::Exit()
{
	CloseAndSaveResources();
	std::_Exit(0);
}

bool App::isInMainMenu() // 7 is library
{
	return s_gamemode == -1 || s_gamemode == 7;
}

bool Window_OnSDLEvent(void*, SDL_Event* event);

//main game loop
X86_FUNC_IMPL(__imp__sub_57630);
X86_OVERRIDE_FUNC(sub_57630)
{
	double targetFps = GetTargetFPS();
	if (targetFps >= FPS_MIN && targetFps < GetUnlockedFPS())
	{
		double targetDeltaTime = 1.0 / targetFps;

		auto frameTime_HHC = X86_LOAD_F32(0x541FA8);
		if (abs(frameTime_HHC - targetDeltaTime) < 0.00001)
			X86_STORE_F32(0x541FA8, targetDeltaTime);
	}

	App::s_deltaTime = X86_LOAD_F32(0x541FA8);
	App::s_time += App::s_deltaTime;
	App::s_gamemode = X86_LOAD_U32(0x5022A4);
	Video::BeginGameThreadProfiler();
	MultiplayerPatchesUpdate(ctx, base);
#ifdef __ANDROID__
	AndroidTouchGamepad::BeginFrame();
	if (App::isInMainMenu() && !MessageWindow::s_isVisible && !IsMessageBoxActive() &&
		!OptionsMenu::s_isVisible && !AchievementMenu::s_isVisible)
	{
		using namespace AndroidTouchGamepad;
		if (const auto tap = TakeTap(MenuScreen::StageSelect, 0))
		{
			const int column = *tap / 5;
			const int row = *tap % 5;
			const auto stage = GuestToHostFunction<int32_t>(ctx, sub_28D950, column, row, 0);
			if (stage >= 0)
			{
				X86_STORE_U32(0x5285E4, column);
				X86_STORE_U32(0x5285E8, row);
				X86_STORE_U8(0x5285EC, 0); // Story route connector selection.
				X86_STORE_U8(0x5285F4, 0); // Ending selection.
				PressMenuButton(SDL_GAMEPAD_BUTTON_SOUTH);
			}
		}
		else if (const auto tap = TakeTap(MenuScreen::Main, 0))
		{
			if (*tap < 0)
				PressMenuButton(SDL_GAMEPAD_BUTTON_NORTH);
			else
			{
				X86_STORE_U32(0x528508, *tap); // Main menu: 1P, 2P, Options.
				PressMenuButton(SDL_GAMEPAD_BUTTON_SOUTH);
			}
		}
		else if (const auto tap = TakeTap(MenuScreen::Main, 1))
		{
			X86_STORE_U32(0x52850C, *tap); // 1P menu: Story, Select, Expert.
			PressMenuButton(SDL_GAMEPAD_BUTTON_SOUTH);
		}
	}
#endif
	__imp__sub_57630(ctx, base);
#ifdef __ANDROID__
	using namespace AndroidTouchGamepad;
	Mode mode = Mode::Gameplay;
	if (X86_LOAD_U32(0x541808) || IsEventPlaying()) // Guest movie manager.
		mode = Mode::Cinematic;
	else if (X86_LOAD_U8(0x54DD44)) // Frame limiter is suspended while loading.
		mode = Mode::Hidden;
	else if (App::isInMainMenu())
		mode = Mode::LegacyMenu;

	if (OptionsMenu::s_isVisible || AchievementMenu::s_isVisible || MessageWindow::s_isVisible)
	{
		SetFrameMode(Mode::Menu);
		if (MessageWindow::s_isVisible)
			RestrictTapTargets(MenuScreen::Dialog);
		else if (OptionsMenu::s_isVisible)
			RestrictTapTargets(MenuScreen::Options);
		else
			RestrictTapTargets(MenuScreen::Achievements);
	}
	EndFrame(mode);
#endif
	Video::EndGameThreadProfiler();
	//std::this_thread::sleep_for(std::chrono::milliseconds(16));

}

//init
X86_FUNC_IMPL(__imp__sub_11AD0);
X86_OVERRIDE_FUNC(sub_11AD0)
{
	App::s_isInit = true;
	App::s_language = Config::Language;
	App::s_voiceLanguage = Config::VoiceLanguage;

	Registry::Save();

	__imp__sub_11AD0(ctx, base);
}

//Set Voice Language
X86_FUNC_IMPL(__imp__sub_55BE0);
X86_OVERRIDE_FUNC(sub_55BE0)
{
	__imp__sub_55BE0(ctx, base);

	X86_STORE_U32(0x54DD8C, (uint32_t)Config::VoiceLanguage.Value);
}

std::atomic<bool> shouldQuit = false; 

// We need to call SDL_PumpEvents and SDL_FlushEvents in the Main Thread of our program in a function that run every frames.
// If we don't, the game window will act unresponsive, preventing resizing, closing, etc to work.
// unfortunately Shadow immediately create a new thread in the entry point function and move on
// So we do a mid asm hook in the entry point function and put our loop there instead
void UpdateSDLEventsMidAsmHook(X86Context& __restrict ctx, uint8_t* base)
{
	SDL_Event event;
	while (!shouldQuit)
	{
		// fix unresponsive window
		if (std::this_thread::get_id() == g_mainThreadId)
		{
			MainThreadDispatcher::Get().Flush(); // This runs the callbacks needed from user's config
			SDL_PumpEvents();
			SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
			GameWindow::Update();
			input::Update();
		}

		SDL_WaitEventTimeout(&event, 8);
	}
}
