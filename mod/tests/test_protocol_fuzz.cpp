#include "Check.h"
#include "ProtocolSamples.h"

#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/Version.h"

#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <string>
#include <variant>

using namespace gsscoop::core;

namespace
{

constexpr std::uint32_t k_seed = 0x6E55C0DEu;
constexpr int k_mutations_per_sample = 400;

// mt19937's output is fixed by the standard but the std distributions are not, so values are picked by hand.
std::size_t pick(std::mt19937& rng, std::size_t n)
{
    return static_cast<std::size_t>(rng() % n);
}

void mutate(std::mt19937& rng, Bytes& b)
{
    static constexpr std::uint8_t k_edge_bytes[] = {0x00, 0x01, 0x7F, 0x80, 0xFE, 0xFF};
    const std::size_t edits = 1 + pick(rng, 4);
    for (std::size_t i = 0; i < edits; ++i)
    {
        const std::size_t op = pick(rng, 6);
        if (b.empty() || op == 4)
        {
            b.insert(b.begin() + static_cast<std::ptrdiff_t>(pick(rng, b.size() + 1)),
                     static_cast<std::uint8_t>(rng()));
            continue;
        }
        const std::size_t at = pick(rng, b.size());
        switch (op)
        {
        case 0:
            b[at] ^= static_cast<std::uint8_t>(1u << pick(rng, 8));
            break;
        case 1:
            b[at] = static_cast<std::uint8_t>(rng());
            break;
        case 2:
            b[at] = k_edge_bytes[pick(rng, std::size(k_edge_bytes))];
            break;
        case 3:
            b.erase(b.begin() + static_cast<std::ptrdiff_t>(at));
            break;
        default:
            // a run of 0xFF makes huge lengths and counts, and NaN floats
            for (std::size_t k = at; k < b.size() && k < at + 4; ++k)
            {
                b[k] = 0xFF;
            }
            break;
        }
    }
}

// Every field is fixed-width or length-prefixed and read back without normalising, and malformed values
// (a bool other than 0 or 1, unsorted DLCs, ...) are rejected, so whatever decodes must re-encode to the
// same bytes. The one exception is a Hello from another protocol version, which keeps only the version.
std::string reencode_problem(const Bytes& bytes, const Message& msg)
{
    if (static_cast<std::uint8_t>(type_of(msg)) != bytes[0])
    {
        return "decoded as another type";
    }
    const auto* hello = std::get_if<HelloMsg>(&msg);
    if (hello && hello->protocol_version != k_protocol_version)
    {
        const auto again = decode(encode(msg));
        const auto* back = again ? std::get_if<HelloMsg>(&*again) : nullptr;
        return back && back->protocol_version == hello->protocol_version ? "" : "foreign Hello lost its version";
    }
    return encode(msg) == bytes ? "" : "re-encoded to different bytes";
}

} // namespace

TEST(protocol_mutated_buffers_decode_safely)
{
    std::mt19937 rng(k_seed);
    const auto samples = gsscoop::test::every_message();
    int accepted = 0;
    int rejected = 0;
    for (std::size_t s = 0; s < samples.size(); ++s)
    {
        const Bytes original = encode(samples[s]);
        for (int n = 0; n < k_mutations_per_sample; ++n)
        {
            Bytes bytes = original;
            mutate(rng, bytes);
            // an exact-size copy, so a read past the end leaves the allocation
            const Bytes exact(bytes.begin(), bytes.end());
            const auto msg = decode(std::span<const std::uint8_t>(exact.data(), exact.size()));
            if (!msg)
            {
                ++rejected;
                continue;
            }
            ++accepted;
            const std::string problem = reencode_problem(exact, *msg);
            if (!problem.empty())
            {
                gsscoop::test::fail(__FILE__, __LINE__,
                                    "sample " + std::to_string(s) + " mutation " + std::to_string(n) + ": " +
                                        problem);
            }
        }
    }
    // both outcomes must happen often, or the mutations aren't reaching the field checks
    CHECK(accepted > 1000);
    CHECK(rejected > 1000);
}
