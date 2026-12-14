#include "Sha256.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
// clang-format off
#include <Windows.h>
#include <bcrypt.h>
// clang-format on

#include <array>
#include <fstream>
#include <vector>

namespace gsscoop::platform
{

Sha256::Sha256()
{
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
    {
        return;
    }
    m_alg = alg;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) >= 0)
    {
        m_hash = hash;
    }
}

Sha256::~Sha256()
{
    if (m_hash)
    {
        BCryptDestroyHash(static_cast<BCRYPT_HASH_HANDLE>(m_hash));
    }
    if (m_alg)
    {
        BCryptCloseAlgorithmProvider(static_cast<BCRYPT_ALG_HANDLE>(m_alg), 0);
    }
}

void Sha256::add(std::span<const std::uint8_t> bytes)
{
    constexpr std::size_t k_chunk = 1u << 30;
    while (m_hash && !m_failed && !bytes.empty())
    {
        const std::size_t n = bytes.size() < k_chunk ? bytes.size() : k_chunk;
        // BCryptHashData does not write to its input despite the non-const parameter.
        auto* data = const_cast<PUCHAR>(bytes.data());
        m_failed = BCryptHashData(static_cast<BCRYPT_HASH_HANDLE>(m_hash), data, static_cast<ULONG>(n), 0) < 0;
        bytes = bytes.subspan(n);
    }
}

std::string Sha256::finish()
{
    std::array<std::uint8_t, 32> digest{};
    if (!m_hash || m_failed ||
        BCryptFinishHash(static_cast<BCRYPT_HASH_HANDLE>(m_hash), digest.data(), static_cast<ULONG>(digest.size()), 0) <
            0)
    {
        return {};
    }
    constexpr const char* k_hex = "0123456789abcdef";
    std::string hex;
    for (const std::uint8_t b : digest)
    {
        hex += k_hex[b >> 4];
        hex += k_hex[b & 0xF];
    }
    return hex;
}

std::string sha256_hex(std::span<const std::uint8_t> bytes)
{
    Sha256 hash;
    hash.add(bytes);
    return hash.finish();
}

std::string sha256_file(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
    {
        return {};
    }
    Sha256 hash;
    std::vector<std::uint8_t> buffer(1 << 16);
    while (in)
    {
        in.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
        hash.add(std::span(buffer.data(), static_cast<std::size_t>(in.gcount())));
    }
    return in.bad() ? std::string{} : hash.finish();
}

} // namespace gsscoop::platform
