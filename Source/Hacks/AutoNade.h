#pragma once

#include <algorithm>
#include <cmath>

#include "GrenadeMath.h"

// Finds a throw that hurts enemies, and says which buttons it takes. No game code in here.
namespace auto_nade
{

// Damage of an HE grenade to a player this far away, before walls. The game takes a bell curve.
[[nodiscard]] inline float heDamage(float distance, bool armor) noexcept
{
    constexpr float damage = 99.0f, radius = 350.0f, deviation = radius / 3.0f;
    if (!(distance < radius))
        return 0.0f;
    return damage * std::exp(-distance * distance / (2.0f * deviation * deviation)) * (armor ? 0.6f : 1.0f);
}

// How well a fire that starts here burns somebody standing there, 1 is right at the feet
[[nodiscard]] inline float fireHit(const csgo::Vector& fire, const csgo::Vector& feet) noexcept
{
    constexpr float radius = 120.0f, height = 50.0f; // it spreads a bit further, but takes its time
    const float x = fire.x - feet.x, y = fire.y - feet.y, distance = std::sqrt(x * x + y * y);
    return std::abs(fire.z - feet.z) < height && distance < radius ? 1.0f - distance / radius * 0.8f : 0.0f;
}

struct Throw {
    csgo::Vector position;
    csgo::Vector velocity;
};

struct Aim {
    float pitch = 0.0f; // of the view
    float yaw = 0.0f;
    float strength = 1.0f; // 1: attack held, 0: the second attack, 0.5: both
};

// Where the grenade leaves the hand, and how fast. trace: like GrenadeMath::simulate
template <typename TraceFunction>
[[nodiscard]] Throw startOf(csgo::Vector eyes, const Aim& aim, const csgo::Vector& playerVelocity, TraceFunction&& trace) noexcept
{
    const auto forward = csgo::Vector::fromAngle({ GrenadeMath::viewToThrowPitch(aim.pitch), aim.yaw, 0.0f });
    constexpr float reach = 22.0f, back = 6.0f, lowerIfWeak = 12.0f;
    eyes.z -= lowerIfWeak * (1.0f - aim.strength);
    const auto hit = trace(eyes, eyes + forward * reach);
    return { eyes + forward * (reach * hit.fraction - back), forward * GrenadeMath::throwSpeed(aim.strength) + playerVelocity * GrenadeMath::playerVelocityShare };
}

// Between bounces the way is a parabola, and steps of this length follow it to a fifth of a unit
inline constexpr float roughStep = 1.0f / 16.0f;

// View angles for a throw that goes where this one would go from somebody who stands still
[[nodiscard]] inline Aim whileMoving(const Aim& aim, const csgo::Vector& playerVelocity) noexcept
{
    const auto angles = GrenadeMath::superTossAngles({ aim.pitch, aim.yaw, 0.0f }, playerVelocity, aim.strength);
    return angles.has_value() ? Aim{ angles->x, angles->y, aim.strength } : aim;
}

enum class Why { Beside, Covered, HurtsUs, InTheAir, TooFarToTurn };

struct Judged {
    float worth = 0.0f; // 0: no use
    float miss = 1.0e6f; // how far from being of use, for the way to a better one
    Why why = Why::Beside;

    [[nodiscard]] bool betterThan(const Judged& other) const noexcept { return worth != other.worth ? worth > other.worth : miss < other.miss; }
};

// Tries a few throws per command and gets better from command to command
class Search {
public:
    // Before trying: what the best one is worth now, everybody may have moved. evaluate(aim) -> Judged
    template <typename Evaluate>
    void update(Evaluate&& evaluate) noexcept
    {
        if (hasBest)
            now = evaluate(best);
        ++commands;
        foundFor = now.worth > 0.0f ? foundFor + 1 : std::max(foundFor - 3, 0); // one bad moment is no reason to start again
    }

    template <typename Evaluate>
    void tryOne(float yawToEnemy, Evaluate&& evaluate) noexcept
    {
        // evenly spread numbers from 0 to 1, better than random ones
        ++number;
        const float a = fraction(0.7548777f * static_cast<float>(number % 4096)), b = fraction(0.5698403f * static_cast<float>(number % 4096));

        Aim next;
        if (number - started > 8 && number % 3 != 0) { // near the best one, the closer it is the smaller the steps
            constexpr float shares[]{ 1.0f, 0.35f, 0.12f };
            const float width = (now.worth > 0.0f ? 6.0f : std::clamp(now.miss * 0.08f, 2.0f, 15.0f)) * shares[number / 3 % 3];
            next = { best.pitch + (a * 2.0f - 1.0f) * width, best.yaw + (b * 2.0f - 1.0f) * width, best.strength };
        } else { // most of them towards the enemy, some against a wall at the side
            constexpr float strengths[]{ 1.0f, 0.5f, 1.0f, 0.0f };
            const float side = b * 2.0f - 1.0f;
            next = { lowest + (highest - lowest) * a, yawToEnemy + side * std::abs(side) * widest, strengths[number / (number - started > 8 ? 3 : 1) % 4] };
        }
        next.pitch = std::clamp(next.pitch, highest, lowest);

        if (const auto judged = evaluate(next); judged.betterThan(now)) {
            now = judged;
            best = next;
            hasBest = true;
            if (judged.betterThan(closestYet))
                closestYet = judged;
        }
        if (now.worth > 0.0f || now.miss < missBefore * 0.9f) {
            missBefore = now.miss;
            sinceBetter = 0;
        } else if (++sinceBetter > 30) { // a dead end, start somewhere else
            now = { };
            missBefore = now.miss;
            hasBest = false;
            foundFor = 0;
            sinceBetter = 0;
            started = number;
        }
    }

