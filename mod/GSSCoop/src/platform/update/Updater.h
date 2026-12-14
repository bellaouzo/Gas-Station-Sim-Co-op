#pragma once
// The in-game updater. Looks once for a newer GSSCoop on GitHub; downloads and installs it only when the player
// asks. All of it runs on one worker thread; the game thread reads status() and takes the log lines.
#include "core/update/ReleaseList.h"
#include "core/update/UpdateStatus.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace gsscoop::platform
{

class Updater
{
  public:
    struct Paths
    {
        std::filesystem::path mod_dir;   // Mods/GSSCoop
        std::filesystem::path updates;   // downloads, backups and the list of .old files
        std::filesystem::path ue4ss_dll; // the UE4SS.dll that loaded the mod
    };

    struct LogLine
    {
        bool warning{};
        std::string text;
    };

    Updater(Paths paths, std::string current_version);
    ~Updater();
    Updater(const Updater&) = delete;
    Updater& operator=(const Updater&) = delete;

    // Tidies what the last update left and tells a release build from a dev build; with check, then asks
    // GitHub for the releases. Once.
    void start(bool check);
    // Downloads, checks and installs the offered release. False when there is nothing to install now.
    bool install();
    // Stops a download and waits for the worker. A swap already under way is finished first.
    void stop();

    core::UpdateStatus status() const;
    // Goes up whenever status() changes.
    std::uint64_t revision() const { return m_revision.load(); }
    std::vector<LogLine> take_log();

  private:
    void run_start(bool check);
    void check_releases();
    void run_install(core::ReleaseOffer offer);
    // The verified zip, downloaded or kept from an earlier try; empty on failure (status is set).
    std::filesystem::path fetch_zip(const core::ReleaseOffer& offer);
    void install_zip(const core::ReleaseOffer& offer, const std::filesystem::path& zip);
    void forget_old_downloads();

    template <class Fn> void change(Fn&& fn)
    {
        std::lock_guard lock(m_mutex);
        fn(m_status);
        ++m_revision;
    }
    void fail(std::string why);
    void refuse(std::string why); // the release can't be installed from the game at all
    void log(bool warning, std::string text);

    Paths m_paths;
    mutable std::mutex m_mutex;
    core::UpdateStatus m_status;
    std::optional<core::ReleaseOffer> m_offer;
    std::vector<LogLine> m_log;
    std::atomic<std::uint64_t> m_revision{1};
    std::atomic<bool> m_cancel{false};
    bool m_started{};
    std::thread m_worker;
};

} // namespace gsscoop::platform
