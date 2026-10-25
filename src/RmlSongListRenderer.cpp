#include "RmlSongListRenderer.h"

#ifdef BMS_ENABLE_RMLUI_SONG_LIST
#include <RmlUi/Core.h>
#include "RmlUi_Renderer_DX11.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace bms::ui {
namespace {

std::string utf8(std::wstring_view text) {
    if (text.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length, nullptr, nullptr);
    return result;
}

std::string escaped(std::wstring_view text) {
    std::string output;
    for (const char c : utf8(text)) {
        switch (c) {
        case '&': output += "&amp;"; break;
        case '<': output += "&lt;"; break;
        case '>': output += "&gt;"; break;
        case '"': output += "&quot;"; break;
        case '\r': case '\n': output += ' '; break;
        default: output += c; break;
        }
    }
    return output;
}

class WindowsFiles final : public Rml::FileInterface {
public:
    Rml::FileHandle Open(const Rml::String& path) override {
        const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.data(), static_cast<int>(path.size()), nullptr, 0);
        if (size <= 0) return 0;
        std::wstring wide(static_cast<size_t>(size), L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.data(), static_cast<int>(path.size()), wide.data(), size);
        FILE* file = nullptr;
        return _wfopen_s(&file, wide.c_str(), L"rb") == 0 ? reinterpret_cast<Rml::FileHandle>(file) : 0;
    }
    void Close(Rml::FileHandle file) override { std::fclose(reinterpret_cast<FILE*>(file)); }
    size_t Read(void* buffer, size_t size, Rml::FileHandle file) override { return std::fread(buffer, 1, size, reinterpret_cast<FILE*>(file)); }
    bool Seek(Rml::FileHandle file, long offset, int origin) override { return std::fseek(reinterpret_cast<FILE*>(file), offset, origin) == 0; }
    size_t Tell(Rml::FileHandle file) override { return static_cast<size_t>(std::ftell(reinterpret_cast<FILE*>(file))); }
};

class UiSystem final : public Rml::SystemInterface {
    const std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
public:
    double GetElapsedTime() override { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count(); }
    bool LogMessage(Rml::Log::Type, const Rml::String& message) override {
        OutputDebugStringA(("RmlUi: " + message + "\n").c_str());
        return true;
    }
};

void requireHr(HRESULT result, const char* message) {
    if (FAILED(result)) throw std::runtime_error(message);
}

} // namespace

struct RmlSongListRenderer::Impl {
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    UiSystem system;
    WindowsFiles files;
    Ptr<ID3D11Device> device;
    Ptr<ID3D11DeviceContext> deviceContext;
    Ptr<ID3D11Texture2D> target, staging;
    Ptr<ID3D11RenderTargetView> targetView;
    std::unique_ptr<RenderInterface_DX11> renderer;
    Rml::Context* context{};
    Rml::Element* rowsElement{};
    bool initialized{};
    int width{}, height{};
    std::vector<SongListVisualRow> rows;
    HDC bitmapDc{};
    HBITMAP bitmap{};
    HGDIOBJ originalBitmap{};
    std::uint32_t* pixels{};

    ~Impl() {
        // RmlUi releases geometry and font textures through our render interface.
        if (initialized) Rml::Shutdown();
        Rml::SetRenderInterface(nullptr);
        Rml::SetSystemInterface(nullptr);
        Rml::SetFileInterface(nullptr);
        renderer.reset();
        if (deviceContext) { deviceContext->ClearState(); deviceContext->Flush(); }
        GdiFlush();
        if (bitmapDc && originalBitmap) SelectObject(bitmapDc, originalBitmap);
        if (bitmap) DeleteObject(bitmap);
        if (bitmapDc) DeleteDC(bitmapDc);
    }

