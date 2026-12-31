#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ResolverLogic.h"

// What we remember about other players from one match to the next, by their Steam ID. It is only kept on this PC.
namespace player_profiles
{

// What somebody's body does. Two configs can look the same and only differ in this.
enum class Habit { Unclear, Left, Right, Switches, SwitchesWhenHit, SwitchesWhenMissed, FollowsView };

[[nodiscard]] inline Habit habitOf(const resolver::Habits& habits) noexcept
{
    if (habits.results < 3)
        return Habit::Unclear;
    if (habits.switching > 0.6f)
        return Habit::Switches;
    if (habits.switchingWhenHit > 0.6f)
        return Habit::SwitchesWhenHit;
    if (habits.switchingWhenMissed > 0.6f)
        return Habit::SwitchesWhenMissed;
    if (habits.followingView > 0.6f)
        return Habit::FollowsView;
    if (habits.sides[resolver::Player::index(1)] > 0.55f)
        return Habit::Left;
    if (habits.sides[resolver::Player::index(-1)] > 0.55f)
        return Habit::Right;
    return Habit::Unclear;
}

// One of the configs somebody uses
struct Setup {
    resolver::Look look;
    resolver::Habits habits;
    std::int64_t lastSeen = 0;
    int uses = 0; // in how many matches, or how often they changed to it
};

// How often a sign was right about somebody
struct SignCount {
    int agreed = 0;  // the body was on the side the sign named
    int against = 0; // it was not
};

struct SignCounts {
    SignCount lowerBody;
    SignCount hidden;
    SignCount viewJump;
    SignCount legs;
    SignCount legsOther; // the legs named the other side than the one we shot at: was the body where we shot?

    [[nodiscard]] bool empty() const noexcept
    {
        return lowerBody.agreed + lowerBody.against + hidden.agreed + hidden.against + viewJump.agreed + viewJump.against == 0 && !anyLegs();
    }
    [[nodiscard]] bool anyLegs() const noexcept { return legs.agreed + legs.against + legsOther.agreed + legsOther.against != 0; }
};

// How much the legs count for the resolver, see resolver::withLegs(). counts: of everybody together.
// How often a side was right says little alone, it depends on how often we are right anyway. What counts is the
// difference between the shots where the legs said the same and those where they said the other side.
[[nodiscard]] inline float legsWeight(const SignCounts& counts) noexcept
{
    constexpr float atFirst = 0.06f; // only decides if nothing else does
    constexpr float most = 0.5f;     // as sure as about 7 of 10
    constexpr float doubt = 5.0f;    // as if there had been this many more results of each kind
    constexpr float mostEarly = 0.2f; // less than what beats the wall, until there are enough results: a few lucky ones must not decide
    constexpr int enough = 30;
    const auto logOdds = [](const SignCount& count) { return std::log((static_cast<float>(count.agreed) + doubt) / (static_cast<float>(count.against) + doubt)); };
    // the legs move the odds up by twice the weight in one case and down by it in the other
    const bool early = counts.legs.agreed + counts.legs.against < enough || counts.legsOther.agreed + counts.legsOther.against < enough;
    return std::clamp(atFirst + (logOdds(counts.legs) - logOdds(counts.legsOther)) * 0.25f, 0.0f, early ? mostEarly : most);
}

// Counts the result of a shot for the signs seen before it. Only signs that named the side we shot at are counted:
// a hit there says the sign was right and a miss that it was wrong. A shot at another side could only ever say
// "wrong" (if it hits), so counting it would make every sign look worse than it is.
// aimedSide: where the resolver had the body. fits: how well the result fits to each side. True if something was counted.
inline bool count(SignCounts& counts, const resolver::Signs& signs, int aimedSide, const resolver::Sides& fits) noexcept
{
    const int said = resolver::verdict(fits, aimedSide);
    if (said == 0)
        return false;

    constexpr int most = 1'000'000;
    bool counted = false;
    const auto add = [&](SignCount& sign, int side) {
        if (side != aimedSide)
            return;
        int& number = said > 0 ? sign.agreed : sign.against;
        number = (std::min)(number + 1, most);
        counted = true;
    };
    add(counts.lowerBody, signs.lowerBody);
    add(counts.hidden, signs.hidden);
    add(counts.viewJump, signs.jumpSide());
    add(counts.legs, signs.legs);
    add(counts.legsOther, -signs.legs);
    return counted;
}

struct Profile {
    std::string name;
    std::string cheat;          // the last one the cheat revealer recognised
    std::int64_t lastSeen = 0;  // seconds since 1970
    int matches = 0;
    bool antiAim = false;
    int shots = 0;              // ours at them
    int hits = 0;
    int heads = 0;
    int kills = 0;              // we killed them
    int deaths = 0;             // they killed us
    SignCounts signs;           // only the legs are used so far, see legsWeight()
    std::vector<Setup> setups;
};

constexpr std::size_t mostSetups = 8;

// What older versions didn't save: below 0 if it isn't known
inline constexpr float resolver::Habits::* newerShares[]{ &resolver::Habits::switchingWhenHit, &resolver::Habits::switchingWhenMissed, &resolver::Habits::followingView };

// The average of several habits. A share somebody doesn't have doesn't count for that share.
struct Average {
    resolver::Habits sum{ .sides = { }, .switchingWhenHit = 0.0f, .switchingWhenMissed = 0.0f, .followingView = 0.0f, .viewSides = { }, .viewMiddle = { } };
    float total = 0.0f;
    std::array<float, std::size(newerShares)> totals{ };

