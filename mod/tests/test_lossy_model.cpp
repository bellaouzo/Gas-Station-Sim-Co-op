#include "Check.h"
#include "core/LossModel.h"

#include <cstdint>
#include <utility>
#include <vector>

using namespace gsscoop::core;

namespace
{

Bytes number(std::uint32_t n)
{
    return Bytes{static_cast<std::uint8_t>(n), static_cast<std::uint8_t>(n >> 8), static_cast<std::uint8_t>(n >> 16)};
}

std::uint32_t number_of(const Bytes& b)
{
    return b[0] | (b[1] << 8) | (b[2] << 16);
}

// pushes n packets one time unit apart and returns every one in the order it landed
std::vector<HeldPacket> run(LossModel& model, std::uint32_t n, Channel channel)
{
    std::vector<HeldPacket> out;
    for (std::uint32_t i = 0; i < n; ++i)
    {
        model.push(7, number(i), channel, i);
        for (auto& p : model.take_due(i))
        {
            out.push_back(std::move(p));
        }
    }
    for (auto& p : model.take_due(n + 1000.0))
    {
        out.push_back(std::move(p));
    }
    return out;
}

const LossPolicy k_harsh{9, 2.0, 5.0, 50.0, 50.0};

} // namespace

TEST(loss_model_reliable_is_never_dropped_or_reordered)
{
    LossModel model(k_harsh);
    std::vector<std::uint32_t> reliable;
    for (std::uint32_t i = 0; i < 2000; ++i)
    {
        model.push(1, number(i / 2), i % 2 ? Channel::Unreliable : Channel::Reliable, i * 0.25);
        for (const auto& p : model.take_due(i * 0.25))
        {
            if (p.channel == Channel::Reliable)
            {
                reliable.push_back(number_of(p.data));
            }
        }
    }
    for (const auto& p : model.take_all())
    {
        if (p.channel == Channel::Reliable)
        {
            reliable.push_back(number_of(p.data));
        }
    }
    CHECK_EQ(reliable.size(), std::size_t{1000});
    for (std::uint32_t i = 0; i < reliable.size(); ++i)
    {
        CHECK_EQ(reliable[i], i);
    }
}

TEST(loss_model_drops_and_duplicates_about_as_asked)
{
    LossModel lossy(LossPolicy{1, 0.0, 0.0, 10.0, 0.0});
    const auto landed = run(lossy, 10000, Channel::Unreliable).size();
    CHECK(landed > 8700 && landed < 9300);

    LossModel doubled(LossPolicy{1, 0.0, 0.0, 0.0, 10.0});
    const auto twice = run(doubled, 10000, Channel::Unreliable).size();
    CHECK(twice > 10700 && twice < 11300);
}

TEST(loss_model_jitter_reorders_unreliable_and_can_beat_reliable)
{
    LossModel model(LossPolicy{4, 1.0, 3.0, 0.0, 0.0});
    const auto out = run(model, 200, Channel::Unreliable);
    CHECK_EQ(out.size(), std::size_t{200});
    bool reordered = false;
    for (std::size_t i = 1; i < out.size(); ++i)
    {
        reordered |= number_of(out[i].data) < number_of(out[i - 1].data);
    }
    CHECK(reordered);

    bool overtook = false;
    for (std::uint32_t i = 0; i < 50 && !overtook; ++i)
    {
        LossModel m(LossPolicy{i, 1.0, 3.0, 0.0, 0.0});
        m.push(1, number(0), Channel::Reliable, 0.0);
        m.push(1, number(1), Channel::Unreliable, 0.0);
        const auto first = m.take_all();
        overtook = first.size() == 2 && first[0].channel == Channel::Unreliable;
    }
    CHECK(overtook);
}

TEST(loss_model_same_seed_same_result)
{
    const auto numbers = [](std::uint32_t seed) {
        LossModel model(LossPolicy{seed, 1.0, 2.0, 10.0, 5.0});
        std::vector<std::uint32_t> out;
        for (const auto& p : run(model, 1000, Channel::Unreliable))
        {
            out.push_back(number_of(p.data));
        }
        return out;
    };
    CHECK(numbers(5) == numbers(5));
    CHECK(numbers(5) != numbers(6));
}

TEST(loss_model_holds_until_due_and_hands_back_one_peer)
{
    LossModel model(LossPolicy{1, 1.0, 0.0, 0.0, 0.0});
    model.push(1, number(1), Channel::Reliable, 0.0);
    model.push(2, number(2), Channel::Reliable, 0.0);
    model.push(1, number(3), Channel::Unreliable, 0.0);
    CHECK(model.take_due(0.5).empty());
    const auto one = model.take_peer(1);
    CHECK(one.size() == 2 && number_of(one[0].data) == 1 && number_of(one[1].data) == 3);
    const auto due = model.take_due(1.0);
    CHECK(due.size() == 1 && due[0].peer == 2);
    CHECK(model.empty());
}
