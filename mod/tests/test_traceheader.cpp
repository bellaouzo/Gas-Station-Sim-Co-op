#include "Check.h"
#include "TraceFilter.h"
#include "TraceHeader.h"
#include "TracerConfig.h"

#include <filesystem>
#include <fstream>

using namespace gsstracer;
namespace fs = std::filesystem;

namespace
{

std::tm at(int year, int month, int day, int hour, int min, int sec)
{
    std::tm t{};
    t.tm_year = year - 1900;
    t.tm_mon = month - 1;
    t.tm_mday = day;
    t.tm_hour = hour;
    t.tm_min = min;
    t.tm_sec = sec;
    return t;
}

fs::path fresh_dir(const char* name)
{
    const auto dir = fs::temp_directory_path() / "gsscoop-tests" / name;
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    return dir;
}

} // namespace

TEST(traceheader_file_name_has_role_or_pid)
{
    const auto t = at(2026, 12, 14, 15, 2, 3);
    CHECK_EQ(trace_file_name("host", 42, t), std::string("trace-host-20261214-150203.log"));
    CHECK_EQ(trace_file_name("client 2!", 42, t), std::string("trace-client2-20261214-150203.log"));
    CHECK_EQ(trace_file_name("", 1234, t), std::string("trace-pid1234-20261214-150203.log"));
    CHECK_EQ(trace_file_name("--", 7, t), std::string("trace-pid7-20261214-150203.log"));
}

TEST(traceheader_script_file_name_from_path)
{
    CHECK_EQ(script_file_name("/Game/Blueprints/AI/Task/GoToCash.GoToCash_C:StartTask"),
             std::string("script-GoToCash_C-StartTask.txt"));
    CHECK_EQ(script_file_name("/Game/UI/W.W_C:Handle Random Idles"), std::string("script-W_C-Handle_Random_Idles.txt"));
    CHECK_EQ(script_file_name("Thing"), std::string("script-Thing.txt"));
}

TEST(traceheader_manifest_build_id)
{
    const char* acf = "\"AppState\"\n{\n\t\"appid\"\t\t\"1149620\"\n\t\"buildid\"\t\t\"22000268\"\n}\n";
    CHECK_EQ(manifest_build_id(acf), std::string("22000268"));
    CHECK(manifest_build_id("\"appid\" \"1\"").empty());
    CHECK(manifest_build_id("\"buildid\" \"abc\"").empty());
    CHECK(manifest_build_id("\"buildid\" \"12").empty());
}

TEST(traceheader_reads_build_from_a_folder_above)
{
    const auto root = fresh_dir("tracer-manifest");
    const auto mods = root / "common" / "Gas Station Simulator" / "GSS2" / "Binaries" / "Win64" / "ue4ss" / "Mods";
    fs::create_directories(mods);
    CHECK_EQ(read_game_build(mods), std::string("unknown"));
    std::ofstream(root / "appmanifest_1149620.acf") << "\"AppState\"\n{\n\t\"buildid\"\t\t\"23000001\"\n}\n";
    CHECK_EQ(read_game_build(mods), std::string("23000001"));
}

TEST(traceheader_names_the_run_and_the_filter)
{
    TraceRun run{"0.6.0-beta", "22000268", "host", 99};
    TracerConfig config;
    config.param_functions = {":AddMoney", ":UseItem"};
    const std::string text = trace_header(run, config, at(2026, 12, 14, 9, 5, 0), 12);
    CHECK(text.find("# GSSTracer 0.6.0-beta  game build 22000268  role host  pid 99  started 2026-12-14 09:05:00\n") !=
          std::string::npos);
    CHECK(text.find("include=/Game/;/Script/GSS2.  exclude=ExecuteUbergraph;Tick  hot=30/s  streak=4") !=
          std::string::npos);
    CHECK(text.find("functions=:AddMoney;:UseItem") != std::string::npos);
    CHECK(text.find("keep=(none)") != std::string::npos);
    CHECK(text.find("# 12 functions muted") != std::string::npos);
    run.role.clear();
    CHECK(trace_header(run, config, at(2026, 1, 2, 3, 4, 5), 0).find("role (none)") != std::string::npos);
}

TEST(tracerconfig_reads_dump_script_and_writes_defaults)
{
    const auto dir = fresh_dir("tracer-config");
    const auto ini = dir / "GSSTracer.ini";
    TracerConfig c = load_or_create_tracer_config(ini);
    CHECK(fs::exists(ini));
    CHECK(c.dump_script.empty());
    CHECK_EQ(c.filter.hot_calls_per_second, 30);

    std::ofstream(ini) << "[Filter]\nHotCallsPerSecond=50\n[Debug]\nDumpScript=/Game/A.A_C:Go ; /Game/B.B_C:Stop\n";
    c = load_or_create_tracer_config(ini);
    CHECK_EQ(c.filter.hot_calls_per_second, 50);
    CHECK_EQ(c.dump_script.size(), std::size_t{2});
    CHECK_EQ(c.dump_script[1], std::string("/Game/B.B_C:Stop"));
}

TEST(tracerconfig_new_hooks_only_for_hook_and_path_filters)
{
    TracerConfig a;
    TracerConfig b = a;
    b.filter.hot_calls_per_second = 5;
    b.param_functions = {":AddMoney"};
    b.dump_script = {"/Game/A.A_C:Go"};
    CHECK(!needs_new_hooks(a, b));
    b.filter.exclude_substrings.push_back("Anim");
    CHECK(needs_new_hooks(a, b));
    b = a;
    b.hook_native = false;
    CHECK(needs_new_hooks(a, b));
}

TEST(tracefilter_new_settings_keep_mutes)
{
    FilterSettings s;
    s.hot_calls_per_second = 1;
    s.per_frame_streak = 0;
    TraceFilter f(s);
    CHECK(f.on_call(1, 0.0, 0) == TraceFilter::Verdict::Log);
    CHECK(f.on_call(1, 0.1, 5) == TraceFilter::Verdict::BecameHot);
    s.include_prefixes = {"/Game/"};
    s.hot_calls_per_second = 100;
    f.set_settings(s);
    CHECK_EQ(f.muted_count(), std::size_t{1});
    CHECK(f.on_call(1, 0.2, 9) == TraceFilter::Verdict::Skip);
    CHECK(!f.matches("/Script/GSS2.CashShop:AddMoney"));
}
