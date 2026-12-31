// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#pragma once
#include <filesystem>
#include <format>
#include <string_view>
namespace ferrum::log {
void open(const std::filesystem::path& file);
void write(std::string_view message);
template <typename... Args>
void info(std::format_string<Args...> format, Args&&... args) {
    write(std::format(format, std::forward<Args>(args)...));
}
}
