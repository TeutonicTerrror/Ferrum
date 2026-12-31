// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#pragma once
#include "memory.hpp"
#include <cstring>
#include <string>
#include <string_view>
namespace ferrum::native {
struct Text {
    union {
        char local[16];
        char* remote;
    };
    std::size_t length;
    std::size_t capacity;
};
static_assert(sizeof(Text) == 32);
struct Name {
    std::uint64_t hash;
    Text text;
    std::uint64_t kind;
    void* compared;
};
static_assert(sizeof(Name) == 0x38);
template <typename T>
struct List {
    T* first;
    T* last;
    T* limit;
    std::size_t size() const { return static_cast<std::size_t>(last - first); }
    T* begin() const { return first; }
    T* end() const { return last; }
};
struct Shared {
    std::byte* object;
    std::byte* control;
};
struct Vector {
    float x = 0;
    float y = 0;
    float z = 0;
};
struct Flat {
    float x = 0;
    float y = 0;
};
struct Color {
    float r = 1;
    float g = 1;
    float b = 1;
    float a = 1;
};
struct Block {
    int x = 0;
    int y = 0;
    int z = 0;
};
inline std::string_view view(const Text& text) {
    return {text.capacity > 15 ? text.remote : text.local, text.length};
}
inline Text borrow(std::string& text) {
    Text result{.local = {}, .length = text.size(), .capacity = 15};
    if (text.size() > 15) {
        result.remote = text.data();
        result.capacity = text.size();
    } else {
        std::memcpy(result.local, text.data(), text.size());
    }
    return result;
}
inline void assign(Text& target, std::string_view value) {
    if (target.capacity > 15 && target.capacity < 4000) memory::release(target.remote);
    target = {.local = {}, .length = value.size(), .capacity = 15};
    char* place = target.local;
    if (value.size() > 15) {
        place = static_cast<char*>(memory::allocate((value.size() | 15) + 1));
        if (!place) {
            target.length = 0;
            return;
        }
        target.capacity = value.size() | 15;
        target.remote = place;
    }
    std::memcpy(place, value.data(), value.size());
    place[value.size()] = 0;
}
inline Name name(std::string& text) {
    std::uint64_t hash = 0xCBF29CE484222325;
    for (const char letter : text) hash = (hash * 0x100000001B3) ^ static_cast<std::uint64_t>(letter);
    return {hash, borrow(text), 0, nullptr};
}
inline void release(std::byte* control) {
    if (!control) return;
    if (InterlockedDecrement(&memory::at<long>(control, 8)) != 0) return;
    memory::callVirtual<void>(control, 0);
    if (InterlockedDecrement(&memory::at<long>(control, 12)) == 0) memory::callVirtual<void>(control, 1);
}
template <typename T>
void release(List<T>& list) {
    void* block = list.first;
    if (!block) return;
    if (static_cast<std::size_t>(reinterpret_cast<std::byte*>(list.limit) - reinterpret_cast<std::byte*>(list.first)) >= 4096) block = reinterpret_cast<void**>(block)[-1];
    memory::release(block);
    list = {};
}
}
