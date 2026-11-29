#include "WorldCamera.hpp"

#include <algorithm>
#include <cmath>

namespace archive {
namespace {

double clampAxis(double center, double low, double high, double halfView) {
    if (high - low <= halfView * 2) return (low + high) / 2;
    return std::clamp(center, low + halfView, high - halfView);
}

}

Point interpolatePosition(Point previous, Point current, double alpha) {
    const auto amount = std::clamp(alpha, 0.0, 1.0);
    return {std::lerp(previous.x, current.x, amount), std::lerp(previous.y, current.y, amount)};
}

Point followWorldCamera(Point previous, Point target, const Field& field, double delta,
                        double viewportWidth, double viewportHeight) {
    const auto weight = 1 - std::exp(-8 * std::clamp(delta, 0.0, 1.0));
    return {
        clampAxis(std::lerp(previous.x, target.x, weight), field.left, field.right,
                  std::max(0.0, viewportWidth) / 2),
        clampAxis(std::lerp(previous.y, target.y, weight), field.top, field.bottom,
                  std::max(0.0, viewportHeight) / 2)
    };
}

Point followGameplayCamera(Point previous, Point target, const Field& field, double delta,
                           double viewportWidth, double viewportHeight) {
    // The original client frames the field inside an 800x526 gameplay area. A
    // larger Standalone window reveals additional world around that same
    // camera anchor instead of zooming, stretching, or changing edge clamps.
    constexpr double nativeWidth = 800;
    constexpr double nativeHeight = 526;
    return followWorldCamera(previous, target, field, delta,
                             std::min(std::max(0.0, viewportWidth), nativeWidth),
                             std::min(std::max(0.0, viewportHeight), nativeHeight));
}

}
