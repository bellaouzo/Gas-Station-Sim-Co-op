#include "Inflate.h"

#include <array>

namespace gsscoop::core
{
namespace
{

constexpr int k_max_bits = 15;
constexpr int k_max_lit_codes = 286;
constexpr int k_max_dist_codes = 30;
constexpr int k_fixed_lit_codes = 288;

constexpr std::array<std::uint16_t, 29> k_len_base = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                                      31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr std::array<std::uint8_t, 29> k_len_extra = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                                      2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr std::array<std::uint16_t, 30> k_dist_base = {1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
                                                       33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
                                                       1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr std::array<std::uint8_t, 30> k_dist_extra = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                                       6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

struct Huffman
{
    std::array<std::int16_t, k_max_bits + 1> count{}; // codes of each length
    std::array<std::int16_t, k_fixed_lit_codes> symbol{};
};

struct State
{
    std::span<const std::uint8_t> in;
    std::size_t pos{};
    std::uint32_t bit_buf{};
    int bit_count{};
    bool out_of_input{};
    std::size_t max_out{};
    std::vector<std::uint8_t>* out{};
    std::size_t start{}; // out's size before this stream; distances never reach past it

    int bits(int need)
    {
        std::uint32_t val = bit_buf;
        while (bit_count < need)
        {
            if (pos >= in.size())
            {
                out_of_input = true;
                return 0;
            }
            val |= static_cast<std::uint32_t>(in[pos++]) << bit_count;
            bit_count += 8;
        }
        bit_buf = val >> need;
        bit_count -= need;
        return static_cast<int>(val & ((1u << need) - 1));
    }
};

// 0 for a complete code, more than 0 for an incomplete one, less than 0 for an over-subscribed one.
int construct(Huffman& h, const std::int16_t* lengths, int n)
{
    h.count.fill(0);
    for (int sym = 0; sym < n; ++sym)
    {
        ++h.count[lengths[sym]];
    }
    if (h.count[0] == n)
    {
        return 0;
    }
    int left = 1;
    for (int len = 1; len <= k_max_bits; ++len)
    {
        left <<= 1;
        left -= h.count[len];
        if (left < 0)
        {
            return left;
        }
    }
    std::array<std::int16_t, k_max_bits + 1> offsets{};
    for (int len = 1; len < k_max_bits; ++len)
    {
        offsets[len + 1] = static_cast<std::int16_t>(offsets[len] + h.count[len]);
    }
    for (int sym = 0; sym < n; ++sym)
    {
        if (lengths[sym] != 0)
        {
            h.symbol[offsets[lengths[sym]]++] = static_cast<std::int16_t>(sym);
        }
    }
    return left;
}

int decode(State& s, const Huffman& h)
{
    int code = 0;
    int first = 0;
    int index = 0;
    for (int len = 1; len <= k_max_bits; ++len)
    {
        code |= s.bits(1);
        if (s.out_of_input)
        {
            return -1;
        }
        const int count = h.count[len];
        if (code - count < first)
        {
            return h.symbol[index + (code - first)];
        }
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

bool stored(State& s)
{
    s.bit_buf = 0;
    s.bit_count = 0;
    if (s.pos + 4 > s.in.size())
    {
        return false;
    }
    const unsigned len = s.in[s.pos] | (s.in[s.pos + 1] << 8);
    const unsigned nlen = s.in[s.pos + 2] | (s.in[s.pos + 3] << 8);
    s.pos += 4;
    if (len != (~nlen & 0xFFFFu) || s.pos + len > s.in.size() || s.out->size() + len > s.max_out)
    {
        return false;
    }
    s.out->insert(s.out->end(), s.in.begin() + static_cast<std::ptrdiff_t>(s.pos),
                  s.in.begin() + static_cast<std::ptrdiff_t>(s.pos + len));
    s.pos += len;
    return true;
}

bool codes(State& s, const Huffman& lit, const Huffman& dist)
{
    std::vector<std::uint8_t>& out = *s.out;
    while (true)
    {
        int symbol = decode(s, lit);
        if (symbol < 0)
        {
            return false;
        }
        if (symbol < 256)
        {
            if (out.size() >= s.max_out)
            {
                return false;
            }
            out.push_back(static_cast<std::uint8_t>(symbol));
            continue;
        }
        if (symbol == 256)
        {
            return true;
        }
        symbol -= 257;
        if (symbol >= static_cast<int>(k_len_base.size()))
        {
            return false;
        }
        const std::size_t len = k_len_base[symbol] + static_cast<std::size_t>(s.bits(k_len_extra[symbol]));
        symbol = decode(s, dist);
        if (symbol < 0 || symbol >= static_cast<int>(k_dist_base.size()))
        {
            return false;
        }
        const std::size_t back = k_dist_base[symbol] + static_cast<std::size_t>(s.bits(k_dist_extra[symbol]));
        if (s.out_of_input || back > out.size() - s.start || out.size() + len > s.max_out)
        {
            return false;
        }
        for (std::size_t i = 0; i < len; ++i)
        {
            out.push_back(out[out.size() - back]);
        }
    }
}

bool fixed(State& s)
{
    struct Tables
    {
        Huffman lit, dist;
        Tables()
        {
            std::array<std::int16_t, k_fixed_lit_codes> lengths{};
            for (int sym = 0; sym < k_fixed_lit_codes; ++sym)
            {
                lengths[sym] = sym < 144 ? 8 : sym < 256 ? 9 : sym < 280 ? 7 : 8;
            }
            construct(lit, lengths.data(), k_fixed_lit_codes);
            lengths.fill(5);
            construct(dist, lengths.data(), k_max_dist_codes);
        }
    };
    static const Tables tables;
    return codes(s, tables.lit, tables.dist);
}

bool dynamic(State& s)
{
    constexpr std::array<std::uint8_t, 19> k_order = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    const int nlen = s.bits(5) + 257;
    const int ndist = s.bits(5) + 1;
    const int ncode = s.bits(4) + 4;
    if (s.out_of_input || nlen > k_max_lit_codes || ndist > k_max_dist_codes)
    {
        return false;
    }
    std::array<std::int16_t, k_max_lit_codes + k_max_dist_codes> lengths{};
    for (int i = 0; i < ncode; ++i)
    {
        lengths[k_order[i]] = static_cast<std::int16_t>(s.bits(3));
    }
    Huffman lencode, distcode;
    if (s.out_of_input || construct(lencode, lengths.data(), 19) != 0)
    {
        return false;
    }
    int index = 0;
    while (index < nlen + ndist)
    {
        int symbol = decode(s, lencode);
        if (symbol < 0)
        {
            return false;
        }
        if (symbol < 16)
        {
            lengths[index++] = static_cast<std::int16_t>(symbol);
            continue;
        }
        std::int16_t len = 0;
        if (symbol == 16)
        {
            if (index == 0)
            {
                return false;
            }
            len = lengths[index - 1];
            symbol = 3 + s.bits(2);
        }
        else
        {
            symbol = symbol == 17 ? 3 + s.bits(3) : 11 + s.bits(7);
        }
        if (s.out_of_input || index + symbol > nlen + ndist)
        {
            return false;
        }
        while (symbol--)
        {
            lengths[index++] = len;
        }
    }
    if (lengths[256] == 0)
    {
        return false; // no end-of-block code
    }
    // An incomplete code is only allowed when it has a single symbol.
    int err = construct(lencode, lengths.data(), nlen);
    if (err < 0 || (err > 0 && nlen - lencode.count[0] != 1))
    {
        return false;
    }
    err = construct(distcode, lengths.data() + nlen, ndist);
    if (err < 0 || (err > 0 && ndist - distcode.count[0] != 1))
    {
        return false;
    }
    return codes(s, lencode, distcode);
}

} // namespace

bool inflate(std::span<const std::uint8_t> in, std::size_t max_out, std::vector<std::uint8_t>& out)
{
    State s;
    s.in = in;
    s.max_out = out.size() + max_out;
    s.out = &out;
    s.start = out.size();
    int last = 0;
    do
    {
        last = s.bits(1);
        const int type = s.bits(2);
        if (s.out_of_input)
        {
            return false;
        }
        const bool ok = type == 0 ? stored(s) : type == 1 ? fixed(s) : type == 2 ? dynamic(s) : false;
        if (!ok)
        {
            return false;
        }
    } while (!last);
    return true;
}

} // namespace gsscoop::core
