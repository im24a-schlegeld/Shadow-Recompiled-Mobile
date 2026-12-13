#include <stdafx.h>
#include <android/log.h>
#include <os/logger.h>
#include <os/media.h>
#include <os/process.h>
#include <user/paths.h>

std::filesystem::path os::process::GetExecutablePath()
{
    return {};
}

std::filesystem::path os::process::GetExecutableRoot()
{
    return GetUserPath();
}

std::filesystem::path os::process::GetWorkingDirectory()
{
    std::error_code error;
    return std::filesystem::current_path(error);
}

bool os::process::SetWorkingDirectory(const std::filesystem::path& path)
{
    std::error_code error;
    std::filesystem::current_path(path, error);
    return !error;
}

bool os::process::StartProcess(const std::filesystem::path&, const std::vector<std::string>&, std::filesystem::path)
{
    return false;
}

void os::process::CheckConsole()
{
    g_consoleVisible = true;
}

void os::process::ShowConsole()
{
    g_consoleVisible = true;
}

void os::logger::Init()
{
}

void os::logger::Log(std::string_view message, ELogType type, const char* function)
{
    const int priority = type == ELogType::Error ? ANDROID_LOG_ERROR
        : type == ELogType::Warning ? ANDROID_LOG_WARN : ANDROID_LOG_INFO;
    const auto text = function ? fmt::format("[{}] {}", function, message) : std::string(message);
    __android_log_write(priority, "ShadowRecomp", text.c_str());
}

void os::logger::LogFile(std::string_view message, const std::filesystem::path& path)
{
    Log(fmt::format("{} '{}'...", message, path.string()));
}

bool os::media::IsExternalMediaPlaying()
{
    return false;
}

bool os::media::IsSupported()
{
    return false;
}