    void add(const resolver::Habits& habits, float weight) noexcept
    {
        for (std::size_t i = 0; i < sum.sides.size(); ++i) {
            sum.sides[i] += habits.sides[i] * weight;
            sum.viewSides[i] += habits.viewSides[i] * weight;
            sum.viewMiddle[i] += habits.viewMiddle[i] * weight;
        }
        sum.switching += habits.switching * weight;
        for (std::size_t i = 0; i < totals.size(); ++i) {
            if (const float share = habits.*newerShares[i]; share >= 0.0f) {
                sum.*newerShares[i] += share * weight;
                totals[i] += weight;
            }
        }
        total += weight;
    }

    // doubt: as if we had also met this many who are on every side equally often. Only call if something was added.
    [[nodiscard]] resolver::Habits get(int results, float doubt = 0.0f) const noexcept
    {
        auto result = sum;
        for (auto* const sides : { &result.sides, &result.viewSides, &result.viewMiddle }) {
            for (auto& side : *sides)
                side = (side + doubt / 3.0f) / (total + doubt);
        }
        result.switching /= total;
        for (std::size_t i = 0; i < totals.size(); ++i)
            result.*newerShares[i] = totals[i] > 0.0f ? result.*newerShares[i] / totals[i] : -1.0f;
        result.results = results;
        return result;
    }
};

using Profiles = std::unordered_map<std::uint64_t, Profile>;

// How often the legs were right about everybody
[[nodiscard]] inline SignCounts together(const Profiles& profiles) noexcept
{
    constexpr int most = 1'000'000; // a file edited by hand must not overflow the sum
    SignCounts all;
    for (const auto& [id, profile] : profiles) {
        for (const auto& [sum, part] : { std::pair{ &all.legs, &profile.signs.legs }, { &all.legsOther, &profile.signs.legsOther } }) {
            sum->agreed = (std::min)(sum->agreed + part->agreed, most);
            sum->against = (std::min)(sum->against + part->against, most);
        }
    }
    return all;
}

// The file can be edited by hand or broken, the resolver should never see such numbers
[[nodiscard]] inline Profile checked(Profile profile) noexcept
{
    for (int* count : { &profile.matches, &profile.shots, &profile.hits, &profile.heads, &profile.kills, &profile.deaths })
        *count = std::clamp(*count, 0, 1'000'000);
    for (SignCount* sign : { &profile.signs.lowerBody, &profile.signs.hidden, &profile.signs.viewJump, &profile.signs.legs, &profile.signs.legsOther }) {
        sign->agreed = std::clamp(sign->agreed, 0, 1'000'000);
        sign->against = std::clamp(sign->against, 0, 1'000'000);
    }

    if (profile.setups.size() > mostSetups)
        profile.setups.resize(mostSetups);
    for (auto& setup : profile.setups) {
        auto& habits = setup.habits;
        const auto valid = [](const resolver::Sides& sides) {
            const float total = sides[0] + sides[1] + sides[2];
            return std::all_of(sides.begin(), sides.end(), [](float side) { return side >= 0.0f && side <= 1.0f; }) && total >= 0.9f && total <= 1.1f; // false for NaN
        };
        if (!(habits.switching >= 0.0f && habits.switching <= 1.0f) || !valid(habits.sides))
            habits = { };
        for (const auto share : newerShares) {
            if (!(habits.*share >= 0.0f && habits.*share <= 1.0f))
                habits.*share = -1.0f;
        }
        if (!valid(habits.viewSides))
            habits.viewSides = resolver::Habits{ }.viewSides;
        if (!valid(habits.viewMiddle))
            habits.viewMiddle = resolver::Habits{ }.viewMiddle;
        habits.results = std::clamp(habits.results, 0, 1000);
        setup.uses = std::clamp(setup.uses, 0, 1'000'000);
        for (float* value : { &setup.look.pitch, &setup.look.jitter, &setup.look.held, &setup.look.bodyBreak }) {
            if (!std::isfinite(*value))
                *value = -1.0f;
        }
        setup.look.pitch = std::clamp(setup.look.pitch, -90.0f, 90.0f);
    }
    // Older versions took every second that looked different for a new setup. Without results they tell nothing, only the last one stays.
    std::vector<Setup> worthIt;
    const auto last = std::max_element(profile.setups.begin(), profile.setups.end(), [](const Setup& a, const Setup& b) { return a.lastSeen < b.lastSeen; });
    for (auto it = profile.setups.begin(); it != profile.setups.end(); ++it) {
        if (it->habits.results || it == last)
            worthIt.push_back(*it);
    }
    profile.setups = std::move(worthIt);
    return profile;
}

// Makes room on servers with thousands of players. First go the ones we know nothing about, then the ones we haven't seen
// for the longest time. Whoever was here in the last hours stays.
inline void forgetOldest(Profiles& profiles, std::size_t limit) noexcept
{
    if (profiles.size() <= limit)
        return;

    std::int64_t newest = 0;
    for (const auto& [id, profile] : profiles)
        newest = (std::max)(newest, profile.lastSeen);

    struct Worth {
        bool known;
        std::int64_t lastSeen;
        std::uint64_t id;
    };
    std::vector<Worth> order;
    order.reserve(profiles.size());
    for (const auto& [id, profile] : profiles) {
        const bool known = profile.shots > 0 || profile.deaths > 0 || !profile.cheat.empty() || newest - profile.lastSeen < 6 * 3600
            || std::any_of(profile.setups.begin(), profile.setups.end(), [](const Setup& setup) { return habitOf(setup.habits) != Habit::Unclear; });
        order.push_back({ known, profile.lastSeen, id });
    }
    const auto firstToGo = order.begin() + static_cast<std::ptrdiff_t>(limit);
    std::nth_element(order.begin(), firstToGo, order.end(), [](const Worth& a, const Worth& b) { return a.known != b.known ? a.known : a.lastSeen > b.lastSeen; });
    for (auto it = firstToGo; it != order.end(); ++it)
        profiles.erase(it->id);
}

// What to expect from somebody who looks like this: all the setups which look the same, the ones used most and last count more
[[nodiscard]] inline resolver::Habits expected(const Profile& profile, const resolver::Look& look) noexcept
{
    std::int64_t newest = 0;
    for (const auto& setup : profile.setups) {
        if (setup.look.similar(look) && setup.habits.results)
            newest = (std::max)(newest, setup.lastSeen);
    }

    Average average;
    float results = 0.0f;
    for (const auto& setup : profile.setups) {
        if (!setup.look.similar(look) || !setup.habits.results)
            continue;
        const float weight = static_cast<float>(std::clamp(setup.uses, 1, 10)) * (setup.lastSeen == newest ? 2.0f : 1.0f);
        average.add(setup.habits, weight);
        results += static_cast<float>(setup.habits.results) * weight;
    }
    return average.total > 0.0f ? average.get(static_cast<int>(results / average.total)) : resolver::Habits{ };
}

// For the first moments, until we have seen how they look today: the setup they used last
[[nodiscard]] inline resolver::Habits lastUsed(const Profile& profile) noexcept
{
    const Setup* last = nullptr;
    for (const auto& setup : profile.setups) {
        if (setup.habits.results && (!last || setup.lastSeen > last->lastSeen))
            last = &setup;
    }
    return last ? last->habits : resolver::Habits{ };
}

// What the players we know do on average: the best first guess for somebody we never met
[[nodiscard]] inline resolver::Habits mostCommon(const Profiles& profiles) noexcept
{
    Average average;
    int known = 0;
    for (const auto& [id, profile] : profiles) {
        const auto habits = lastUsed(profile);
        if (habitOf(habits) == Habit::Unclear)
            continue;
        average.add(habits, 1.0f);
        ++known;
    }
    return known ? average.get((std::min)(known, 8), 2.0f) : resolver::Habits{ };
}

// Follows which setup somebody uses at the moment
struct Watcher {
    static constexpr int enough = 10;   // looks until we know how they usually look, each is a second or more
    static constexpr int isAChange = 6; // looks in a row that don't fit to the ones before

