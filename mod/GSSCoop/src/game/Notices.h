#pragma once
// Messages sync systems raise for the local player; CoopController shows them as toasts. Game thread only.
#include "core/UiState.h"

#include <string>
#include <utility>
#include <vector>

namespace gsscoop::game
{

struct Notice
{
    std::string text;
    core::ToastKind kind{core::ToastKind::Info};
};

class Notices
{
  public:
    void add(std::string text, core::ToastKind kind = core::ToastKind::Info)
    {
        m_items.push_back(Notice{std::move(text), kind});
    }
    std::vector<Notice> take() { return std::exchange(m_items, {}); }

  private:
    std::vector<Notice> m_items;
};

} // namespace gsscoop::game
