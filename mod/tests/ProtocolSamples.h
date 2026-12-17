#pragma once
// At least one valid sample of every message, with no field left at its default where the checks allow it.
// The samples are grouped the way core/protocol's message headers are.
#include "BuildingSamples.h"
#include "CustomerSamples.h"
#include "ProgressSamples.h"
#include "SessionSamples.h"
#include "ShopSamples.h"

#include <vector>

namespace gsscoop::test
{

inline std::vector<core::Message> every_message()
{
    std::vector<core::Message> all;
    for (auto group : {session_samples, shop_samples, customer_samples, building_samples, progress_samples})
    {
        for (auto& msg : group())
        {
            all.push_back(std::move(msg));
        }
    }
    return all;
}

} // namespace gsscoop::test
