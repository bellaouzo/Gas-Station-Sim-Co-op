#include "Check.h"
#include "core/PerfWindow.h"

using gsscoop::core::HookTime;
using gsscoop::core::PerfWindow;

TEST(perf_window_is_due_once_a_window_has_passed)
{
    PerfWindow w;
    CHECK(!w.due(100.0));
    w.frame(100.0, 0.016, 0.0, 10);
    CHECK(!w.due(100.0 + PerfWindow::k_report_interval - 1.0));
    CHECK(w.due(100.0 + PerfWindow::k_report_interval));
    w.report(100.0 + PerfWindow::k_report_interval, {});
    CHECK(!w.due(100.0 + PerfWindow::k_report_interval + 1.0));
}

TEST(perf_window_reports_fps_long_frames_and_hook_time)
{
    PerfWindow w;
    w.frame(0.0, 0.02, 0.001, 100);
    w.frame(0.0, 0.02, 0.003, 300);
    w.frame(0.0, 0.06, 0.002, 200);
    const std::string line = w.report(30.0, {});
    CHECK(line.find("30 fps") != std::string::npos);
    CHECK(line.find("longest frame 60 ms") != std::string::npos);
    CHECK(line.find("1 of 50 ms") != std::string::npos);
    CHECK(line.find("2.00 ms a frame") != std::string::npos);
    CHECK(line.find("one frame 3.0 ms") != std::string::npos);
    CHECK(line.find("200 game calls") != std::string::npos);
}

TEST(perf_window_lists_the_hooks_that_took_most)
{
    PerfWindow w;
    w.frame(0.0, 0.016, 0.0, 0);
    w.frame(0.0, 0.016, 0.0, 0);
    const std::string line =
        w.report(30.0, {{"a", 4, 0.002}, {"idle", 0, 0.0}, {"b", 10, 0.010}, {"c", 2, 0.001}, {"d", 2, 0.0005}});
    const auto b = line.find("most in b 5.000 ms a frame (5.0 calls)");
    const auto a = line.find(", a 1.000 ms");
    const auto c = line.find(", c 0.500 ms");
    CHECK(b != std::string::npos);
    CHECK(a != std::string::npos && a > b);
    CHECK(c != std::string::npos && c > a);
    CHECK(line.find(", d") == std::string::npos);
    CHECK(line.find("idle") == std::string::npos);
}

TEST(perf_window_names_the_hook_of_the_worst_frame)
{
    PerfWindow w;
    w.frame(0.0, 0.016, 0.002, 0, "ui Hud:Draw", 0.0015);
    w.frame(0.0, 0.050, 0.040, 0, "items Tool:Use", 0.039);
    w.frame(0.0, 0.016, 0.001, 0);
    const std::string line = w.report(30.0, {});
    CHECK(line.find("one frame 40.0 ms, 39.0 of it in items Tool:Use)") != std::string::npos);
    CHECK(line.find("ui Hud:Draw") == std::string::npos);
}
