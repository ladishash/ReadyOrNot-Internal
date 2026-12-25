#pragma once
#include <cmath>

// Camera math for the 2D boxes. No SDK needed, so it can be tested alone.
namespace BoxMath
{
    struct Vec { double X, Y, Z; };

    inline Vec Add(Vec A, Vec B) { return { A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
    inline Vec Sub(Vec A, Vec B) { return { A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
    inline Vec Mul(Vec A, double S) { return { A.X * S, A.Y * S, A.Z * S }; }
    inline double Dot(Vec A, Vec B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }

    // Closest distance in front of the camera (cm) that is still safe to project
    constexpr double NearDepth = 10.0;

    struct Camera {
        Vec Location{}, Forward{ 1, 0, 0 };
        Vec Right{ 0, 1, 0 };                             // Always level, even when the camera is tilted
        Vec ScreenRight{ 0, 1, 0 }, ScreenUp{ 0, 0, 1 };  // Tilts with the camera

        // How the world maps to pixels. Filled in by Calibrate.
        double CenterX = 0, CenterY = 0, ScaleX = 0, ScaleY = 0;
        bool bCalibrated = false;

        // Unreal angles, in degrees
        static Camera From(Vec Location, double Pitch, double Yaw, double Roll = 0.0)
        {
            constexpr double ToRadians = 3.14159265358979 / 180.0;
            const double SP = std::sin(Pitch * ToRadians), CP = std::cos(Pitch * ToRadians);
            const double SY = std::sin(Yaw * ToRadians), CY = std::cos(Yaw * ToRadians);
            const double SR = std::sin(Roll * ToRadians), CR = std::cos(Roll * ToRadians);

            Camera Out;
            Out.Location = Location;
            Out.Forward = { CP * CY, CP * SY, SP };
            Out.Right = { -SY, CY, 0.0 };
            Out.ScreenRight = { SR * SP * CY - CR * SY, SR * SP * SY + CR * CY, -SR * CP };
            Out.ScreenUp = { -(CR * SP * CY + SR * SY), SR * CY - CR * SP * SY, CR * CP };
            return Out;
        }

        double Depth(Vec Point) const { return Dot(Sub(Point, Location), Forward); }

        // Same result as asking the game, without the cost of a game function call
        bool Project(Vec Point, double& X, double& Y) const
        {
            const Vec Offset = Sub(Point, Location);
            const double D = Dot(Offset, Forward);
            if (D <= 0.01) return false;
            X = CenterX + ScaleX * Dot(Offset, ScreenRight) / D;
            Y = CenterY - ScaleY * Dot(Offset, ScreenUp) / D;
            return true;
        }

        // Works out the pixel mapping from three points projected by the game, then checks a fourth.
        // AskGame(Point, X, Y) returns false if it can't project the point.
        template <typename F>
        bool Calibrate(F AskGame)
        {
            bCalibrated = false;
            const Vec Middle = Add(Location, Mul(Forward, 100.0));
            double RightX, RightY, UpX, UpY, CheckX, CheckY, OurX, OurY;
            if (!AskGame(Middle, CenterX, CenterY) ||
                !AskGame(Add(Middle, Mul(ScreenRight, 50.0)), RightX, RightY) ||
                !AskGame(Add(Middle, Mul(ScreenUp, 50.0)), UpX, UpY)) return false;
            ScaleX = (RightX - CenterX) * 2.0;
            ScaleY = (CenterY - UpY) * 2.0;

            const Vec Check = Add(Middle, Add(Mul(ScreenRight, -30.0), Mul(ScreenUp, 20.0)));
            if (!AskGame(Check, CheckX, CheckY) || !Project(Check, OurX, OurY)) return false;
            bCalibrated = ScaleX > 1.0 && ScaleY > 1.0 && std::fabs(OurX - CheckX) < 1.0 && std::fabs(OurY - CheckY) < 1.0;
            return bCalibrated;
        }

        // Could any part of a ball this big be on screen? Never wrongly says no.
        bool CanSee(Vec Point, double Radius) const
        {
            const Vec Offset = Sub(Point, Location);
            const double D = Dot(Offset, Forward);
            if (D < -Radius) return false;
            if (!bCalibrated) return true;

            const double TanX = CenterX / ScaleX, TanY = CenterY / ScaleY;
            return std::fabs(Dot(Offset, ScreenRight)) <= D * TanX + Radius * std::sqrt(1.0 + TanX * TanX) &&
                   std::fabs(Dot(Offset, ScreenUp)) <= D * TanY + Radius * std::sqrt(1.0 + TanY * TanY);
        }
    };

    // One of the 8 corners (0 to 7) of a box with this half size, relative to its center
    inline Vec Corner(Vec Half, int Index)
    {
        return { Index & 1 ? Half.X : -Half.X, Index & 2 ? Half.Y : -Half.Y, Index & 4 ? Half.Z : -Half.Z };
    }

    // If Point is behind the camera, slides it towards Anchor until it is just in front.
    // Anchor must be in front already.
    inline Vec PullInFront(const Camera& Cam, Vec Anchor, Vec Point)
    {
        const double A = Cam.Depth(Anchor), P = Cam.Depth(Point);
        if (P >= NearDepth || A <= NearDepth) return Point;
        return Add(Anchor, Mul(Sub(Point, Anchor), (A - NearDepth) / (A - P)));
    }
}
