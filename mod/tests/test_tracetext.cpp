#include "Check.h"

#include "TraceText.h"

using gsstracer::clip;
using gsstracer::narrow;

TEST(tracetext_narrow_replaces_non_ascii)
{
    CHECK_EQ(narrow(L"AddMoney"), std::string("AddMoney"));
    CHECK_EQ(narrow(L"Caf\u00e9"), std::string("Caf?"));
    CHECK(narrow(L"").empty());
}

TEST(tracetext_clip_folds_lines_and_cuts)
{
    CHECK_EQ(clip("(X=1.0,\nY=2.0)", 0), std::string("(X=1.0, Y=2.0)"));
    CHECK_EQ(clip("WAITED_TOO_LONG", 15), std::string("WAITED_TOO_LONG"));
    CHECK_EQ(clip("WAITED_TOO_LONG", 10), std::string("WAITED_..."));
    CHECK_EQ(clip("abcdef", 2), std::string("..."));
}
