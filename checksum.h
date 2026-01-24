#pragma once
#include <array>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>

using Digest = std::array<uint8_t, 32>;
Digest hashFile(FILE* file, const std::function<void()>& tick = {});
Digest hashText(const std::string& text);
std::string hexDigest(const Digest& digest);
