#include "Renderer.h"
#include "Capture.h"

#include "GalaxyCS.h"
#include "ParticleVS.h"
#include "ParticlePS.h"
#include "FullscreenVS.h"
#include "CompositePS.h"

#include <d3d12sdklayers.h>
#include <vector>

namespace
{
constexpr DXGI_FORMAT DisplayFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
constexpr DXGI_FORMAT LightFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
enum RootSlot : UINT { Constants, ParticleUav, ParticleSrv, LightSrv };

void Transition(ID3D12GraphicsCommandList* list, ID3D12Resource* resource,
    D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
{
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition = {resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
    list->ResourceBarrier(1, &barrier);
}
}

void Renderer::CreateDevice(bool warp)
{
#ifdef _DEBUG
    ComPtr<ID3D12Debug> debug;
    if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug))))
        debug->EnableDebugLayer();
#endif
    Check(CreateDXGIFactory1(IID_PPV_ARGS(&factory_)));
    if (!warp)
    {
        for (UINT i = 0; ; ++i)
        {
            ComPtr<IDXGIAdapter1> adapter;
            const HRESULT result = factory_->EnumAdapters1(i, &adapter);
            if (result == DXGI_ERROR_NOT_FOUND)
                break;
            Check(result);
            DXGI_ADAPTER_DESC1 desc{};
            Check(adapter->GetDesc1(&desc));
            if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0 &&
                SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device_))))
                return;
        }
    }
    ComPtr<IDXGIAdapter> software;
    Check(factory_->EnumWarpAdapter(IID_PPV_ARGS(&software)));
    Check(D3D12CreateDevice(software.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device_)));
}

Renderer::Renderer(HWND window, UINT width, UINT height, bool warp)
    : width_(width), height_(height)
{
    CreateDevice(warp);
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    Check(device_->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue_)));
    Check(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)));

    DXGI_SWAP_CHAIN_DESC1 swapDesc{};
    swapDesc.Width = width;
    swapDesc.Height = height;
    swapDesc.Format = DisplayFormat;
    swapDesc.SampleDesc.Count = 1;
    swapDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapDesc.BufferCount = FrameCount;
    swapDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> swap;
    Check(factory_->CreateSwapChainForHwnd(queue_.Get(), window, &swapDesc, nullptr, nullptr, &swap));
    Check(swap.As(&swapChain_));
    Check(factory_->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER));

    for (auto& allocator : allocators_)
        Check(device_->CreateCommandAllocator(queueDesc.Type, IID_PPV_ARGS(&allocator)));
    Check(device_->CreateCommandList(0, queueDesc.Type, allocators_[0].Get(), nullptr, IID_PPV_ARGS(&list_)));
    Check(list_->Close());

    D3D12_DESCRIPTOR_HEAP_DESC heap{};
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heap.NumDescriptors = FrameCount + 1;
    Check(device_->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&rtvHeap_)));
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heap.NumDescriptors = 1;
    heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    Check(device_->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&srvHeap_)));
    CreateTargets();

    particles_ = CreateBuffer(device_.Get(), UINT64(ParticleCount) * ParticleStride,
        D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
        D3D12_RESOURCE_STATE_COMMON);
    particles_->SetName(L"Galaxy particles");
    CreatePipelines();
}

Renderer::~Renderer()
{
    // 例外で終了した場合も、送信済みの処理が終わるまでリソースを保持する。
    if (SUCCEEDED(queue_->Signal(fence_.Get(), ++submitted_)))
        fence_->SetEventOnCompletion(submitted_, nullptr);
}

D3D12_CPU_DESCRIPTOR_HANDLE Renderer::Rtv(UINT slot) const
{
    auto handle = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
    handle.ptr += SIZE_T(slot) * device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    return handle;
}

void Renderer::CreateTargets()
{
    for (UINT i = 0; i < FrameCount; ++i)
    {
        Check(swapChain_->GetBuffer(i, IID_PPV_ARGS(&backBuffers_[i])));
        device_->CreateRenderTargetView(backBuffers_[i].Get(), nullptr, Rtv(i));
    }

    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = width_;
    desc.Height = height_;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = LightFormat;
    desc.SampleDesc.Count = 1;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clear{};
    clear.Format = LightFormat;
    Check(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_RENDER_TARGET, &clear, IID_PPV_ARGS(&light_)));
    light_->SetName(L"Accumulated starlight");
    device_->CreateRenderTargetView(light_.Get(), nullptr, Rtv(FrameCount));
    device_->CreateShaderResourceView(light_.Get(), nullptr, srvHeap_->GetCPUDescriptorHandleForHeapStart());
}

