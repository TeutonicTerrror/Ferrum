// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "memory.hpp"
#include <MinHook.h>
#include <emmintrin.h>
#include <bit>
#include <cstring>
#include <span>
#include <vector>
namespace ferrum::memory {
namespace {
struct Pattern {
    std::vector<int> bytes;
    std::size_t first = 0;
    std::size_t last = 0;
};
int hexDigit(char character) {
    if (character >= '0' && character <= '9') return character - '0';
    return character - 'A' + 10;
}
Pattern parse(std::string_view text) {
    Pattern pattern;
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] == ' ') continue;
        if (text[index] == '?') {
            pattern.bytes.push_back(-1);
            continue;
        }
        pattern.bytes.push_back(hexDigit(text[index]) * 16 + hexDigit(text[index + 1]));
        ++index;
    }
    while (pattern.bytes[pattern.first] < 0) ++pattern.first;
    pattern.last = pattern.bytes.size() - 1;
    while (pattern.bytes[pattern.last] < 0) --pattern.last;
    return pattern;
}
bool matches(const std::byte* address, const Pattern& pattern) {
    for (std::size_t index = 0; index < pattern.bytes.size(); ++index) {
        if (pattern.bytes[index] >= 0 && address[index] != static_cast<std::byte>(pattern.bytes[index])) return false;
    }
    return true;
}
std::span<std::byte> codeSection() {
    auto* image = reinterpret_cast<std::byte*>(GetModuleHandleW(nullptr));
    const auto* headers = reinterpret_cast<IMAGE_NT_HEADERS64*>(image + reinterpret_cast<IMAGE_DOS_HEADER*>(image)->e_lfanew);
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(headers);
    for (int index = 0; index < headers->FileHeader.NumberOfSections; ++index) {
        if (std::memcmp(section[index].Name, ".text", 6) == 0) return {image + section[index].VirtualAddress, section[index].Misc.VirtualSize};
    }
    return {};
}
std::byte** gameHeap() {
    static std::byte** heap = reinterpret_cast<std::byte**>(relative(find("56 48 83 EC ? 48 89 CE 48 8B 0D ? ? ? ? 48 8B 01", false), 11));
    return heap && *heap ? heap : nullptr;
}
}
void* allocate(std::size_t size) {
    std::byte** heap = gameHeap();
    return heap ? callVirtual<void*>(*heap, 1, size) : nullptr;
}
void release(void* block) {
    std::byte** heap = gameHeap();
    if (heap && block) callVirtual<void>(*heap, 2, block);
}
bool readable(const void* address, std::size_t size) {
    MEMORY_BASIC_INFORMATION info{};
    if (reinterpret_cast<std::uintptr_t>(address) < 0x10000) return false;
    if (!VirtualQuery(address, &info, sizeof(info)) || info.State != MEM_COMMIT) return false;
    if (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    return static_cast<const std::byte*>(address) + size <= static_cast<std::byte*>(info.BaseAddress) + info.RegionSize;
}
std::byte* find(std::string_view text, bool unique) {
    const Pattern pattern = parse(text);
    const std::span<std::byte> code = codeSection();
    const __m128i first = _mm_set1_epi8(static_cast<char>(pattern.bytes[pattern.first]));
    const __m128i last = _mm_set1_epi8(static_cast<char>(pattern.bytes[pattern.last]));
    std::byte* found = nullptr;
    if (code.size() < pattern.bytes.size() + 16) return nullptr;
    const std::size_t end = code.size() - pattern.bytes.size() - 16;
    for (std::size_t offset = 0; offset < end; offset += 16) {
        const __m128i heads = _mm_loadu_si128(reinterpret_cast<const __m128i*>(code.data() + offset + pattern.first));
        const __m128i tails = _mm_loadu_si128(reinterpret_cast<const __m128i*>(code.data() + offset + pattern.last));
        unsigned mask = static_cast<unsigned>(_mm_movemask_epi8(_mm_and_si128(_mm_cmpeq_epi8(heads, first), _mm_cmpeq_epi8(tails, last))));
        for (; mask; mask &= mask - 1) {
            std::byte* candidate = code.data() + offset + std::countr_zero(mask);
            if (!matches(candidate, pattern)) continue;
            if (!unique) return candidate;
            if (found) return nullptr;
            found = candidate;
        }
    }
    return found;
}
std::byte* findUnique(std::string_view text) {
    return find(text, true);
}
void patch(std::byte* target, const std::byte* bytes, std::size_t size) {
    DWORD protection = 0;
    if (!VirtualProtect(target, size, PAGE_EXECUTE_READWRITE, &protection)) return;
    std::memcpy(target, bytes, size);
    VirtualProtect(target, size, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), target, size);
}
std::byte* relative(std::byte* instruction, std::size_t operand) {
    std::int32_t displacement = 0;
    if (!instruction) return nullptr;
    std::memcpy(&displacement, instruction + operand, sizeof(displacement));
    return instruction + operand + sizeof(displacement) + displacement;
}
bool hook(void* target, void* detour, void** original) {
    static const bool ready = MH_Initialize() == MH_OK;
    return ready && target && MH_CreateHook(target, detour, original) == MH_OK && MH_EnableHook(target) == MH_OK;
}
void releaseHooks() {
    MH_DisableHook(MH_ALL_HOOKS);
}
}
