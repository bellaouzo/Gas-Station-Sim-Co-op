#pragma once
// Each player's colour and character (docs/systems/players.md). A client sends its choice from GSSCoop.ini,
// again whenever it changes; the host settles everyone's and sends the list to all. The colours go to the
// HUD (player_color) and the characters and colours to the puppets. Game thread only.
#include "core/protocol/StyleMessages.h"
#include "core/sync/PlayerStyles.h"
#include "game/SyncSystem.h"

#include <optional>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::platform
{
struct Config;
}

namespace gsscoop::game
{

class PuppetManager;

class StyleShare final : public SyncSystem
{
  public:
    StyleShare(const platform::Config& config, PuppetManager& puppets) : m_config(config), m_puppets(puppets) {}

    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override;
    void on_left(SyncContext& ctx, core::PlayerId id) override;
    std::string dump() const override;

  private:
    // From the [Player] settings; a name that isn't understood counts as Auto, with one warning.
    core::StyleChoiceMsg own_choice();
    void on_choice(SyncContext& ctx, core::PlayerId from, const core::StyleChoiceMsg& msg);
    void on_styles(const core::PlayerStylesMsg& msg);
    void host_tick(SyncContext& ctx);
    void show(std::vector<core::PlayerStyle> styles);

    const platform::Config& m_config;
    PuppetManager& m_puppets;
    core::StyleBook m_book; // host
    std::vector<core::PlayerStyle> m_shown;
    std::optional<core::StyleChoiceMsg> m_sent; // client: last sent; host: last put in the book for itself
    bool m_dirty{};                             // host: the book changed since it was last settled
    std::string m_warned_colour;
    std::string m_warned_body;
    // The choice parsed from these [Player] values, so the names are only read again when they change.
    std::optional<core::StyleChoiceMsg> m_choice;
    std::string m_choice_colour;
    std::string m_choice_body;
};

} // namespace gsscoop::game
