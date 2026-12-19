#pragma once
#include "math.h"

namespace s3d {
// The road vehicle and the camera must use one presentation sample. Apply
// a short low-pass filter to the displacement of the entire convoy, never
// to the camera alone. Integrate a linearly moving input so uneven frame
// times do not change the trailing distance at a constant speed.
struct RoadTracking {
    Vec3 previous, offset, heading;
    void reset(Vec3 point) {
        previous = point;
        offset = {};
    }
    Vec3 position() const { return previous + offset; }
    Vec3 update(Vec3 point, float dt, Vec3 forward) {
        const Vec3 delta = point - previous;
        previous = point;
        heading = forward;
        if (dt <= 0 || dt > .2f || dot(delta, delta) > .25f) {
            offset = {};
        } else {
            const auto filter = [&](float tau) {
                const float decay = std::exp(-dt / tau);
                return offset * decay - delta * ((1 - decay) * tau / dt);
            };
            // Reversing at a terminus swaps lanes in one simulation tick.
            // Ease this lateral step independently of the longitudinal lag
            // limit, which keeps the bus near its tile even at high speed.
            const Vec3 side = cross(forward, {0, 1, 0});
            const float lateral = dot(filter(.08f), side);
            offset = filter(.038f);
            offset = offset - side * dot(offset, side);
            constexpr float limit = .06f;
            if (dot(offset, offset) > limit * limit)
                offset = normalize(offset) * limit;
            offset = offset + side * lateral;
        }
        return position();
    }
};

// The aircraft traverses several tiles per second and can reverse direction
// on a single runway square. Filter its full 3D path once for the model and
// its orbit centre. A separate yaw response keeps the user's view independent
// of the aircraft heading, including during a turn across +/- pi.
struct AircraftTracking {
    Vec3 previous, offset, heading;
    // Tangents of the angles applied around the aircraft's centre of gravity.
    // The orbit camera shares the translation only, so its horizon stays level.
    float pitchSlope = 0, bankSlope = 0;
    Vec3 position() const { return previous + offset; }
    void reset(Vec3 point, Vec3 direction) {
        previous = point;
        offset = {};
        heading = normalize(direction);
        pitchSlope = bankSlope = 0;
    }
    Vec3 update(Vec3 point, float dt, Vec3 direction, float clearance = 0) {
        const Vec3 delta = point - previous;
        if (dt <= 0 || dt > .2f || dot(delta, delta) > 64) {
            reset(point, direction);
            return position();
        }
        previous = point;
        // Integrate a linear segment so varying frame times do not vary
        // the apparent speed on a straight climb or descent.
        constexpr float lag = .055f;
        const float decay = std::exp(-dt / lag);
        offset = offset * decay - delta * ((1 - decay) * lag / dt);
        float turnRate = 0;
        if (dot(heading, heading) < .5f)
            heading = normalize(direction);
        else if (dot(direction, direction) > .5f) {
            const float error = std::atan2(cross(heading, direction).y, dot(heading, direction));
            const float step = std::clamp(error * (1 - std::exp(-dt / .08f)), -5 * dt, 5 * dt);
            turnRate = step / dt;
            const float angle = std::atan2(heading.x, heading.z) + step;
            heading = {std::sin(angle), 0, std::cos(angle)};
        }
        // Simutrans compresses altitude changes and turns into a few tiles.
        // Ease into a bounded attitude and level out before touching down.
        const float travel = std::hypot(delta.x, delta.z);
        const float climb = travel > .0001f ? std::clamp(delta.y / travel, -.105f, .20f) : 0;
        const float bank = std::clamp(turnRate * .15f, -.42f, .42f);
        const float blend = 1 - std::exp(-dt / .14f);
        const float lift = std::clamp(clearance * 2.f, 0.f, 1.f);
        pitchSlope = std::clamp(pitchSlope + (climb - pitchSlope) * blend, -.105f*lift, .20f*lift);
        bankSlope = std::clamp(bankSlope + (bank - bankSlope) * blend, -.42f*lift, .42f*lift);
        return position();
    }
};

// A critically damped, frame-rate independent filter follows sampled positions.
// Its second stage also eases the native train's switch of leading position at
// a terminus, instead of converting that discontinuity into a camera jump.
struct FollowCamera {
    Vec3 target, velocity;
    float distance = 2.6f;
    void reset(Vec3 position) {
        target = position;
        velocity = {};
        distance = 2.6f;
    }
    void update(Vec3 position, float dt) {
        if (dot(position - target, position - target) > 64) {
            target = position; // Loading/teleporting is not a journey to animate.
            velocity = {};
        } else {
            constexpr float response = 16;
            dt = std::max(0.f, dt);
            const float decay = std::exp(-response * dt);
            const Vec3 error = target - position;
            const Vec3 step = (velocity + error * response) * dt;
            target = position + (error + step) * decay;
            velocity = (velocity - step * response) * decay;
        }
    }
    // The running train and orbit use exactly one sample. Only the change
    // of anchor at a reversal, coupling, or a large jump needs damping.
    void trackRail(Vec3 previous, Vec3 position, float dt, bool sameLead) {
        const Vec3 travel = position - previous;
        if (sameLead && dot(travel, travel) <= .25f) {
            const Vec3 residual = target - previous;
            if (dot(residual, residual) < 1e-6f) {
                target = position;
                velocity = {};
                return;
            }
            // Carry the remaining transition along with the moving train.
            target = position + residual;
        } else {
            velocity = {};
        }
        update(position, dt);
    }
    void zoom(float amount) { distance = std::clamp(distance - amount, .45f, 32.f); }
    // Measure on the map around the vehicle. Orbiting or zooming must not
    // push nearby stops out of range or pull distant ones into the cab.
    bool stopInRange(float x, float z, bool firstPerson) const {
        const float radius = firstPerson ? 8.f : 12.f;
        const float dx = x - target.x, dz = z - target.z;
        return dx * dx + dz * dz <= radius * radius;
    }
    void apply(Camera &camera) const { camera.eye = target - camera.forward() * distance; }
};

// The seat is fixed to the vehicle, while the direction the user looks in
// is relative to the vehicle. Never pivot the seat when moving the mouse.
struct CabCamera {
    static constexpr float defaultFov = 1.10f;
    Camera body;
    float lookYaw = 0, lookPitch = 0, fov = defaultFov;
    float depression = .105f;
    float orbitYaw = 0, orbitPitch = 0;

