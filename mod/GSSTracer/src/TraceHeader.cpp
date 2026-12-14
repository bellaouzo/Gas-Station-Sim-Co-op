#include "TraceHeader.h"

#include <cctype>
#include <format>
#include <fstream>
#include <sstream>
#include <vector>

namespace gsstracer
{
namespace
{

constexpr const char* k_manifest = "appmanifest_1149620.acf";

std::string joined(const std::vector<std::string>& items)
{
    std::string out;
    for (const auto& item : items)
    {
        out += (out.empty() ? "" : ";") + item;
    }
    return out.empty() ? std::string("(none)") : out;
}

std::string safe_name(std::string_view text)
{
    std::string out;
    for (const char c : text)
    {
        const bool ok = std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.';
        out.push_back(ok ? c : '_');
    }
    return out;
}

const char* on_off(bool on)
{
    return on ? "on" : "off";
}

} // namespace

std::string clean_role(std::string_view role)
{
    std::string out;
    for (const char c : role)
    {
        if (std::isalnum(static_cast<unsigned char>(c)))
        {
            out.push_back(c);
        }
    }
    return out;
}

std::string trace_file_name(std::string_view role, std::uint32_t pid, const std::tm& started)
{
    const std::string who = clean_role(role);
    return std::format("trace-{}-{:04}{:02}{:02}-{:02}{:02}{:02}.log", who.empty() ? std::format("pid{}", pid) : who,
                       started.tm_year + 1900, started.tm_mon + 1, started.tm_mday, started.tm_hour, started.tm_min,
                       started.tm_sec);
}

std::string script_file_name(std::string_view function_path)
{
    const auto colon = function_path.find(':');
    const auto owner_end = colon == std::string_view::npos ? function_path.size() : colon;
    const auto dot = function_path.rfind('.', owner_end);
    const auto cls = function_path.substr(dot == std::string_view::npos ? 0 : dot + 1, owner_end - (dot + 1));
    const auto fn = colon == std::string_view::npos ? std::string_view() : function_path.substr(colon + 1);
    std::string name = "script-" + safe_name(cls);
    if (!fn.empty())
    {
        name += "-" + safe_name(fn);
    }
    return name + ".txt";
}

std::string trace_header(const TraceRun& run, const TracerConfig& config, const std::tm& started,
                         std::size_t muted_at_start)
{
    const auto& f = config.filter;
    std::string out;
    out += std::format("# GSSTracer {}  game build {}  role {}  pid {}  started {:04}-{:02}-{:02} {:02}:{:02}:{:02}\n",
                       run.tracer_version, run.game_build, run.role.empty() ? "(none)" : run.role, run.pid,
                       started.tm_year + 1900, started.tm_mon + 1, started.tm_mday, started.tm_hour, started.tm_min,
                       started.tm_sec);
    out += std::format("# filter  include={}  exclude={}  hot={}/s  streak={}\n", joined(f.include_prefixes),
                       joined(f.exclude_substrings), f.hot_calls_per_second, f.per_frame_streak);
    out += std::format("# hooks  script={}  native={}  events={}  native prefix={}\n", on_off(config.hook_script),
                       on_off(config.hook_native), on_off(config.hook_events), config.native_prefix);
    out += std::format("# baseline  seconds={:.0f}  keep={}\n", config.baseline_seconds, joined(f.baseline_keep));
    out +=
        std::format("# params  max length={}  functions={}\n", config.max_value_chars, joined(config.param_functions));
    out += std::format("# sources: S=Blueprint  N=native {}  E=ProcessEvent\n", config.native_prefix);
    out += std::format("# {} functions muted by baseline/hot filter at start\n", muted_at_start);
    out += "# (?) after a path: arguments not readable (the hook saw a frame that is not the function's own)\n";
    return out;
}

std::string manifest_build_id(std::string_view acf_text)
{
    constexpr std::string_view key = "\"buildid\"";
    const auto at = acf_text.find(key);
    if (at == std::string_view::npos)
    {
        return {};
    }
    const auto open = acf_text.find('"', at + key.size());
    const auto close = open == std::string_view::npos ? open : acf_text.find('"', open + 1);
    if (close == std::string_view::npos)
    {
        return {};
    }
    const auto value = acf_text.substr(open + 1, close - open - 1);
    for (const char c : value)
    {
        if (!std::isdigit(static_cast<unsigned char>(c)))
        {
            return {};
        }
    }
    return std::string(value);
}

std::string read_game_build(const std::filesystem::path& from)
{
    std::error_code ec;
    for (auto dir = from; !dir.empty(); dir = dir.parent_path())
    {
        const auto manifest = dir / k_manifest;
        if (std::filesystem::exists(manifest, ec))
        {
            std::ifstream in(manifest);
            std::stringstream text;
            text << in.rdbuf();
            const std::string id = manifest_build_id(text.str());
            return id.empty() ? std::string("unknown") : id;
        }
        if (dir == dir.parent_path())
        {
            break;
        }
    }
    return "unknown";
}

} // namespace gsstracer
