// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "visuals.hpp"
#include "log.hpp"
#include "modules.hpp"
#include "native.hpp"
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
namespace ferrum::visuals {
namespace {
using Microsoft::WRL::ComPtr;
struct Path {
    const char* data;
    std::size_t size;
};
void* (*readAsset)(void*, void*, const Path*, native::Text*) = nullptr;
bool fire, glass, air, nether, water, lava, clearWater, clearLava;
std::string texture(std::string_view source, bool border) {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> input;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> bitmap;
    ComPtr<IWICFormatConverter> converter;
    UINT w = 0, h = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.GetAddressOf())))
        || FAILED(factory->CreateStream(&input))
        || FAILED(input->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<char*>(source.data())), static_cast<DWORD>(source.size())))
        || FAILED(factory->CreateDecoderFromStream(input.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &decoder))
        || FAILED(decoder->GetFrame(0, &bitmap)) || FAILED(bitmap->GetSize(&w, &h))
        || w < 4 || w > 1024 || !h || h > 8192 || h % w || (border && w != h)
        || FAILED(factory->CreateFormatConverter(&converter))
        || FAILED(converter->Initialize(bitmap.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return {};
    std::vector<std::uint32_t> pixels(w * h);
    auto* bytes = reinterpret_cast<BYTE*>(pixels.data());
    if (FAILED(converter->CopyPixels(nullptr, w * 4, w * h * 4, bytes))) return {};
    if (border) {
        const UINT edge = std::max(1u, w / 16);
        for (UINT y = 0; y < h; ++y) {
            for (UINT x = 0; x < w; ++x) {
                if (x < edge || x >= w - edge || y < edge || y >= h - edge) pixels[y*w+x] = pixels[(w/2)*(w+1)];
            }
        }
    } else {
        const UINT shift = (w * 7 / 16) * w;
        for (UINT i = 0; i < w*h; i += w*w) {
            auto start = pixels.begin() + i;
            std::move_backward(start, start + w*w - shift, start + w*w);
            std::fill_n(start, shift, 0);
        }
    }
    ComPtr<IStream> output;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppRGBA;
    STATSTG stats{};
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &output))
        || FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))
        || FAILED(encoder->Initialize(output.Get(), WICBitmapEncoderNoCache))
        || FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr))
        || FAILED(frame->SetSize(w,h)) || FAILED(frame->SetPixelFormat(&format)) || !IsEqualGUID(format, GUID_WICPixelFormat32bppRGBA)
        || FAILED(frame->WritePixels(h, w*4, w*h*4, bytes)) || FAILED(frame->Commit()) || FAILED(encoder->Commit())
        || FAILED(output->Stat(&stats, STATFLAG_NONAME)) || FAILED(output->Seek({}, STREAM_SEEK_SET, nullptr))) return {};
    std::string encoded(stats.cbSize.LowPart, 0);
    return output->Read(encoded.data(), stats.cbSize.LowPart, nullptr) == S_OK ? encoded : std::string{};
}
std::size_t closing(std::string_view text, std::size_t open) {
    unsigned depth = 0;
    bool quoted = false;
    for (auto i = open; i < text.size(); ++i) {
        if (quoted && text[i] == '\\') ++i;
        else if (text[i] == '"') quoted = !quoted;
        else if (!quoted && text[i] == '{') ++depth;
        else if (!quoted && text[i] == '}' && --depth == 0) return i;
    }
    return text.npos;
}
std::string fog(std::string_view name, std::string_view text) {
    if (!text.contains("\"minecraft:fog_settings\"")) return {};
    const auto open = text.find('{', text.find("\"distance\""));
    const auto end = closing(text, open);
    if (end == text.npos) return {};
    std::string values(text.substr(open + 1, end - open - 1));
    const auto change = [&](std::string key, std::string color, bool neutral) {
        key = "\"" + key + "\"";
        const auto index = values.find(key);
        const auto start = values.find('{', index);
        const auto stop = closing(values, start);
        if (stop != values.npos && !neutral) {
            const auto field = values.find("\"fog_color\"", start);
            const auto rgb = values.find('#', field);
            if (rgb < stop && rgb + 7 < stop) color = values.substr(rgb, 7);
        }
        const std::string data = "{\"fog_start\":9999.0,\"fog_end\":10000.0,\"fog_color\":\"" + color + "\",\"render_distance_type\":\"fixed\"}";
        if (stop != values.npos) values.replace(start, stop-start+1, data);
        else if (index == values.npos) values += (values.find_first_not_of(" \t\r\n") == values.npos ? "" : ",") + key + ":" + data;
    };
    const bool hell = name.starts_with("hell") || name.starts_with("basalt_deltas") || name.starts_with("crimson_forest") || name.starts_with("soulsand_valley") || name.starts_with("warped_forest");
    if (hell ? nether : air) {
        change("air", "#ABD2FF", false);
        change("weather", "#ABD2FF", false);
    }
    if (water || clearWater) change("water", clearWater ? "#FFFFFF" : "#44AFF5", clearWater);
    if (lava || clearLava) {
        change("lava", clearLava ? "#FFFFFF" : "#991A00", clearLava);
        change("lava_resistance", clearLava ? "#FFFFFF" : "#991A00", clearLava);
    }
    return std::string(text.substr(0, open+1)) + values + std::string(text.substr(end));
}
void* load(void* self, void* status, const Path* path, native::Text* out) {
    const std::string_view full(path->data, path->size);
    const auto name = full.substr(full.find_last_of("/\\") + 1);
    const bool flame = fire && name == "flame_atlas.png";
    const bool border = glass && (name == "glass.png" || (name.starts_with("glass_") && !name.starts_with("glass_pane") && name.ends_with(".png")));
    const bool mist = (air || nether || water || lava || clearWater || clearLava) && name.ends_with(".json");
    auto* result = readAsset(self, status, path, out);
    if (!(flame || border || mist) || !memory::at<bool>(status, 0x40) || out->length < 16 || out->length > out->capacity || out->length > 1048576) return result;
    const auto source = native::view(*out);
    std::string data;
    if (mist) data = fog(name, source);
    else if (source.starts_with("\x89PNG\r\n\x1a\n")) {
        const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(init) || init == RPC_E_CHANGED_MODE) data = texture(source, border);
        if (SUCCEEDED(init)) CoUninitialize();
    }
    if (data.empty()) return result;
    if (data.size() <= out->capacity) {
        std::memcpy(out->remote, data.c_str(), data.size()+1);
        out->length = data.size();
    } else if (data.size() < 4080) {
        native::Text replacement{.local = {}, .length = 0, .capacity = 15};
        native::assign(replacement, data);
        if (replacement.length) {
            memory::release(out->remote);
            *out = replacement;
        }
    }
    return result;
}
}
void install() {
    const auto enabled = [](Id id, const char* setting) { return module(id).enabled && module(id).flag(setting); };
    fire = module(Id::LowFire).enabled;
    glass = module(Id::Glass).enabled;
    air = enabled(Id::NoFog, "overworld");
    nether = enabled(Id::NoFog, "nether");
    water = enabled(Id::NoFog, "water");
    lava = enabled(Id::NoFog, "lava");
    clearWater = enabled(Id::LiquidTints, "water");
    clearLava = enabled(Id::LiquidTints, "lava");
    auto* reader = memory::findUnique("55 41 57 41 56 41 55 41 54 56 57 53 48 81 EC 78 06 00 00 48 8D AC 24 80 00 00 00 48 C7 85 F0 05 00 00 FE FF FF FF 4C 89 CB 4D 89 C6 49 89 D4");
    const bool ok = memory::hook(reader, reinterpret_cast<void*>(load), reinterpret_cast<void**>(&readAsset));
    log::info("{} asset reader", ok ? "Attached" : "Missing");
    if (!ok) module(Id::Glass).available = module(Id::LowFire).available = module(Id::NoFog).available = false;
}
}