    int current = -1;       // index of the setup, -1 if not known
    int looks = 0;
    int seen = 0;           // since they changed something
    int different = 0;
    bool known = false;     // did we see how they look?
    resolver::Look look;    // the average of about the last ten looks, the way that stands for this setup

    [[nodiscard]] bool settled() const noexcept { return seen >= enough; }

    [[nodiscard]] resolver::Habits habits(const Profile& profile) const noexcept
    {
        return current >= 0 && current < static_cast<int>(profile.setups.size()) ? profile.setups[current].habits : expected(profile, look);
    }

    // Call after every update of the resolver. True if they changed their settings.
    bool update(resolver::Player& player, const Profile& profile) noexcept
    {
        if (player.looks == looks)
            return false;
        looks = player.looks;
        known = true;

        if (!ways[active].fits(player.look)) {
            newer.blend(player.look, 1.0f / static_cast<float>(++different));
            return different >= isAChange && takeNewer(player, profile);
        }
        if (different > 0) { // back again, so that belongs to the same way
            different = 0;
            ways[active].add(newer.look);
        }
        ways[active].add(player.look);
        seen = (std::min)(seen + 1, enough);
        if (active == home)
            look = ways[active].look;

        // until now we took the setup they used last
        if (seen >= 3 && !settled() && player.newResults() == 0 && player.shotsFired() == 0) {
            if (const auto habits = expected(profile, look); habits.results)
                player.startOver(habits);
        }
        return false;
    }

private:
    // One way somebody looks. The same config can look different from second to second, for some people much more than for
    // others, and in one way while they hold an angle and in another one while they run.
    struct Way {
        resolver::Look look;
        float jitterSpread = 0.0f, heldSpread = 0.0f; // variance
        int count = 0;