void Renderer::CreatePipelines()
{
    // 構造化バッファは GPU 仮想アドレスで直接指定し、テクスチャだけをテーブルに置く。
    D3D12_ROOT_PARAMETER params[4]{};
    params[Constants].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[Constants].Constants = {0, 0, ConstantCount}; // b0
    params[ParticleUav].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
    params[ParticleUav].Descriptor = {0, 0}; // u0
    params[ParticleSrv].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    params[ParticleSrv].Descriptor = {0, 0}; // t0
    params[ParticleSrv].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1, 0, 0}; // t1
    params[LightSrv].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[LightSrv].DescriptorTable = {1, &range};
    params[LightSrv].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_ROOT_SIGNATURE_DESC signature{};
    signature.NumParameters = _countof(params);
    signature.pParameters = params;
    ComPtr<ID3DBlob> blob;
    Check(D3D12SerializeRootSignature(&signature, D3D_ROOT_SIGNATURE_VERSION_1, &blob, nullptr));
    Check(device_->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_)));

    D3D12_COMPUTE_PIPELINE_STATE_DESC cs{};
    cs.pRootSignature = root_.Get();
    cs.CS = {g_GalaxyCS, sizeof(g_GalaxyCS)};
    Check(device_->CreateComputePipelineState(&cs, IID_PPV_ARGS(&compute_)));

    D3D12_GRAPHICS_PIPELINE_STATE_DESC graphics{};
    graphics.pRootSignature = root_.Get();
    graphics.VS = {g_ParticleVS, sizeof(g_ParticleVS)};
    graphics.PS = {g_ParticlePS, sizeof(g_ParticlePS)};
    graphics.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    graphics.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    graphics.RasterizerState.DepthClipEnable = TRUE;
    graphics.SampleMask = UINT_MAX;
    graphics.SampleDesc.Count = 1;
    graphics.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    graphics.NumRenderTargets = 1;
    graphics.RTVFormats[0] = LightFormat;
    auto& target = graphics.BlendState.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.SrcBlend = target.DestBlend = D3D12_BLEND_ONE;
    target.BlendOp = D3D12_BLEND_OP_ADD;
    target.SrcBlendAlpha = D3D12_BLEND_ONE;
    target.DestBlendAlpha = D3D12_BLEND_ZERO;
    target.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    Check(device_->CreateGraphicsPipelineState(&graphics, IID_PPV_ARGS(&drawStars_)));

    graphics.VS = {g_FullscreenVS, sizeof(g_FullscreenVS)};
    graphics.PS = {g_CompositePS, sizeof(g_CompositePS)};
    graphics.RTVFormats[0] = DisplayFormat;
    target.BlendEnable = FALSE;
    Check(device_->CreateGraphicsPipelineState(&graphics, IID_PPV_ARGS(&composite_)));
}

void Renderer::WaitFor(UINT64 value)
{
    if (fence_->GetCompletedValue() < value)
        Check(fence_->SetEventOnCompletion(value, nullptr));
}

void Renderer::WaitIdle()
{
    Check(queue_->Signal(fence_.Get(), ++submitted_));
    WaitFor(submitted_);
}

void Renderer::Resize(UINT width, UINT height)
{
    if (!width || !height || (width == width_ && height == height_))
        return;

    WaitIdle();
    for (auto& buffer : backBuffers_)
        buffer.Reset();
    light_.Reset();
    Check(swapChain_->ResizeBuffers(FrameCount, width, height, DisplayFormat, 0));
    width_ = width;
    height_ = height;
    CreateTargets();
}

