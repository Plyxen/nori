#pragma once

#include <algorithm>
#include <array>
#include <mutex>
#include <optional>
#include <utility>

#include <CSGO/matrix3x4.h>
#include <CSGO/Vector.h>

#include "../ConfigStructs.h"

struct ShotReplaySettings {
    ColorToggle body{ theme::strong };
    ColorToggle line{ theme::strong };
    ColorToggle cross{ theme::red }; // the body behind it is bright
    float time = 2.0f;

    [[nodiscard]] bool wanted() const noexcept { return body.enabled || line.enabled || cross.enabled; }
};

[[nodiscard]] const ShotReplaySettings& shotReplaySettings() noexcept;

namespace shot_line
{
    // The part of a line that is in front of the camera, nothing if none is. inFront(point): is it?
    template <typename InFront>
    [[nodiscard]] std::optional<std::pair<csgo::Vector, csgo::Vector>> inFront(csgo::Vector from, csgo::Vector to, InFront inFront) noexcept
    {
        const bool fromVisible = inFront(from), toVisible = inFront(to);
        if (!fromVisible && !toVisible)
            return std::nullopt;
        if (fromVisible && toVisible)
            return std::pair{ from, to };

        auto& behind = fromVisible ? to : from;
        auto seen = fromVisible ? from : to;
        for (int i = 0; i < 20; ++i) {
            const auto middle = (behind + seen) * 0.5f;
            (inFront(middle) ? seen : behind) = middle;
        }
        // a little further away, right at the camera it would be anywhere on the screen
        const auto& other = fromVisible ? from : to;
        const auto way = other - seen;
        const float length = way.length();
        behind = length > 2.0f ? seen + way * (2.0f / length) : seen;
        return std::pair{ from, to };
    }
}

// The last shots at enemies: the body that was shot at stays where it was for a moment, with the bullet's way and the hit.
class ShotReplay {
public:
    enum class Result { Unknown, Hit, Missed };

    struct Shot {
        int id = 0; // 0: none
        float time = 0.0f;
        Result result = Result::Unknown;
        csgo::Vector from{ };
        csgo::Vector to{ };       // the aim point until the server says how far the bullet got
        csgo::Vector hitPoint{ };
        bool arrived = false;     // the server has answered where
    };

    static constexpr int most = 6;
    static constexpr int maxBones = 256;
    static constexpr float answerTime = 1.0f; // without an answer by then, the server didn't fire

    // How visible it is, from 1 down to 0
    [[nodiscard]] static float strength(const Shot& shot, float now, float duration) noexcept
    {
        const float age = now - shot.time;
        if (shot.id == 0 || age < 0.0f || age >= duration || (shot.result == Result::Unknown && age > answerTime))
            return 0.0f;
        const float fade = std::clamp((duration - age) / (duration * 0.4f), 0.0f, 1.0f);
        return shot.result == Result::Missed ? fade * 0.45f : fade;
    }

    // The main thread calls everything but shots(). bones: maxBones of them. Returns the id of the shot.
    int fired(const csgo::Vector& from, const csgo::Vector& aimPoint, float time, const void* model, const csgo::matrix3x4* bones) noexcept
    {
        const int id = ++lastId;
        auto& body = bodies[id % most];
        auto& saved = savedBones[id % most];
        body.model = bones ? model : nullptr;
        body.drawnInFrame = -1;
        if (bones)
            std::copy_n(bones, maxBones, saved.begin());

        const std::scoped_lock lock{ mutex };
        recent[id % most] = { id, time, Result::Unknown, from, aimPoint, aimPoint };
        return id;
    }

    // A bullet can go through something and report several places, the farthest one is where it ended
    void impact(int id, const csgo::Vector& position) noexcept
    {
        const std::scoped_lock lock{ mutex };
        auto& shot = recent[id % most];
        if (id <= 0 || shot.id != id)
            return;
        if (!std::exchange(shot.arrived, true) || (position - shot.from).length() > (shot.to - shot.from).length())
            shot.to = position;

        // the place on the bullet's way that is closest to where we aimed
        auto way = shot.to - shot.from;
        if (const float length = way.length(); length > 0.001f) {
            way /= length;
            shot.hitPoint = shot.from + way * std::clamp((shot.hitPoint - shot.from).dotProduct(way), 0.0f, length);
        }
    }

    void answer(int id, Result result) noexcept
    {
        const std::scoped_lock lock{ mutex };
        if (auto& shot = recent[id % most]; id > 0 && shot.id == id)
            shot.result = result;
    }

    // Calls draw(bones, strength) for the bodies with that model, each one once in a frame. They are drawn together with
    // another player or corpse of the same model, as the game only gives us what it needs for a model while it draws one.
    template <typename Draw>
    void drawBodies(const void* model, int frame, float now, float duration, Draw draw) noexcept
    {
        for (int i = 0; i < most; ++i) {
            auto& body = bodies[i];
            if (!body.model || body.model != model || body.drawnInFrame == frame)
                continue;
            body.drawnInFrame = frame;
            if (const float visible = strength(recent[i], now, duration); visible > 0.0f) // only this thread changes them
                draw(savedBones[i].data(), visible);
        }
    }

    [[nodiscard]] std::array<Shot, most> shots() const noexcept
    {
        const std::scoped_lock lock{ mutex };
        return recent;
    }

private:
    struct Body {
        const void* model = nullptr; // only compared, it may be gone
        int drawnInFrame = -1;
    };

    static inline std::array<std::array<csgo::matrix3x4, maxBones>, most> savedBones; // not in the object, or the DLL file would hold all of it
    std::array<Body, most> bodies{ };
    std::array<Shot, most> recent{ };
    int lastId = 0;
    mutable std::mutex mutex;
};

inline ShotReplay shotReplay;
