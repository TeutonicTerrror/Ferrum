// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <string_view>
namespace ferrum::memory {
template <typename T>
T& at(void* base, std::size_t offset) {
    return *reinterpret_cast<T*>(static_cast<std::byte*>(base) + offset);
}
template <typename Result, typename... Args>
Result callVirtual(void* object, std::size_t index, Args... args) {
    return (*static_cast<Result (***)(void*, Args...)>(object))[index](object, args...);
}
void* allocate(std::size_t size);
void release(void* block);
bool readable(const void* address, std::size_t size);
std::byte* find(std::string_view pattern, bool unique);
std::byte* findUnique(std::string_view pattern);
void patch(std::byte* target, const std::byte* bytes, std::size_t size);
std::byte* relative(std::byte* instruction, std::size_t operand);
bool hook(void* target, void* detour, void** original);
void releaseHooks();
}