void Renderer::Draw(const View& view, const wchar_t* capturePath)
{
    const UINT index = swapChain_->GetCurrentBackBufferIndex();
    // このアロケーターを前回使ったコマンドが完了してから再利用する。
    WaitFor(frameFences_[index]);
    Check(allocators_[index]->Reset());
    Check(list_->Reset(allocators_[index].Get(), compute_.Get()));

    const FrameConstants frame{float(width_), float(height_), view.time, ParticleCount,
        view.tilt, view.azimuth, view.zoom};
    const auto address = particles_->GetGPUVirtualAddress();

    // 1. 並列計算した位置と発光色を UAV に書き込む。
    Transition(list_.Get(), particles_.Get(), D3D12_RESOURCE_STATE_COMMON,
        D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    list_->SetComputeRootSignature(root_.Get());
    list_->SetComputeRoot32BitConstants(Constants, ConstantCount, &frame, 0);
    list_->SetComputeRootUnorderedAccessView(ParticleUav, address);
    list_->Dispatch((ParticleCount + ThreadsPerGroup - 1) / ThreadsPerGroup, 1, 1);
    Transition(list_.Get(), particles_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
        D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

    // 2. 同じバッファを頂点シェーダーの SRV として読み、星の光を加算する。
    const D3D12_VIEWPORT viewport{0, 0, frame.width, frame.height, 0, 1};
    const D3D12_RECT scissor{0, 0, LONG(width_), LONG(height_)};
    list_->RSSetViewports(1, &viewport);
    list_->RSSetScissorRects(1, &scissor);
    list_->SetGraphicsRootSignature(root_.Get());
    list_->SetGraphicsRoot32BitConstants(Constants, ConstantCount, &frame, 0);
    list_->SetGraphicsRootShaderResourceView(ParticleSrv, address);
    list_->SetPipelineState(drawStars_.Get());
    const auto lightRtv = Rtv(FrameCount);
    const float black[4]{};
    list_->ClearRenderTargetView(lightRtv, black, 0, nullptr);
    list_->OMSetRenderTargets(1, &lightRtv, FALSE, nullptr);
    list_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    list_->DrawInstanced(4, ParticleCount, 0, 0);
    Transition(list_.Get(), particles_.Get(), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
        D3D12_RESOURCE_STATE_COMMON);
    Transition(list_.Get(), light_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET,
        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

    // 3. HDR テクスチャを読み、背景と合成した結果をバックバッファへ送る。
    auto* back = backBuffers_[index].Get();
    Transition(list_.Get(), back, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
    const auto displayRtv = Rtv(index);
    list_->OMSetRenderTargets(1, &displayRtv, FALSE, nullptr);
    ID3D12DescriptorHeap* heaps[]{srvHeap_.Get()};
    list_->SetDescriptorHeaps(1, heaps);
    list_->SetGraphicsRootDescriptorTable(LightSrv, srvHeap_->GetGPUDescriptorHandleForHeapStart());
    list_->SetPipelineState(composite_.Get());
    list_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list_->DrawInstanced(3, 1, 0, 0);
    Transition(list_.Get(), light_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
        D3D12_RESOURCE_STATE_RENDER_TARGET);

    Capture capture;
    auto state = D3D12_RESOURCE_STATE_RENDER_TARGET;
    if (capturePath)
    {
        Transition(list_.Get(), back, state, D3D12_RESOURCE_STATE_COPY_SOURCE);
        state = D3D12_RESOURCE_STATE_COPY_SOURCE;
        capture.Copy(device_.Get(), list_.Get(), back);
    }
    Transition(list_.Get(), back, state, D3D12_RESOURCE_STATE_PRESENT);
    Check(list_->Close());
    ID3D12CommandList* commands[]{list_.Get()};
    queue_->ExecuteCommandLists(1, commands);
    Check(swapChain_->Present(capturePath ? 0 : 1, 0));
    Check(queue_->Signal(fence_.Get(), ++submitted_));
    frameFences_[index] = submitted_;

    if (capturePath)
    {
        WaitFor(submitted_);
        CheckDebugMessages();
        capture.SavePng(capturePath);
    }
}

void Renderer::CheckDebugMessages()
{
#ifdef _DEBUG
    ComPtr<ID3D12InfoQueue> messages;
    if (FAILED(device_.As(&messages)))
        return;
    const UINT64 count = messages->GetNumStoredMessages();
    for (UINT64 i = 0; i < count; ++i)
    {
        SIZE_T bytes = 0;
        Check(messages->GetMessage(i, nullptr, &bytes));
        std::vector<BYTE> buffer(bytes);
        auto* message = reinterpret_cast<D3D12_MESSAGE*>(buffer.data());
        Check(messages->GetMessage(i, message, &bytes));
        if (message->Severity <= D3D12_MESSAGE_SEVERITY_WARNING)
            throw std::runtime_error(message->pDescription);
    }
#endif
}
