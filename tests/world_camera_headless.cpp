#include "WorldCamera.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {

void check(bool condition, const char* failure) {
    if (!condition) throw std::runtime_error(failure);
}

bool close(double left, double right) {
    return std::abs(left - right) < 0.0001;
}

}

int main() try {
    archive::Field field{};
    field.left = -1000;
    field.right = 1000;
    field.top = -600;
    field.bottom = 600;

    const auto start = archive::followWorldCamera({}, {500, 300}, field, 0, 800, 526);
    check(close(start.x, 0) && close(start.y, 0), "Zero-time camera movement was not stable");

    const auto followed = archive::followWorldCamera({}, {500, 300}, field, 1.0 / 60, 800, 526);
    check(followed.x > 0 && followed.x < 500 && followed.y > 0 && followed.y < 300,
          "Camera did not damp toward the player");

    const auto lowerRight = archive::followWorldCamera({}, {1e8, 1e8}, field, 1, 800, 526);
    check(close(lowerRight.x, 600) && close(lowerRight.y, 337),
          "Camera escaped the right or bottom VR boundary");
    const auto upperLeft = archive::followWorldCamera({}, {-1e8, -1e8}, field, 1, 800, 526);
    check(close(upperLeft.x, -600) && close(upperLeft.y, -337),
          "Camera escaped the left or top VR boundary");

    archive::Field narrow{};
    narrow.left = -200;
    narrow.right = 200;
    narrow.top = -100;
    narrow.bottom = 100;
    const auto centered = archive::followWorldCamera({1000, 1000}, {-1000, -1000}, narrow, 1, 800, 526);
    check(close(centered.x, 0) && close(centered.y, 0),
          "Camera did not center a field smaller than the viewport");

    const auto nativeEdge = archive::followGameplayCamera({}, {1e8, 1e8}, field, 1, 800, 526);
    const auto expandedEdge = archive::followGameplayCamera({}, {1e8, 1e8}, field, 1, 1280, 646);
    check(close(nativeEdge.x, expandedEdge.x) && close(nativeEdge.y, expandedEdge.y),
          "Expanded gameplay viewport changed the native camera anchor");
    const auto compactEdge = archive::followGameplayCamera({}, {1e8, 1e8}, field, 1, 640, 406);
    check(close(compactEdge.x, 680) && close(compactEdge.y, 397),
          "Compact gameplay viewport did not use its visible dimensions");

    const auto quarter = archive::interpolatePosition({10, -10}, {30, 30}, 0.25);
    check(close(quarter.x, 15) && close(quarter.y, 0), "Render position interpolation was incorrect");
    const auto clamped = archive::interpolatePosition({10, 20}, {30, 40}, 2);
    check(close(clamped.x, 30) && close(clamped.y, 40), "Render interpolation exceeded the current tick");
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