    void center() {
        lookYaw = lookPitch = 0;
        fov = defaultFov;
    }
    void enter(const Camera &orbit, Vec3 direction, float pitch, float roll) {
        orbitYaw = orbit.yaw;
        orbitPitch = orbit.pitch;
        center();
        body.yaw = dot(direction, direction) > .001f ? std::atan2(direction.z, direction.x)
                                                     : orbitYaw;
        body.pitch = pitch;
        body.roll = roll;
    }
    void update(Vec3 direction, float pitch, float roll, float dt) {
        // Simutrans can reverse a convoy in one tick at a terminus. Take the
        // shortest angle across the +/-pi boundary, with a bounded turn rate.
        if (dot(direction, direction) > .001f) {
            const Vec3 forward = body.horizontalForward();
            const float error = std::atan2(dot(body.right(), direction), dot(forward, direction));
            const float step = error * (1 - std::exp(-dt / .082f));
            body.yaw += std::clamp(step, -3.8f * dt, 3.8f * dt);
        }
        const float blend = 1 - std::exp(-dt / .13f);
        body.pitch += (pitch - body.pitch) * blend;
        body.roll += (roll - body.roll) * blend;
    }
    void look(float dx, float dy) {
        lookYaw = std::clamp(lookYaw + dx, -2.35f, 2.35f);
        lookPitch = std::clamp(lookPitch + dy, -1.05f, 1.22f);
    }
    void zoom(float amount) { fov = std::clamp(fov - amount * .075f, .56f, 1.4f); }
    void apply(Camera &camera) const {
        camera.eye = body.eye;
        camera.yaw = body.yaw + lookYaw;
        // While looking out the side window, a climb or bank rotates the
        // horizon about a different axis than it does looking straight ahead.
        const float c = std::cos(lookYaw), s = std::sin(lookYaw);
        camera.pitch = std::clamp(lookPitch - depression + body.pitch * c + body.roll * s,
                                  -Camera::pitchLimit, Camera::pitchLimit);
        camera.roll = body.roll * c - body.pitch * s;
        camera.verticalFov = fov;
    }
    void leave(Camera &camera, const FollowCamera &orbit) const {
        camera.yaw = orbitYaw;
        camera.pitch = orbitPitch;
        camera.roll = 0;
        camera.verticalFov = Camera::fov;
        orbit.apply(camera);
    }
};
} // namespace s3d
