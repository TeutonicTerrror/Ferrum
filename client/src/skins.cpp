// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "skins.hpp"
#include "modules.hpp"
#include <wincodec.h>
#include <wrl/client.h>
#include <cctype>
namespace ferrum::skins {
bool write(const std::string& name, unsigned width, unsigned height, std::byte* pixels) {
    using Microsoft::WRL::ComPtr;
    const auto folder = clientFolder() / "skins";
    std::error_code error;
    std::string file = "skin-";
    for (unsigned char c : name) file += std::isalnum(c) ? static_cast<char>(c) : '_';
    std::filesystem::create_directories(folder, error);
    if (error) return false;
    const auto path = folder / (file + "-" + std::to_string(GetTickCount64()) + ".png");
    const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(init) && init != RPC_E_CHANGED_MODE) return false;
    const bool saved = [&] {
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppRGBA;
        return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.GetAddressOf())))
            && SUCCEEDED(factory->CreateStream(&stream))
            && SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))
            && SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))
            && SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))
            && SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr))
            && SUCCEEDED(frame->Initialize(nullptr))
            && SUCCEEDED(frame->SetSize(width, height))
            && SUCCEEDED(frame->SetPixelFormat(&format)) && IsEqualGUID(format, GUID_WICPixelFormat32bppRGBA)
            && SUCCEEDED(frame->WritePixels(height, width * 4, width * height * 4, reinterpret_cast<BYTE*>(pixels)))
            && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    }();
    if (SUCCEEDED(init)) CoUninitialize();
    if (!saved) std::filesystem::remove(path, error);
    return saved;
}
}
