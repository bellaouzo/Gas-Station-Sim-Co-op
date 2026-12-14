#pragma once
// SHA-256 through Windows CNG (bcrypt.dll).
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

namespace gsscoop::platform
{

class Sha256
{
  public:
    Sha256();
    ~Sha256();
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;

    bool ok() const { return m_hash != nullptr; }
    void add(std::span<const std::uint8_t> bytes);
    // Lowercase hex; empty if CNG failed. Call once.
    std::string finish();

  private:
    void* m_alg{};
    void* m_hash{};
    bool m_failed{};
};

std::string sha256_hex(std::span<const std::uint8_t> bytes);
// Empty if the file can't be read.
std::string sha256_file(const std::filesystem::path& path);

} // namespace gsscoop::platform