        [[nodiscard]] bool fits(const resolver::Look& other) const noexcept
        {
            const auto usual = [](float now, float average, float spread, float least) { return std::abs(now - average) <= (std::max)(least, 2.5f * std::sqrt((std::max)(spread, 0.0f))); };
            return count < enough || (usual(other.jitter, look.jitter, jitterSpread, 20.0f) && usual(other.held, look.held, heldSpread, 4.0f));
        }

        void add(const resolver::Look& other) noexcept
        {
            count = (std::min)(count + 1, enough);
            const float share = 1.0f / static_cast<float>(count);
            const float jitter = other.jitter - look.jitter, held = other.held - look.held;
            jitterSpread = (1.0f - share) * (jitterSpread + share * jitter * jitter);
            heldSpread = (1.0f - share) * (heldSpread + share * held * held);
            blend(other, share);
        }

        void blend(const resolver::Look& other, float share) noexcept
        {
            if (share >= 1.0f) {
                look = other;
                return;
            }
            look.pitch += (other.pitch - look.pitch) * share;
            look.jitter += (other.jitter - look.jitter) * share;
            look.held += (other.held - look.held) * share;
            if (other.bodyBreak >= 0.0f)
                look.bodyBreak = look.bodyBreak < 0.0f ? other.bodyBreak : look.bodyBreak + (other.bodyBreak - look.bodyBreak) * share;
        }
    };

    std::array<Way, 4> ways;
    int wayCount = 1;
    int active = 0;
    int home = 0;  // the one that look belongs to
    Way newer;     // the looks that don't fit

