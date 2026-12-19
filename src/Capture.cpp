#include "Capture.h"
#include <wincodec.h>

void Capture::Copy(ID3D12Device* device, ID3D12GraphicsCommandList* list, ID3D12Resource* source)
{
    const auto desc = source->GetDesc();
    UINT64 bytes;
    device->GetCopyableFootprints(&desc, 0, 1, 0, &layout_, nullptr, nullptr, &bytes);
    readback_ = CreateBuffer(device, bytes, D3D12_HEAP_TYPE_READBACK,
        D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST);

    D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
    dst.pResource = readback_.Get();
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint = layout_;
    src.pResource = source;
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
}

void Capture::SavePng(const wchar_t* path) const
{
    ComPtr<IWICImagingFactory> factory;
    Check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory)));
    ComPtr<IWICStream> file;
    Check(factory->CreateStream(&file));
    Check(file->InitializeFromFilename(path, GENERIC_WRITE));
    ComPtr<IWICBitmapEncoder> encoder;
    Check(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder));
    Check(encoder->Initialize(file.Get(), WICBitmapEncoderNoCache));
    ComPtr<IWICBitmapFrameEncode> frame;
    Check(encoder->CreateNewFrame(&frame, nullptr));
    Check(frame->Initialize(nullptr));

    const auto& image = layout_.Footprint;
    Check(frame->SetSize(image.Width, image.Height));
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    Check(frame->SetPixelFormat(&format));
    if (format != GUID_WICPixelFormat32bppBGRA)
        throw std::runtime_error("The PNG encoder cannot write BGRA.");

    BYTE* pixels = nullptr;
    Check(readback_->Map(0, nullptr, reinterpret_cast<void**>(&pixels)));
    const UINT bytes = (image.Height - 1) * image.RowPitch + image.Width * 4;
    const HRESULT result = frame->WritePixels(image.Height, image.RowPitch, bytes, pixels);
    const D3D12_RANGE noWrites{0, 0};
    readback_->Unmap(0, &noWrites);
    Check(result);
    Check(frame->Commit());
    Check(encoder->Commit());
}
