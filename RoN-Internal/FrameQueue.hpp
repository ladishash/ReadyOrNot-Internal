#pragma once
#include <algorithm>
#include <deque>
#include <utility>

// Holds finished frames until the game's own picture has caught up with them.
// The game calculates a frame well before it reaches the screen, so showing our shapes
// right away puts them ahead of the picture. All times are in milliseconds.
template <typename T>
class FrameQueue
{
public:
    void Push(T Frame, double Now)
    {
        // Smooth the frame time, ignoring pauses and loading screens
        const double Interval = Now - LastPush;
        if (!Frames.empty() || LastPush > 0)
        {
            if (Interval > 0.5 && Interval < 100.0) FrameTime += (Interval - FrameTime) * 0.1;
        }
        LastPush = Now;
        Frames.push_back({ std::move(Frame), Now });
        if (Frames.size() > 32) Frames.pop_front();
    }

    // Moves the newest frame that is due into Out. False if nothing new is due yet.
    bool Pop(T& Out, double Now, double HoldFrames)
    {
        bool bFound = false;
        while (!Frames.empty() && Frames.front().Time + HoldFrames * FrameTime <= Now)
        {
            Out = std::move(Frames.front().Data);
            Frames.pop_front();
            bFound = true;
        }
        return bFound;
    }

    // How long until the next frame is due, or Default if there is none
    double WaitTime(double Now, double HoldFrames, double Default) const
    {
        if (Frames.empty()) return Default;
        return std::clamp(Frames.front().Time + HoldFrames * FrameTime - Now, 0.0, Default);
    }

    double SinceLastPush(double Now) const { return Now - LastPush; }
    double GetFrameTime() const { return FrameTime; }

private:
    struct Entry { T Data; double Time; };
    std::deque<Entry> Frames;
    double LastPush = 0.0;
    double FrameTime = 16.7;
};
