// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include <windows.h>
#include <tlhelp32.h>
#include <winternl.h>
#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <string>
namespace {
std::wstring baseName(const std::wstring& path) {
    const size_t cut = path.find_last_of(L"\\/");
    return cut == std::wstring::npos ? path : path.substr(cut + 1);
}
std::wstring imageName(HANDLE process) {
    PROCESS_BASIC_INFORMATION info{};
    PEB peb{};
    RTL_USER_PROCESS_PARAMETERS parameters{};
    wchar_t path[1024]{};
    if (NtQueryInformationProcess(process, ProcessBasicInformation, &info, sizeof(info), nullptr) != 0) return {};
    if (!ReadProcessMemory(process, info.PebBaseAddress, &peb, sizeof(peb), nullptr)) return {};
    if (!ReadProcessMemory(process, peb.ProcessParameters, &parameters, sizeof(parameters), nullptr)) return {};
    const size_t bytes = std::min<size_t>(parameters.ImagePathName.Length, sizeof(path) - sizeof(wchar_t));
    if (!ReadProcessMemory(process, parameters.ImagePathName.Buffer, path, bytes, nullptr)) return {};
    return baseName(path);
}
DWORD findProcess(const wchar_t* name) {
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{};
    DWORD found = 0;
    if (snapshot == INVALID_HANDLE_VALUE) return 0;
    entry.dwSize = sizeof(entry);
    for (BOOL more = Process32FirstW(snapshot, &entry); more && !found; more = Process32NextW(snapshot, &entry)) {
        if (_wcsicmp(entry.szExeFile, name) == 0) {
            found = entry.th32ProcessID;
            continue;
        }
        if (entry.szExeFile[0]) continue;
        const HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, entry.th32ProcessID);
        if (!process) continue;
        if (_wcsicmp(imageName(process).c_str(), name) == 0) found = entry.th32ProcessID;
        CloseHandle(process);
    }
    CloseHandle(snapshot);
    return found;
}
int fail(int code, const char* step) {
    std::fprintf(stderr, "ferrum-injector: %s failed (%lu)\n", step, GetLastError());
    return code;
}
}
int wmain(int argc, wchar_t** argv) {
    if (argc != 3) {
        std::fputs("usage: ferrum-injector <process.exe> <library.dll>\n", stderr);
        return 2;
    }
    const DWORD pid = findProcess(argv[1]);
    const size_t bytes = (std::wcslen(argv[2]) + 1) * sizeof(wchar_t);
    DWORD module = 0;
    if (!pid) return fail(3, "finding the game");
    const HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!process) return fail(4, "opening the game");
    void* remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote || !WriteProcessMemory(process, remote, argv[2], bytes, nullptr)) return fail(5, "writing the library path");
    const auto entry = reinterpret_cast<LPTHREAD_START_ROUTINE>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW")));
    const HANDLE thread = CreateRemoteThread(process, nullptr, 0, entry, remote, 0, nullptr);
    if (!thread) return fail(6, "starting the loader");
    if (WaitForSingleObject(thread, 20000) != WAIT_OBJECT_0) return fail(8, "waiting for the loader");
    GetExitCodeThread(thread, &module);
    VirtualFreeEx(process, remote, 0, MEM_RELEASE);
    CloseHandle(thread);
    CloseHandle(process);
    if (!module) return fail(7, "loading the library");
    std::fprintf(stderr, "ferrum-injector: loaded into process %lu\n", pid);
    return 0;
}
