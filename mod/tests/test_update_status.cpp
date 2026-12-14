#include "Check.h"
#include "core/update/UpdateStatus.h"
#include "core/Version.h"

#include <string>

using namespace gsscoop::core;

TEST(update_status_texts)
{
    UpdateStatus s;
    s.current = "0.5.0-beta";
    CHECK_EQ(version_label(s), std::string("0.5.0-beta (dev build)"));
    s.release_build = true;
    CHECK_EQ(version_label(s), std::string("0.5.0-beta"));
    CHECK(update_menu_text(s).empty());
    CHECK(update_panel_text(s).find("AutoUpdate") != std::string::npos);
    s.phase = UpdateStatus::Phase::UpToDate;
    CHECK(update_menu_text(s).empty() && update_button_text(s).empty());

    s.phase = UpdateStatus::Phase::Available;
    s.latest = "0.6.0-beta";
    CHECK(s.can_install());
    CHECK_EQ(update_button_text(s), std::string("Update GSSCoop to 0.6.0-beta"));
    CHECK(update_menu_text(s).find("0.6.0-beta is out") != std::string::npos);
    CHECK(!update_text_is_warning(s));
    s.problem = "it comes with another UE4SS";
    CHECK(!s.can_install() && update_button_text(s).empty() && update_text_is_warning(s));
    CHECK(update_menu_text(s).find("release page") != std::string::npos);
    s.problem.clear();

    s.phase = UpdateStatus::Phase::Downloading;
    s.progress = 0.426f;
    CHECK(!s.can_install());
    CHECK(update_menu_text(s).find("43%") != std::string::npos);
    s.phase = UpdateStatus::Phase::Failed;
    s.detail = "the download failed";
    CHECK(s.can_install() && update_button_text(s) == "Try the update again" && update_text_is_warning(s));
    s.phase = UpdateStatus::Phase::Installed;
    s.detail = "C:\\backup";
    CHECK(!s.can_install() && update_menu_text(s).find("Restart") != std::string::npos);
    CHECK(update_panel_text(s).find("C:\\backup") != std::string::npos);
}

TEST(version_line_texts)
{
    UpdateStatus s;
    CHECK_EQ(version_line(s, true), std::string("GSSCoop ") + k_mod_version);
    s.current = "0.5.0-beta";
    CHECK_EQ(version_line(s, true), std::string("GSSCoop 0.5.0-beta (dev build)"));
    s.release_build = true;
    CHECK_EQ(version_line(s, true), std::string("GSSCoop 0.5.0-beta"));
    s.phase = UpdateStatus::Phase::UpToDate;
    CHECK_EQ(version_line(s, true), std::string("GSSCoop 0.5.0-beta"));
    s.phase = UpdateStatus::Phase::CheckFailed;
    CHECK_EQ(version_line(s, true), std::string("GSSCoop 0.5.0-beta"));

    s.phase = UpdateStatus::Phase::Available;
    s.latest = "0.6.0-beta";
    CHECK_EQ(version_line(s, true), std::string("GSSCoop 0.5.0-beta, update available"));
    CHECK_EQ(version_line(s, false), std::string("GSSCoop 0.5.0-beta"));
    s.problem = "it comes with another UE4SS";
    CHECK_EQ(version_line(s, true), std::string("GSSCoop 0.5.0-beta, update available"));
    s.release_build = false;
    CHECK_EQ(version_line(s, true), std::string("GSSCoop 0.5.0-beta (dev build), update available"));
    CHECK_EQ(version_line(s, false), std::string("GSSCoop 0.5.0-beta (dev build)"));
    s.release_build = true;

    s.phase = UpdateStatus::Phase::Downloading;
    CHECK_EQ(version_line(s, true), std::string("GSSCoop 0.5.0-beta, updating"));
    s.phase = UpdateStatus::Phase::Installing;
    CHECK_EQ(version_line(s, true), std::string("GSSCoop 0.5.0-beta, updating"));
    s.phase = UpdateStatus::Phase::Failed;
    CHECK_EQ(version_line(s, true), std::string("GSSCoop 0.5.0-beta, update available"));
    s.phase = UpdateStatus::Phase::Installed;
    CHECK_EQ(version_line(s, true), std::string("GSSCoop 0.5.0-beta, restart to update"));
    CHECK_EQ(version_line(s, false), std::string("GSSCoop 0.5.0-beta"));
}
