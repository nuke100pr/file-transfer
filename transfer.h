#pragma once
#include <filesystem>
#include <string>

void receive();
void sendFile(const std::string& ip, const std::string& code, const std::filesystem::path& path);
