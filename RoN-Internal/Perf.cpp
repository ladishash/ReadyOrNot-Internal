#include "Perf.hpp"
#include "Logger.hpp"
#include <algorithm>
#include <Windows.h>

namespace Perf
{
    struct Window {
        double Started = 0, Ended = 0, Scan = 0, Draw = 0, Worst = 0;
        int Frames = 0;
    };

    // The last full 10 seconds, and the ones being measured now
    static Window Last, Current;

    double NowMs()
    {
        LARGE_INTEGER Frequency, Counter;
        QueryPerformanceFrequency(&Frequency);
        QueryPerformanceCounter(&Counter);
        return Counter.QuadPart * 1000.0 / Frequency.QuadPart;
    }

    void AddFrame(double ScanMs, double DrawMs)
    {
        const double Now = NowMs();
        if (Current.Frames == 0) Current.Started = Now;

        Current.Frames++;
        Current.Scan += ScanMs;
        Current.Draw += DrawMs;
        Current.Worst = (std::max)(Current.Worst, ScanMs + DrawMs);
        Current.Ended = Now;

        if (Now - Current.Started > 10000.0)
        {
            Last = Current;
            Current = {};
        }
    }

    void Log(bool bFastProjection)
    {
        const Window& W = Last.Frames ? Last : Current;
        if (W.Frames < 2) return;

        const double FrameMs = (W.Ended - W.Started) / (W.Frames - 1);
        const double Average = (W.Scan + W.Draw) / W.Frames;
        Logger::Log("[*] Our cost per frame: %.3f ms on average, %.3f ms at worst (finding %.3f, drawing %.3f)",
            Average, W.Worst, W.Scan / W.Frames, W.Draw / W.Frames);
        Logger::Log("[*] That is %.1f%% of a %.1f ms frame (%.0f FPS). Fast projection: %s",
            Average / FrameMs * 100.0, FrameMs, 1000.0 / FrameMs, bFastProjection ? "yes" : "NO");
    }
}
