#pragma once
// The HUD's icon textures, imported from the mod's ui folder. Game thread only.
#include <Unreal/FWeakObjectPtr.hpp>

#include <filesystem>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HudIcons
{
  public:
    void set_dir(std::filesystem::path dir) { m_dir = std::move(dir); }
    // once, from inside a draw; world_context is any object in the world
    void load(RC::Unreal::UObject* world_context);

    // the 64 px versions above 1.2x scale; null when missing
    RC::Unreal::UObject* players(float ui) const { return pick(m_players, ui); }
    RC::Unreal::UObject* host(float ui) const { return pick(m_host, ui); }

  private:
    static RC::Unreal::UObject* pick(const RC::Unreal::FWeakObjectPtr (&icons)[2], float ui);

    std::filesystem::path m_dir;
    bool m_tried{};
    RC::Unreal::FWeakObjectPtr m_players[2];  // 32 px, 64 px
    RC::Unreal::FWeakObjectPtr m_host[2];
};

} // namespace gsscoop::game