    // They look different for a while now. True if that is another config.
    bool takeNewer(resolver::Player& player, const Profile& profile) noexcept
    {
        different = 0;
        const auto habits = expected(profile, newer.look);
        // we know that their body does something else when they look like this
        const auto theirs = habitOf(player.habits());
        const bool otherHabit = theirs != Habit::Unclear && habitOf(habits) != Habit::Unclear && habitOf(habits) != theirs;

        int way = 0;
        while (way < wayCount && (way == active || !ways[way].look.similar(newer.look)))
            ++way;
        const bool usual = way < wayCount || std::any_of(profile.setups.begin(), profile.setups.end(), [&](const Setup& setup) { return setup.look.similar(newer.look); });
        if (way == wayCount) {
            if (wayCount < static_cast<int>(ways.size()))
                ++wayCount;
            else // the first one that isn't in use
                for (way = 0; way == active || way == home; ++way) { }
            ways[way] = newer;
            ways[way].count = isAChange;
        }
        active = way;
        if (usual && !otherHabit)
            return false;

        home = active;
        look = ways[active].look;
        seen = isAChange;
        current = -1;
        // most settings don't change the side, so without a better guess the old one stays, but we trust it less
        player.startOver(habits.results ? habits : player.habits());
        return true;
    }
};

// Where a new setup goes: instead of the one they haven't used for the longest time if there are too many
inline std::vector<Setup>::iterator addSetup(Profile& profile, const Setup& setup) noexcept
{
    if (profile.setups.size() < mostSetups) {
        profile.setups.push_back(setup);
        return std::prev(profile.setups.end());
    }
    // first the ones we know no side of
    const auto oldest = std::min_element(profile.setups.begin(), profile.setups.end(), [](const Setup& a, const Setup& b) {
        const bool aKnown = habitOf(a.habits) != Habit::Unclear, bKnown = habitOf(b.habits) != Habit::Unclear;
        return aKnown != bKnown ? bKnown : a.lastSeen < b.lastSeen;
    });
    *oldest = setup;
    return oldest;
}

// Keeps a look before we know their side, teammates are never shot at. True if it is new.
inline bool rememberLook(Profile& profile, const resolver::Look& look, std::int64_t now) noexcept
{
    if (std::any_of(profile.setups.begin(), profile.setups.end(), [&](const Setup& setup) { return setup.look.similar(look); }))
        return false;
    addSetup(profile, { look, { }, now, 1 });
    return true;
}

// Keeps what we learned with the setup it belongs to, also if it is only a little: most people are shot at once or twice
// in a match. A new habit is a new setup, so the old one isn't lost.
// newResults: how many shots this comes from. settled: whether we saw enough of them to tell setups apart by the look.
// current is the setup they used until now, -1 for none, and is set to the one they use now. True if that is another one.
inline bool remember(Profile& profile, const resolver::Look& look, const resolver::Habits& habits, int newResults, bool settled, std::int64_t now, int& current) noexcept
{
    const auto habit = habitOf(habits);
    if (newResults < 1)
        return false;

    const auto find = [&](auto&& wanted) {
        return std::find_if(profile.setups.begin(), profile.setups.end(), [&](const Setup& setup) { return (!settled || setup.look.similar(look)) && wanted(habitOf(setup.habits)); });
    };
    auto found = find([&](Habit known) { return known == habit; });
    if (found != profile.setups.end()) {
        if (habit == Habit::Unclear) {
            found->habits = habits; // it goes on from what we knew
        } else { // slowly, the last shots before they change something don't fit to it any more
            Average average;
            average.add(found->habits, 0.75f);
            average.add(habits, 0.25f);
            found->habits = average.get((std::max)(found->habits.results, habits.results));
        }
        found->look.bodyBreak = (std::max)(found->look.bodyBreak, look.bodyBreak);
    } else if (found = find([](Habit known) { return known == Habit::Unclear; }); found != profile.setups.end()) {
        found->habits = habits;
    } else {
        // a few unlucky shots look like another habit as well, or like none
        if ((habit == Habit::Unclear || newResults < 8) && find([](Habit) { return true; }) != profile.setups.end())
            return false;
        found = addSetup(profile, { look, habits });
        current = -1;
    }

    found->lastSeen = now;
    const int index = static_cast<int>(found - profile.setups.begin());
    const bool changed = index != current;
    if (changed)
        ++found->uses;
    current = index;
    return changed;
}

// The ones we learned something about, not only how they look
[[nodiscard]] inline int learnedSetups(const Profile& profile) noexcept
{
    return static_cast<int>(std::count_if(profile.setups.begin(), profile.setups.end(), [](const Setup& setup) { return setup.habits.results > 0; }));
}

[[nodiscard]] inline const char* nameOf(Habit habit) noexcept
{
    switch (habit) {
    case Habit::Left: return "stays left";
    case Habit::Right: return "stays right";
    case Habit::Switches: return "switches when shot at";
    case Habit::SwitchesWhenHit: return "switches when hit";
    case Habit::SwitchesWhenMissed: return "switches when missed";
    case Habit::FollowsView: return "changes with the view";
    default: return "side not known yet";
    }
}

// For the menu and the log
[[nodiscard]] inline std::string describe(const resolver::Look& look) noexcept
{
    std::string text = look.pitch > 60.0f ? "looks down" : look.pitch < -60.0f ? "looks up" : "looks ahead";
    if (look.jitter > 12.0f)
        text += ", jitter " + std::to_string(static_cast<int>(look.jitter + 0.5f));
    text += ", holds " + std::to_string(static_cast<int>(look.held + 0.5f)) + " ticks";
    if (look.bodyBreak > 0.5f)
        text += ", breaks lower body";
    return text;
}

}
