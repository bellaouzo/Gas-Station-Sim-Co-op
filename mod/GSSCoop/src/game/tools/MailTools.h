#pragma once
// Mail row: adds a mail to the host's history only, the way a quest line ahead of the clients' would.
// MailShare carries it to the clients.
#include "game/quests/Mail.h"
#include "ToolSet.h"

namespace gsscoop::game
{

class MailTools final : public ToolSet
{
  public:
    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;
    void forget() override { m_mail.reset(); }

  private:
    ToolResult add(const ToolContext& ctx);

    Mail m_mail;
};

} // namespace gsscoop::game
