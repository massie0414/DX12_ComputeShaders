#pragma once

#include "DxUtil.h"

// --capture 時のみ使用する。CPU から読む前にフェンスの完了を待つこと。
class Capture
{
public:
    void Copy(ID3D12Device* device, ID3D12GraphicsCommandList* list, ID3D12Resource* source);
    void SavePng(const wchar_t* path) const;

private:
    ComPtr<ID3D12Resource> readback_;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout_{};
};
