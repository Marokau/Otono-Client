#pragma once

#include "physics/Field.hpp"

namespace archive {

// Pure camera/render interpolation math, kept independent of Raylib so viewport
// behavior can be regression-tested without opening a window.
Point interpolatePosition(Point previous, Point current, double alpha);
Point followWorldCamera(Point previous, Point target, const Field& field, double delta,
                        double viewportWidth, double viewportHeight);
Point followGameplayCamera(Point previous, Point target, const Field& field, double delta,
                           double viewportWidth, double viewportHeight);

}
