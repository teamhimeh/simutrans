#pragma once
#include "math.h"

namespace s3d {
// Capture the viewing distance once per gesture. Repeatedly picking the new
// view while dragging would make hills, bridges and map edges change the zoom.
struct MinimapPan {
    float distance = 0, altitude = 0;
    bool useHeight = false;

    void begin(const Camera &camera, float focusDistance, float groundLevel) {
        altitude = std::max(.065f, camera.eye.y - groundLevel);
        distance = focusDistance;
        useHeight = camera.forward().y >= 0;
        if (distance <= 0) {
            // The centre ray may miss the map. Estimate its range using local
            // ground, keeping it finite when the horizon is in the crosshairs.
            useHeight = -camera.forward().y < std::sin(camera.verticalFov * .4f);
            distance = useHeight ? altitude / std::tan(camera.verticalFov * .4f)
                                 : altitude / -camera.forward().y;
        }
    }

    Vec3 eyeAt(const Camera &camera, Vec3 target, float width, float depth) const {
        Vec3 forward = camera.forward();
        if (useHeight) {
            // Looking at the sky has no ground intersection. Keep the user's
            // pitch and eye height and pan along the horizontal bearing.
            forward = camera.horizontalForward();
            target.y += altitude;
        }
        // Shorten the offset along the view ray at the world limits. Clamping
        // X/Z individually would slide the selected tile away from the centre.
        float range = distance;
        auto limit = [&](float component, float position, float size) {
            if (component > 0)
                range = std::min(range, (position + Camera::mapMargin) / component);
            else if (component < 0)
                range = std::min(range, (size + Camera::mapMargin - position) / -component);
        };
        limit(forward.x, target.x, width);
        limit(forward.z, target.z, depth);
        if (forward.y < 0)
            range = std::min(range, (Camera::maxHeight - target.y) / -forward.y);
        return target - forward * range;
    }
};
} // namespace s3d
