#pragma once

// Measures how much time our code takes from the game. F9 writes the result to the log.
namespace Perf
{
    double NowMs();

    // Game thread: time spent in one frame
    void AddFrame(double ScanMs, double DrawMs);

    void Log(bool bFastProjection);
}
