#pragma once
// Minimal self-registering test harness, no external deps.
#include <functional>
#include <iostream>
#include <string>
#include <vector>

namespace gsscoop::test
{

struct Case
{
    const char* name;
    std::function<void()> fn;
};

inline std::vector<Case>& registry()
{
    static std::vector<Case> cases;
    return cases;
}

inline int& failures()
{
    static int count = 0;
    return count;
}

struct Registrar
{
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

inline void fail(const char* file, int line, const std::string& what)
{
    ++failures();
    std::cerr << file << "(" << line << "): FAILED " << what << "\n";
}

} // namespace gsscoop::test

#define GSS_CONCAT2(a, b) a##b
#define GSS_CONCAT(a, b) GSS_CONCAT2(a, b)

#define TEST(name)                                                                                                     \
    static void name();                                                                                                \
    static ::gsscoop::test::Registrar GSS_CONCAT(reg_, name){#name, &name};                                            \
    static void name()

#define CHECK(expr)                                                                                                    \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(expr))                                                                                                   \
            ::gsscoop::test::fail(__FILE__, __LINE__, #expr);                                                          \
    } while (0)

// Copies both sides, since a or b may refer into a temporary that is gone before the compare.
#define CHECK_EQ(a, b)                                                                                                 \
    do                                                                                                                 \
    {                                                                                                                  \
        const auto va_ = (a);                                                                                          \
        const auto vb_ = (b);                                                                                          \
        if (!(va_ == vb_))                                                                                             \
            ::gsscoop::test::fail(__FILE__, __LINE__, std::string(#a " == " #b));                                      \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                                                          \
    do                                                                                                                 \
    {                                                                                                                  \
        const double d_ = static_cast<double>(a) - static_cast<double>(b);                                             \
        if (d_ > (eps) || d_ < -(eps))                                                                                 \
            ::gsscoop::test::fail(__FILE__, __LINE__, std::string(#a " ~= " #b));                                      \
    } while (0)
