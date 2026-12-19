#pragma once

#include "DxUtil.h"

struct View
{
    float time = 0.0f;
    float tilt = 0.92f;
    float azimuth = 0.0f;
    float zoom = 1.0f;
};

class Renderer
{
public:
    Renderer(HWND window, UINT width, UINT height, bool warp);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void Resize(UINT width, UINT height);
    void Draw(const View& view, const wchar_t* capturePath = nullptr);

private:
    static constexpr UINT FrameCount = 2;
    static constexpr UINT ParticleCount = 262144;
    static constexpr UINT ParticleStride = 8 * sizeof(float); // Common.hlsli の Particle
    static constexpr UINT ThreadsPerGroup = 256;             // GalaxyCS.hlsl の numthreads

    struct FrameConstants
    {
        float width, height, time;
        UINT particleCount;
        float tilt, azimuth, zoom;
    };
    static constexpr UINT ConstantCount = sizeof(FrameConstants) / sizeof(UINT);

    void CreateDevice(bool warp);
    void CreateTargets();
    void CreatePipelines();
    D3D12_CPU_DESCRIPTOR_HANDLE Rtv(UINT slot) const;
    void WaitFor(UINT64 value);
    void WaitIdle();
    void CheckDebugMessages();

    UINT width_, height_;
    ComPtr<IDXGIFactory4> factory_;
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<IDXGISwapChain3> swapChain_;
    ComPtr<ID3D12CommandAllocator> allocators_[FrameCount];
    ComPtr<ID3D12GraphicsCommandList> list_;
    ComPtr<ID3D12Fence> fence_;
    UINT64 submitted_ = 0;
    UINT64 frameFences_[FrameCount]{};

    ComPtr<ID3D12DescriptorHeap> rtvHeap_, srvHeap_;
    ComPtr<ID3D12Resource> backBuffers_[FrameCount];
    ComPtr<ID3D12Resource> particles_, light_;
    ComPtr<ID3D12RootSignature> root_;
    ComPtr<ID3D12PipelineState> compute_, drawStars_, composite_;
};
