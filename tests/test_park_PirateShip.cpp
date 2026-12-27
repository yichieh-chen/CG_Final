// The pirate ship: a good player gets through all three rounds with several hearts to spare, nobody does not.
#include "core/Assets.h"
#include "park_player.h"

#include <deque>

namespace {

// Somebody who is slower than the good player by a changing number of steps, and now and then forgets to press.
class SlowHands {
public:
    SlowHands(park::Attraction& ride, std::uint32_t seed, int least, int most, float forgets) : m_ride(ride), m_rng(seed), m_least(least), m_most(most), m_forgets(forgets) {}

    park::Input operator()(const park::Stage& stage, const PassView& view)
    {
        park::Input now = m_ride.autoplay(stage, view);
        // The good player presses only once and then waits for what comes of it: press again only after a while.
        ++m_step;
        if (now.action || now.pressed) {
            if (m_step < m_quietUntil) {
                now.action = now.pressed = false;
            } else {
                m_quietUntil = m_step + 16;
                m_delay = m_least + static_cast<int>(m_rng.uniform() * static_cast<float>(m_most - m_least + 1));
                if (m_rng.uniform() < m_forgets)
                    now.action = now.pressed = false;
            }
        }
        if (m_shown)
            m_kept.pop_front();
        m_shown = true;
        m_kept.push_back(now);
        while (static_cast<int>(m_kept.size()) > m_delay + 1) { // no edge gets lost when the delay shrinks
            const park::Input gone = m_kept.front();
            m_kept.pop_front();
            m_kept.front().action |= gone.action;
            m_kept.front().pressed |= gone.pressed;
        }
        return m_kept.front();
    }

private:
    park::Attraction& m_ride;
    Rng m_rng;
    int m_least, m_most;
    float m_forgets;
    bool m_shown = false; // the first one has been played
    int m_step = 0, m_quietUntil = 0, m_delay = 0;
    std::deque<park::Input> m_kept;
};

// The rules must not care how many pictures there are in a second.
float qualityAt(park::Attraction& ride, float rate)
{
    World world;
    parktest::CountingFx fx;
    Rng rng(3);
    const auto stage = [&]() -> park::Stage { return {world, fx, rng, park::padOf(ride.id()), [](const glm::vec2&) { return 0.0f; }, world.time}; };
    for (int round = 0; round < 3; ++round) {
        park::Stage first = stage();
        ride.begin(first, round);
        for (float seconds = 0.0f; !ride.over(); seconds += 1.0f / rate) {
            CHECK(seconds < 75.0f);
            if (seconds >= 75.0f)
                return 0.0f;
            fx.slowFor -= 1.0f / rate;
            const float dt = (fx.slowFor > 0.0f ? fx.slow : 1.0f) / rate;
            world.time += dt;
            park::Stage now = stage();
            const park::Input input = ride.autoplay(now, park::viewOf(ride.shot(now), 16.0f / 9.0f));
            ride.update(now, input, dt);
        }
    }
    park::Stage last = stage();
    ride.end(last);
    CHECK(fx.hurts <= 2);
    std::printf("%.0f steps in a second: quality %.2f, %d hurts\n", static_cast<double>(rate), static_cast<double>(ride.quality()), fx.hurts);
    return ride.quality();
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    const auto ride = park::makePirateShip();
    for (std::uint32_t seed = 1; seed <= 12; ++seed) {
        const parktest::Result good = parktest::playRide(*ride, seed);
        CHECK(good.finished);
        CHECK(good.quality > 0.6f);
        CHECK(good.hurts <= 2);
        for (const float seconds : good.seconds)
            CHECK(seconds > 20.0f && seconds < 60.0f);
    }

    const auto idle = [](const park::Stage&, const PassView&) { return park::Input{}; };
    for (std::uint32_t seed = 1; seed <= 3; ++seed) {
        const parktest::Result nobody = parktest::playRide(*ride, seed, 150.0f, idle);
        CHECK(nobody.finished);
        CHECK(nobody.hurts >= 3);
        CHECK(nobody.quality < 0.35f);
        for (const float seconds : nobody.seconds)
            CHECK(seconds < 75.0f);
    }

    for (const float rate : {30.0f, 60.0f, 144.0f, 240.0f})
        CHECK(qualityAt(*ride, rate) > 0.6f);

    // A person: up to a tenth of a second behind, unsteadily, and one press in ten does not come.
    for (std::uint32_t seed = 1; seed <= 6; ++seed) {
        SlowHands hands(*ride, seed, 0, 6, 0.1f);
        const parktest::Result person = parktest::playRide(*ride, seed, 150.0f, [&](const park::Stage& stage, const PassView& view) { return hands(stage, view); });
        CHECK(person.finished);
        CHECK(person.quality > 0.5f);
    }

    // Hammering on the key is not a way through the first round.
    int step = 0;
    const auto hammer = [&](const park::Stage&, const PassView&) {
        park::Input input;
        input.action = input.actionHeld = ++step % 7 == 0;
        return input;
    };
    CHECK(parktest::playRide(*ride, 5, 150.0f, hammer).quality < 0.5f);

    // Afterwards the building is a ruin again that moves with nothing but the time.
    World world;
    parktest::CountingFx fx;
    Rng rng(1);
    const park::Stage stage{world, fx, rng, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, 0.0f};
    ride->addBuilding(world, stage, 0.0f);
    const std::vector<Prop> ruin = std::exchange(world.props, {});
    CHECK(!ruin.empty() && ruin.size() <= 30);
    park::makePirateShip()->addBuilding(world, stage, 0.0f);
    CHECK(world.props.size() == ruin.size());
    for (size_t i = 0; i < ruin.size(); ++i)
        CHECK(world.props[i].transform == ruin[i].transform);
}
