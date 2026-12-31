// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "crash.hpp"
#include <windows.h>
#include <atomic>
#include <cstdio>
namespace ferrum::crash {
namespace {
constexpr int reports = 3;
constexpr int depth = 24;

wchar_t target[1024]{};
std::atomic<int> written = 0;

void describe(HANDLE output, DWORD64 address) {
    char line[512]{};
    char path[MAX_PATH]{};
    HMODULE owner = nullptr;
    DWORD used = 0;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(address), &owner);
    if (owner) GetModuleFileNameA(owner, path, MAX_PATH);
    const char* name = path;
    for (const char* letter = path; *letter; ++letter) {
        if (*letter == '\\') name = letter + 1;
    }
    const int length = std::snprintf(line, sizeof(line), "    %s+0x%llx\r\n", owner ? name : "unknown", static_cast<unsigned long long>(address - reinterpret_cast<DWORD64>(owner)));
    WriteFile(output, line, static_cast<DWORD>(length), &used, nullptr);
}
LONG CALLBACK handle(EXCEPTION_POINTERS* details) {
    const EXCEPTION_RECORD& record = *details->ExceptionRecord;
    if (record.ExceptionCode != EXCEPTION_ACCESS_VIOLATION || written.fetch_add(1) >= reports) return EXCEPTION_CONTINUE_SEARCH;
    const HANDLE output = CreateFileW(target, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output == INVALID_HANDLE_VALUE) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT context = *details->ContextRecord;
    char line[128]{};
    DWORD used = 0;
    const int length = std::snprintf(line, sizeof(line), "Memory fault at %p, thread %lu\r\n", reinterpret_cast<void*>(record.ExceptionInformation[1]), GetCurrentThreadId());
    WriteFile(output, line, static_cast<DWORD>(length), &used, nullptr);
    for (int frame = 0; frame < depth && context.Rip; ++frame) {
        DWORD64 image = 0;
        DWORD64 establisher = 0;
        void* data = nullptr;
        describe(output, context.Rip);
        auto* function = RtlLookupFunctionEntry(context.Rip, &image, nullptr);
        if (function) {
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, context.Rip, function, &context, &data, &establisher, nullptr);
        } else {
            context.Rip = *reinterpret_cast<DWORD64*>(context.Rsp);
            context.Rsp += 8;
        }
    }
    CloseHandle(output);
    return EXCEPTION_CONTINUE_SEARCH;
}
}
void watch(const std::filesystem::path& file) {
    std::error_code error;
    std::filesystem::remove(file, error);
    file.wstring().copy(target, 1023);
    AddVectoredExceptionHandler(1, handle);
}
}
