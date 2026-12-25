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
        Vec Location{}, Forward{ 1, 0, 0 }, Right{ 0, 1, 0 };

        // Unreal angles, in degrees
        static Camera From(Vec Location, double Pitch, double Yaw)
        {
            const double P = Pitch * 3.14159265358979 / 180.0, Y = Yaw * 3.14159265358979 / 180.0;
            return { Location,
                     { std::cos(P) * std::cos(Y), std::cos(P) * std::sin(Y), std::sin(P) },
                     { -std::sin(Y), std::cos(Y), 0.0 } };
        }

        double Depth(Vec Point) const { return Dot(Sub(Point, Location), Forward); }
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
