#define NOMINMAX
#include "Overlay.hpp"
#include "Config.hpp"
#include "Logger.hpp"
#include "FrameQueue.hpp"
#include <Windows.h>
#undef DrawText // Windows.h renames it, which would also rename Direct2D's DrawText
#include <d2d1.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <timeapi.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "winmm.lib")

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

namespace Overlay
{
    enum class EShape { Line, Rect, Text, CenteredText };

    struct Shape {
        EShape Kind;
        float X1, Y1, X2, Y2, Thickness;
        D2D1_COLOR_F Color;
        std::wstring Text;
    };

    static const wchar_t* const ClassName = L"RoNInternalOverlay";

    // If the game stops sending frames (loading screen, detach), clear after this long
    static constexpr double StaleMs = 250.0;

    // Never destroyed on purpose: if the game closes while the overlay is up, Windows has already
    // ended the thread, and destroying this object would then crash the game on its way out
    static std::thread& WindowThread = *new std::thread;
    static std::atomic<bool> bStop{ false };
    static std::atomic<bool> bActive{ false };
    static std::atomic<bool> bHideFromCapture{ true };

    static std::vector<Shape> Building; // Only touched by the game thread

    static std::mutex FrameMutex;
    static std::condition_variable FrameReady;
    static FrameQueue<std::vector<Shape>> Published;
    static bool bNewFrame = false;

    static std::atomic<float> SyncFrames{ 1.5f };
    static std::atomic<ULONGLONG> ShowSyncUntil{ 0 };

    static double NowMs()
    {
        LARGE_INTEGER Frequency, Counter;
        QueryPerformanceFrequency(&Frequency);
        QueryPerformanceCounter(&Counter);
        return Counter.QuadPart * 1000.0 / Frequency.QuadPart;
    }

    static LRESULT CALLBACK WndProc(HWND Hwnd, UINT Msg, WPARAM W, LPARAM L)
    {
        if (Msg == WM_ERASEBKGND) return 1;
        return DefWindowProcW(Hwnd, Msg, W, L);
    }

    static HWND FindGameWindow()
    {
        HWND Found = nullptr;
        EnumWindows([](HWND Hwnd, LPARAM Param) -> BOOL {
            DWORD Pid = 0;
            GetWindowThreadProcessId(Hwnd, &Pid);
            wchar_t Name[64] = {};
            GetClassNameW(Hwnd, Name, 64);
            if (Pid == GetCurrentProcessId() && IsWindowVisible(Hwnd) && wcscmp(Name, L"UnrealWindow") == 0)
            {
                *reinterpret_cast<HWND*>(Param) = Hwnd;
                return FALSE;
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&Found));
        return Found;
    }

    static HWND CreateOverlayWindow(HINSTANCE Instance)
    {
        WNDCLASSEXW Wc{};
        Wc.cbSize = sizeof(Wc);
        Wc.lpfnWndProc = WndProc;
        Wc.hInstance = Instance;
        Wc.lpszClassName = ClassName;
        RegisterClassExW(&Wc);

        // Transparent + no-activate: clicks go to the game and it keeps focus
        HWND Hwnd = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
            ClassName, L"RoN-Internal Overlay", WS_POPUP,
            0, 0, 1, 1, nullptr, nullptr, Instance, nullptr);
        if (!Hwnd) return nullptr;

        SetLayeredWindowAttributes(Hwnd, 0, 255, LWA_ALPHA);
        MARGINS Margins = { -1, -1, -1, -1 };
        DwmExtendFrameIntoClientArea(Hwnd, &Margins);
        return Hwnd;
    }

