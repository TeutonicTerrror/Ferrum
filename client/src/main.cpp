// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "crash.hpp"
#include "game.hpp"
#include "log.hpp"
#include "modules.hpp"
#include "renderer.hpp"
#include <windows.h>
namespace {
DWORD WINAPI begin(void* library) {
    wchar_t path[1024]{};
    GetModuleFileNameW(static_cast<HMODULE>(library), path, 1024);
    const std::filesystem::path folder = std::filesystem::path(path).parent_path();
    ferrum::log::open(folder / "ferrum.log");
    ferrum::log::info("Ferrum Client 0.1.0");
    ferrum::crash::watch(folder / "ferrum-crash.log");
    ferrum::loadConfig(folder / "ferrum.conf");
    ferrum::game::install();
    ferrum::renderer::install();
    return 0;
}
}
BOOL WINAPI DllMain(HINSTANCE library, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(library);
        if (const HANDLE thread = CreateThread(nullptr, 0, begin, library, 0, nullptr)) CloseHandle(thread);
    }
    return TRUE;
}
