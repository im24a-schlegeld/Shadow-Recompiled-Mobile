#pragma once

#include <cstdint>
#include <span>
#include <vector>

// Devices with bufferDeviceAddress but without shaderInt64 can use a pair of
// 32-bit words as the address operand of OpBitcast.
bool LowerSpirvBufferAddresses(std::span<const uint32_t> input, std::vector<uint32_t>& output);
