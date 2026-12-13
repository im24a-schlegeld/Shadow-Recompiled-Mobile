#pragma once

#include <plume_render_interface.h>

#ifdef __ANDROID__
std::unique_ptr<plume::RenderShader> CreateGameShader(plume::RenderDevice* device,
    const void* data, size_t size, const char* entry, plume::RenderShaderFormat format);
#else
inline std::unique_ptr<plume::RenderShader> CreateGameShader(plume::RenderDevice* device,
    const void* data, size_t size, const char* entry, plume::RenderShaderFormat format)
{
    return device->createShader(data, size, entry, format);
}
#endif
