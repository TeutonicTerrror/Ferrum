// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "log.hpp"
#include <windows.h>
#include <fstream>
#include <mutex>
namespace ferrum::log {
namespace {
std::ofstream stream;
std::mutex guard;
}
void open(const std::filesystem::path& file) {
    stream.open(file, std::ios::trunc);
}
void write(std::string_view message) {
    const std::scoped_lock lock(guard);
    SYSTEMTIME now{};
    GetLocalTime(&now);
    stream << std::format("{:02}:{:02}:{:02}.{:03} ", now.wHour, now.wMinute, now.wSecond, now.wMilliseconds) << message << std::endl;
}
}
