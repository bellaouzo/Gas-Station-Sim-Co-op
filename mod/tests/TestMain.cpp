#include "Check.h"

int main()
{
    using namespace gsscoop::test;
    for (const auto& c : registry())
    {
        const int before = failures();
        c.fn();
        std::cout << (failures() == before ? "  ok    " : "  FAIL  ") << c.name << "\n";
    }
    std::cout << registry().size() << " tests, " << failures() << " failed checks\n";
    return failures() == 0 ? 0 : 1;
}
