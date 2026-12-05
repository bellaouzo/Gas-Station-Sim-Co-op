#pragma once
// What every group of Host tools rows gets from HostTools. Game thread only.
#include "core/tools/ToolLog.h"
#include "core/tools/ToolRows.h"
#include "core/Types.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class PuppetManager;

struct ToolContext
{
    double now{};
    RC::Unreal::UObject* controller{};
    RC::Unreal::UObject* pawn{};
    RC::Unreal::UWorld* world{};
    RC::Unreal::UObject* game_state{};
    std::vector<core::PlayerView> players; // the other players in the session
    const PuppetManager* puppets{};
};

struct ToolResult
{
    bool ok{};
    std::string text; // for the panel's log and UE4SS.log
    std::optional<core::UndoStep> undo;
};

inline ToolResult done(std::string text, std::optional<core::UndoStep> undo = std::nullopt)
{
    return {true, std::move(text), std::move(undo)};
}

inline ToolResult failed(std::string text)
{
    return {false, std::move(text), std::nullopt};
}

inline core::ToolRow tool_row(std::string id, core::ToolCategory category, std::string tag, std::string name,
                              std::string meta, std::string verb, bool uses_amount = false)
{
    core::ToolRow row;
    row.id = std::move(id);
    row.category = category;
    row.tag = std::move(tag);
    row.name = std::move(name);
    row.meta = std::move(meta);
    row.verb = std::move(verb);
    row.uses_amount = uses_amount;
    return row;
}

class ToolSet
{
  public:
    virtual ~ToolSet() = default;
    virtual void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) = 0;
    // nullopt if the id isn't one of this set's rows
    virtual std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) = 0;
    // Work a row started that finishes later; the results go to the log like a row's own.
    virtual std::vector<ToolResult> later(const ToolContext&) { return {}; }
    // Called before a map loads.
    virtual void forget() {}
};

} // namespace gsscoop::game
