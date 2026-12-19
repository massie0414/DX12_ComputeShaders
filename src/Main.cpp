#include "Renderer.h"

#include <shellapi.h>
#include <windowsx.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <string_view>

namespace
{
constexpr UINT InitialWidth = 1280;
constexpr UINT InitialHeight = 720;
constexpr wchar_t Title[] = L"Spiral Galaxy  |  DirectX 12 Compute Shaders";

View view;
bool paused = false;
POINT lastMouse{};

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_KEYDOWN:
        if (lParam & (1 << 30)) // キーリピートを無視する
            return 0;
        switch (wParam)
        {
        case VK_SPACE:
            paused = !paused;
            SetWindowTextW(window, paused ? L"Spiral Galaxy  |  Paused" : Title);
            break;
        case 'R':
            view = {};
            break;
        case VK_ESCAPE:
            PostMessageW(window, WM_CLOSE, 0, 0);
            break;
        }
        return 0;
    case WM_LBUTTONDOWN:
        lastMouse = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        SetCapture(window);
        return 0;
    case WM_MOUSEMOVE:
        if (GetCapture() == window)
        {
            const POINT mouse{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            view.azimuth += (mouse.x - lastMouse.x) * 0.006f;
            view.tilt = std::clamp(view.tilt + (mouse.y - lastMouse.y) * 0.006f, -1.57f, 1.57f);
            lastMouse = mouse;
        }
        return 0;
    case WM_LBUTTONUP:
        ReleaseCapture();
        return 0;
    case WM_MOUSEWHEEL:
        view.zoom = std::clamp(view.zoom * std::pow(1.12f,
            float(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA), 0.4f, 3.0f);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

int Run(HINSTANCE instance, int show, bool warp, const wchar_t* capturePath)
{
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = WindowProc;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"ComputeShadersWindow";
    if (!RegisterClassW(&wc))
        Check(HRESULT_FROM_WIN32(GetLastError()));

    RECT rect{0, 0, InitialWidth, InitialHeight};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    HWND window = CreateWindowW(wc.lpszClassName, Title, WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
        nullptr, nullptr, instance, nullptr);
    if (!window)
        Check(HRESULT_FROM_WIN32(GetLastError()));

    Renderer renderer(window, InitialWidth, InitialHeight, warp);
    if (capturePath)
    {
        renderer.Draw(view, capturePath);
        return 0;
    }

    ShowWindow(window, show);
    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    while (true)
    {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
                return 0;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        RECT client{};
        GetClientRect(window, &client);
        if (IsIconic(window) || !client.right || !client.bottom)
        {
            WaitMessage();
            previous = Clock::now();
            continue;
        }
        renderer.Resize(client.right, client.bottom);
        const auto now = Clock::now();
        if (!paused)
            view.time += std::min(0.1f, std::chrono::duration<float>(now - previous).count());
        previous = now;
        renderer.Draw(view);
        if (paused)
        {
            WaitMessage();
            previous = Clock::now();
        }
    }
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return 1;
    bool warp = false;
    const wchar_t* capturePath = nullptr;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int result = 1;
    try
    {
        Check(com);
        for (int i = 1; i < argc; ++i)
        {
            const std::wstring_view arg = argv[i];
            if (arg == L"--warp")
                warp = true;
            else if (arg == L"--capture" && i + 1 < argc)
                capturePath = argv[++i];
            else if (arg == L"--time" && i + 1 < argc)
            {
                wchar_t* end = nullptr;
                view.time = std::wcstof(argv[++i], &end);
                if (end == argv[i] || *end || !std::isfinite(view.time) || view.time < 0)
                    throw std::runtime_error("Expected a non-negative number of seconds.");
            }
            else
                throw std::runtime_error("Usage: ComputeShaders.exe [--warp] [--capture file.png] [--time seconds]");
        }
        result = Run(instance, show, warp, capturePath);
    }
    catch (const std::exception& error)
    {
        OutputDebugStringA(error.what());
        if (argc == 1)
            MessageBoxA(nullptr, error.what(), "ComputeShaders", MB_OK | MB_ICONERROR);
        else
            std::fprintf(stderr, "%s\n", error.what());
    }
    if (SUCCEEDED(com))
        CoUninitialize();
    LocalFree(argv);
    return result;
}
