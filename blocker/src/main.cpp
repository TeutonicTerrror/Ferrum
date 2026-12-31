// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include <windows.h>
#include <dxgi.h>
extern "C" {
__declspec(dllexport) extern const int FerrumBlocker = 1;
__declspec(dllexport) HRESULT WINAPI D3D12CreateDevice(void*, int, const IID&, void**) {
    return DXGI_ERROR_UNSUPPORTED;
}
__declspec(dllexport) HRESULT WINAPI D3D12GetDebugInterface(const IID&, void**) {
    return DXGI_ERROR_UNSUPPORTED;
}
__declspec(dllexport) HRESULT WINAPI D3D12EnableExperimentalFeatures(UINT, const IID*, void*, UINT*) {
    return DXGI_ERROR_UNSUPPORTED;
}
__declspec(dllexport) HRESULT WINAPI D3D12SerializeRootSignature(const void*, int, void**, void**) {
    return DXGI_ERROR_UNSUPPORTED;
}
__declspec(dllexport) HRESULT WINAPI D3D12SerializeVersionedRootSignature(const void*, void**, void**) {
    return DXGI_ERROR_UNSUPPORTED;
}
__declspec(dllexport) HRESULT WINAPI D3D12GetInterface(const CLSID&, const IID&, void**) {
    return DXGI_ERROR_UNSUPPORTED;
}
}