    void forget() noexcept { *this = { }; }

    [[nodiscard]] const Aim& aim() const noexcept { return best; }
    [[nodiscard]] float worth() const noexcept { return now.worth; }
    [[nodiscard]] const Judged& closest() const noexcept { return closestYet; } // of all, also when it started somewhere else since
    // Good, and time enough to look for a better one. mostWorth: more is impossible
    [[nodiscard]] bool ready(float mostWorth) const noexcept { return now.worth > 0.0f && (foundFor >= 6 || now.worth >= mostWorth * 0.9f); }
    [[nodiscard]] int searchedFor() const noexcept { return commands; }
    [[nodiscard]] int tried() const noexcept { return static_cast<int>(number); }

private:
    static constexpr float highest = -88.0f, lowest = 35.0f, widest = 70.0f; // view pitch, up is below 0

    [[nodiscard]] static float fraction(float x) noexcept { return x - std::floor(x); }

    Aim best;
    Judged now;
    Judged closestYet;
    bool hasBest = false;
    unsigned number = 0;
    unsigned started = 0;
    int sinceBetter = 0;
    float missBefore = 1.0e6f;
    int commands = 0;
    int foundFor = 0;
};

// One tap of the key is enough: it looks for a while, or as long as the key is held. The next tap stops it.
class Wish {
public:
    // busy: the grenade is already on its way to the hand or out of it
    [[nodiscard]] bool update(bool keyDown, bool busy, float time) noexcept
    {
        if (keyDown && !wasDown) {
            wanted = !wanted;
            since = time;
        }
        wasDown = keyDown;
        if (time < since)
            since = time; // the clock started again
        if (wanted && !keyDown && time - since > (busy ? 8.0f : 3.0f))
            wanted = false;
        return wanted;
    }

    void granted() noexcept { wanted = false; }

private:
    bool wasDown = false;
    bool wanted = false;
    float since = 0.0f;
};

// One throw for each time the key is pressed. The weapon stays in the hand until there is a throw.
class Hand {
public:
    enum class Do { Nothing, TakeGrenade, PullPin, Throw, TakeWeapon };

    // hasThrow: the search is ready. pinPulled, leaving: state of the grenade in the hand, leaving when it was let go
    [[nodiscard]] Do update(bool keyHeld, bool hasThrow, bool grenadeInHand, bool pinPulled, bool leaving) noexcept
    {
        if (!keyHeld && step == Step::Done)
            step = Step::Idle;

        switch (step) {
        case Step::Idle:
            if (!keyHeld || !hasThrow)
                return Do::Nothing;
            step = Step::Taking;
            waited = 0;
            [[fallthrough]];
        case Step::Taking:
            if (!keyHeld)
                return giveUp(grenadeInHand);
            if (!grenadeInHand) {
                if (++waited > 128) // it doesn't want to
                    step = Step::Done;
                return Do::TakeGrenade;
            }
            step = Step::Holding;
            [[fallthrough]];
        case Step::Holding:
            if (leaving) {
                step = Step::Leaving;
                return Do::Nothing;
            }
            if (!grenadeInHand) { // the user took another weapon
                step = Step::Done;
                return Do::Nothing;
            }
            if (!keyHeld)
                return giveUp(true);
            if (!pinPulled || !hasThrow)
                return Do::PullPin;
            step = Step::Letting;
            waited = 0;
            return Do::Throw;
        case Step::Letting: // the buttons are up, and there is no way back
            if (grenadeInHand && !leaving && ++waited < 32)
                return Do::Throw;
            step = Step::Leaving;
            [[fallthrough]];
        case Step::Leaving:
            if (leaving && grenadeInHand)
                return Do::Nothing;
            step = Step::Done;
            return Do::TakeWeapon;
        default:
            return Do::Nothing;
        }
    }

    // the angles of the command in which it leaves the hand count
    [[nodiscard]] bool aiming() const noexcept { return step == Step::Holding || onItsWay(); }
    [[nodiscard]] bool onItsWay() const noexcept { return step == Step::Letting || step == Step::Leaving; }
    [[nodiscard]] bool idle() const noexcept { return step == Step::Idle; }
    [[nodiscard]] bool done() const noexcept { return step == Step::Done; }
    void forget() noexcept { *this = { }; }

private:
    enum class Step { Idle, Taking, Holding, Letting, Leaving, Done };

    // another weapon in the hand puts the pin back
    Do giveUp(bool grenadeInHand) noexcept
    {
        step = Step::Done;
        return grenadeInHand ? Do::TakeWeapon : Do::Nothing;
    }

    Step step = Step::Idle;
    int waited = 0;
};

}