    static ID2D1HwndRenderTarget* CreateTarget(ID2D1Factory* Factory, HWND Hwnd, UINT Width, UINT Height)
    {
        // 96 DPI so one unit is one pixel, matching the game's screen positions
        const auto Props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f);
        ID2D1HwndRenderTarget* Target = nullptr;
        Factory->CreateHwndRenderTarget(Props,
            D2D1::HwndRenderTargetProperties(Hwnd, D2D1::SizeU(Width, Height), D2D1_PRESENT_OPTIONS_IMMEDIATELY),
            &Target);
        return Target;
    }

    static void DrawLabel(ID2D1HwndRenderTarget* Target, ID2D1SolidColorBrush* Brush, IDWriteTextFormat* Font, const Shape& S)
    {
        const bool bCentered = S.Kind == EShape::CenteredText;
        Font->SetTextAlignment(bCentered ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING);
        const float Left = bCentered ? S.X1 - 400.0f : S.X1;

        // Dark copy underneath so it stays readable on bright walls
        for (const bool bShadow : { true, false })
        {
            const float Offset = bShadow ? 1.0f : 0.0f;
            Brush->SetColor(bShadow ? D2D1::ColorF(0, 0, 0, S.Color.a) : S.Color);
            Target->DrawText(S.Text.c_str(), (UINT32)S.Text.size(), Font,
                D2D1::RectF(Left + Offset, S.Y1 + Offset, Left + 800.0f + Offset, S.Y1 + 40.0f + Offset), Brush);
        }
    }

    // Returns false if the target was lost and has to be recreated
    static bool DrawShapes(ID2D1HwndRenderTarget* Target, IDWriteTextFormat* Font, const std::vector<Shape>& Shapes)
    {
        ID2D1SolidColorBrush* Brush = nullptr;
        if (FAILED(Target->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &Brush))) return false;

        Target->BeginDraw();
        Target->Clear(D2D1::ColorF(0, 0, 0, 0));
        Target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); // ClearType needs a solid background
        for (const Shape& S : Shapes)
        {
            if (S.Kind == EShape::Text || S.Kind == EShape::CenteredText)
            {
                DrawLabel(Target, Brush, Font, S);
                continue;
            }
            Brush->SetColor(S.Color);
            if (S.Kind == EShape::Rect)
                Target->DrawRectangle(D2D1::RectF(S.X1, S.Y1, S.X2, S.Y2), Brush, S.Thickness);
            else
                Target->DrawLine(D2D1::Point2F(S.X1, S.Y1), D2D1::Point2F(S.X2, S.Y2), Brush, S.Thickness);
        }
        const HRESULT Result = Target->EndDraw();
        Brush->Release();
        return SUCCEEDED(Result);
    }

    static IDWriteTextFormat* CreateLabelFont(IDWriteFactory* Factory)
    {
        IDWriteTextFormat* Font = nullptr;
        if (Factory && SUCCEEDED(Factory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 16.0f, L"", &Font)))
            Font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        return Font;
    }

    static void ApplyCaptureSetting(HWND Hwnd, bool bHide)
    {
        // No fallback to WDA_MONITOR: that records the overlay as a solid black screen
        if (SetWindowDisplayAffinity(Hwnd, bHide ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE))
            Logger::Log("[+] Overlay %s recordings", bHide ? "hidden from" : "visible in");
        else
            Logger::Log("[!] Overlay capture setting failed (error %lu), it WILL show in screen recordings", GetLastError());
    }

    static void Run()
    {
        HINSTANCE Instance = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&WndProc), &Instance);

        ID2D1Factory* Factory = nullptr;
        ID2D1HwndRenderTarget* Target = nullptr;
        IDWriteFactory* TextFactory = nullptr;
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&TextFactory));
        IDWriteTextFormat* Font = CreateLabelFont(TextFactory);
        HWND Hwnd = CreateOverlayWindow(Instance);

        if (!Hwnd || !Font || FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &Factory)))
        {
            Logger::Log("[!] Overlay failed to start, drawing on the game HUD instead");
        }
        else
        {
            bool bHidden = bHideFromCapture;
            ApplyCaptureSetting(Hwnd, bHidden);
            bActive = true;

            timeBeginPeriod(1); // Otherwise Windows can oversleep by a whole frame

            HWND Game = nullptr;
            RECT Placed{};
            bool bShown = false;
            ULONGLONG RaisedAt = 0;
            std::vector<Shape> Shapes;

            while (!bStop)
            {
                MSG Msg;
                while (PeekMessageW(&Msg, nullptr, 0, 0, PM_REMOVE))
                    DispatchMessageW(&Msg);

                {
                    std::unique_lock<std::mutex> Lock(FrameMutex);
                    // Sleep until the next frame is due, but look again if a new one arrives first
                    const double Wait = Published.WaitTime(NowMs(), SyncFrames, 100.0);
                    FrameReady.wait_for(Lock, std::chrono::duration<double, std::milli>(Wait), [] { return bNewFrame || bStop.load(); });
                    bNewFrame = false;

                    const double Now = NowMs();
                    bool bRedraw = Published.Pop(Shapes, Now, SyncFrames);
                    if (!bRedraw && Published.SinceLastPush(Now) > StaleMs)
                    {
                        Shapes.clear();
                        bRedraw = true;
                    }
                    if (!bRedraw) continue;
                }

                if (bHidden != bHideFromCapture)
                {
                    bHidden = bHideFromCapture;
                    ApplyCaptureSetting(Hwnd, bHidden);
                }

                if (!IsWindow(Game)) Game = FindGameWindow();

                // Only show over the game itself, not over other apps after alt-tab. With nothing to draw it
                // hides too, because Windows shows the game with less delay when no window covers it.
                RECT Client{};
                const bool bShow = Game && GetForegroundWindow() == Game && !IsIconic(Game) &&
                    GetClientRect(Game, &Client) && Client.right > 0 && Client.bottom > 0 && !Shapes.empty();
                if (!bShow)
                {
                    if (bShown) ShowWindow(Hwnd, SW_HIDE);
                    bShown = false;
                    continue;
                }

                POINT Origin{ 0, 0 };
                ClientToScreen(Game, &Origin);
                const RECT Wanted{ Origin.x, Origin.y, Origin.x + Client.right, Origin.y + Client.bottom };
                const ULONGLONG Now = GetTickCount64();
                if (bShown && Now - RaisedAt > 500)
                {
                    // The game may have moved itself above us
                    SetWindowPos(Hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                    RaisedAt = Now;
                }
                if (!bShown || !EqualRect(&Wanted, &Placed))
                {
                    SetWindowPos(Hwnd, HWND_TOPMOST, Wanted.left, Wanted.top, Client.right, Client.bottom,
                        SWP_NOACTIVATE | SWP_SHOWWINDOW);
                    if (Target) Target->Resize(D2D1::SizeU(Client.right, Client.bottom));
                    Placed = Wanted;
                    bShown = true;
                }

                if (!Target) Target = CreateTarget(Factory, Hwnd, Client.right, Client.bottom);
                if (Target && !DrawShapes(Target, Font, Shapes))
                {
                    Target->Release();
                    Target = nullptr;
                }
            }
        }

        if (bActive) timeEndPeriod(1);
        bActive = false;
        if (Target) Target->Release();
        if (Factory) Factory->Release();
        if (Font) Font->Release();
        if (TextFactory) TextFactory->Release();
        if (Hwnd) DestroyWindow(Hwnd);
        UnregisterClassW(ClassName, Instance); // The class points into this DLL
    }

    void Apply()
    {
        const auto& Settings = Config::Get().Overlay;
        bHideFromCapture = Settings.bHideFromCapture;
        SyncFrames = Settings.SyncFrames;

        if (!Settings.bEnabled)
        {
            Stop();
        }
        else if (!WindowThread.joinable())
        {
            bStop = false;
            WindowThread = std::thread(Run);
        }
    }

    void Stop()
    {
        if (!WindowThread.joinable()) return;
        {
            std::lock_guard<std::mutex> Lock(FrameMutex);
            bStop = true;
        }
        FrameReady.notify_one();
        WindowThread.join();
    }

    bool IsActive()
    {
        return bActive;
    }

    void BeginFrame()
    {
        Building.clear();
    }

    void ShowSync()
    {
        ShowSyncUntil = GetTickCount64() + 2000;
    }

    void EndFrame()
    {
        if (!bActive) return;

        if (GetTickCount64() < ShowSyncUntil)
        {
            wchar_t Text[64];
            swprintf_s(Text, L"Box sync: %.2f frames", SyncFrames.load());
            AddText(Text, 30.0f, 15.0f, false, 1.0f, 1.0f, 0.0f, 1.0f);
        }
        {
            std::lock_guard<std::mutex> Lock(FrameMutex);
            Published.Push(std::move(Building), NowMs());
            bNewFrame = true;
        }
        Building.clear();
        FrameReady.notify_one();
    }

    void AddLine(float X1, float Y1, float X2, float Y2, float Thickness, float R, float G, float B, float A)
    {
        Building.push_back({ EShape::Line, X1, Y1, X2, Y2, Thickness, { R, G, B, A } });
    }

    void AddText(const std::wstring& Text, float X, float Y, bool bCentered, float R, float G, float B, float A)
    {
        Building.push_back({ bCentered ? EShape::CenteredText : EShape::Text, X, Y, 0, 0, 0, { R, G, B, A }, Text });
    }

    void AddRect(float X, float Y, float Width, float Height, float Thickness, float R, float G, float B, float A)
    {
        Building.push_back({ EShape::Rect, X, Y, X + Width, Y + Height, Thickness, { R, G, B, A } });
    }
}