    void initialize() {
        constexpr D3D_FEATURE_LEVEL levels[]{D3D_FEATURE_LEVEL_11_0};
        HRESULT created = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels, 1, D3D11_SDK_VERSION, &device, nullptr, &deviceContext);
        if (FAILED(created)) created = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels, 1, D3D11_SDK_VERSION, &device, nullptr, &deviceContext);
        requireHr(created, "Unable to create song-list D3D11 device");
        renderer = std::make_unique<RenderInterface_DX11>(device.Get());
        Rml::SetRenderInterface(renderer.get());
        Rml::SetSystemInterface(&system);
        Rml::SetFileInterface(&files);
        if (!Rml::Initialise()) throw std::runtime_error("Unable to initialize RmlUi");
        initialized = true;

        wchar_t windowsDirectory[MAX_PATH]{};
        GetWindowsDirectoryW(windowsDirectory, MAX_PATH);
        const auto fonts = std::filesystem::path(windowsDirectory) / L"Fonts";
        bool fontLoaded = false;
        for (const auto* name : {L"malgun.ttf", L"segoeui.ttf"}) {
            if (Rml::LoadFontFace(utf8((fonts / name).generic_wstring()), "Bms UI", Rml::Style::FontStyle::Normal,
                Rml::Style::FontWeight::Normal)) { fontLoaded = true; break; }
        }
        if (!fontLoaded) throw std::runtime_error("No supported Windows UI font found");
        for (const auto* name : {L"meiryo.ttc", L"seguisym.ttf"})
            if (std::filesystem::exists(fonts / name)) Rml::LoadFontFace(utf8((fonts / name).generic_wstring()), true);

        context = Rml::CreateContext("bms-song-list", {1, 1});
        if (!context) throw std::runtime_error("Unable to create RmlUi song-list context");
        std::wstring executable(32768, L'\0');
        const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
        if (length == 0 || length >= executable.size()) throw std::runtime_error("Unable to locate song-list assets");
        executable.resize(length);
        const auto documentPath = std::filesystem::path(executable).parent_path() / L"Assets/UI/song-list.rml";
        auto* document = context->LoadDocument(utf8(documentPath.generic_wstring()));
        if (!document) throw std::runtime_error("Unable to load Assets/UI/song-list.rml");
        rowsElement = document->GetElementById("rows");
        if (!rowsElement) throw std::runtime_error("Song-list document has no rows element");
        document->Show();
    }

    void resize(int newWidth, int newHeight) {
        GdiFlush();
        targetView.Reset(); target.Reset(); staging.Reset();
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = newWidth; desc.Height = newHeight; desc.MipLevels = 1; desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        requireHr(device->CreateTexture2D(&desc, nullptr, &target), "Unable to allocate RmlUi render target");
        requireHr(device->CreateRenderTargetView(target.Get(), nullptr, &targetView), "Unable to create RmlUi target view");
        desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        requireHr(device->CreateTexture2D(&desc, nullptr, &staging), "Unable to allocate RmlUi readback texture");
        if (!bitmapDc) bitmapDc = CreateCompatibleDC(nullptr);
        if (bitmap && bitmapDc) { SelectObject(bitmapDc, originalBitmap); DeleteObject(bitmap); bitmap = nullptr; }
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = newWidth; info.bmiHeader.biHeight = -newHeight;
        info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
        bitmap = CreateDIBSection(bitmapDc, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
        if (!bitmapDc || !bitmap || !pixels) throw std::runtime_error("Unable to allocate transparent song-list bitmap");
        originalBitmap = SelectObject(bitmapDc, bitmap);
        width = newWidth; height = newHeight;
        renderer->SetViewport(width, height);
        context->SetDimensions({width, height});
    }

    void render(const std::vector<SongListVisualRow>& newRows) {
        std::string markup;
        for (const auto& row : newRows) {
            char color[8]{};
            std::snprintf(color, sizeof(color), "#%02x%02x%02x", GetRValue(row.difficultyColor), GetGValue(row.difficultyColor), GetBValue(row.difficultyColor));
            markup += "<div class=\"row";
            if (row.selected) markup += " selected";
            if (row.blocked) markup += " blocked";
            if (row.alternate) markup += " alternate";
            markup += "\" style=\"top:" + std::to_string(row.top) + "px;height:" + std::to_string(row.height) + "px\">";
            markup += "<div class=\"lamp" + std::string(row.lamp == 1 ? " clear" : row.lamp == 2 ? " played" : "") + "\"></div>";
            markup += "<div class=\"level\" style=\"color:" + std::string(color) + "\">" + escaped(row.level) + "</div>";
            markup += "<div class=\"labels\"><div class=\"title\">" + escaped(row.title) + "</div><div class=\"artist\">" + escaped(row.artist) + "</div></div>";
            markup += "<div class=\"variant\">" + escaped(row.variant) + "</div></div>";
        }
        if (newRows.empty()) markup = "<div class=\"empty\">표시할 곡이 없습니다.</div>";
        rowsElement->SetInnerRML(markup);
        if (!context->Update()) throw std::runtime_error("Unable to update RmlUi song-list layout");
        const float transparent[4]{};
        deviceContext->ClearRenderTargetView(targetView.Get(), transparent);
        renderer->BeginFrame();
        const bool rendered = context->Render();
        renderer->EndFrame(targetView.Get());
        if (!rendered) throw std::runtime_error("Unable to render RmlUi song list");
        deviceContext->CopyResource(staging.Get(), target.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        requireHr(deviceContext->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Unable to read RmlUi song list");
        GdiFlush(); // Finish previous GDI reads before replacing the cached DIB.
        for (int y = 0; y < height; ++y)
            std::memcpy(pixels + static_cast<size_t>(y) * width,
                static_cast<const unsigned char*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch, static_cast<size_t>(width) * 4);
        deviceContext->Unmap(staging.Get(), 0);
        rows = newRows;
    }
};

RmlSongListRenderer::RmlSongListRenderer() = default;
RmlSongListRenderer::~RmlSongListRenderer() = default;
bool RmlSongListRenderer::enabled() const noexcept { return !failed_; }

bool RmlSongListRenderer::paint(HDC dc, int width, int height, const std::vector<SongListVisualRow>& rows) {
    if (failed_ || !dc || width <= 0 || height <= 0 || width > 16384 || height > 16384) return false;
    try {
        if (!impl_) {
            impl_ = std::make_unique<Impl>();
            impl_->initialize();
        }
        const bool resized = width != impl_->width || height != impl_->height;
        if (resized) impl_->resize(width, height);
        if (resized || rows != impl_->rows) impl_->render(rows);
        const BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        return AlphaBlend(dc, 0, 0, width, height, impl_->bitmapDc, 0, 0, width, height, blend) != FALSE;
    } catch (const std::exception& error) {
        OutputDebugStringA((std::string("RmlUi song list disabled: ") + error.what() + "\n").c_str());
        reset(); failed_ = true;
        return false;
    }
}

void RmlSongListRenderer::reset() { impl_.reset(); }

} // namespace bms::ui

#else
namespace bms::ui {
struct RmlSongListRenderer::Impl {};
RmlSongListRenderer::RmlSongListRenderer() = default;
RmlSongListRenderer::~RmlSongListRenderer() = default;
bool RmlSongListRenderer::enabled() const noexcept { return false; }
bool RmlSongListRenderer::paint(HDC, int, int, const std::vector<SongListVisualRow>&) { return false; }
void RmlSongListRenderer::reset() {}
} // namespace bms::ui
#endif
