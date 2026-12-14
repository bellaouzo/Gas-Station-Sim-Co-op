#include "Updater.h"

#include "core/update/SemVer.h"
#include "core/update/UpdatePlan.h"
#include "core/update/ZipReader.h"
#include "Https.h"
#include "Sha256.h"
#include "UpdateFiles.h"

#include <format>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace gsscoop::platform
{
namespace
{

namespace fs = std::filesystem;

constexpr std::size_t k_max_list_bytes = 8u * 1024 * 1024;
constexpr std::size_t k_backups_kept = 2;
constexpr const char* k_leftovers = "leftovers.txt";

std::string text_of(const fs::path& p)
{
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

std::string safe_name(std::string_view version)
{
    std::string out;
    for (const char c : version)
    {
        const bool ok =
            (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-';
        out += ok ? c : '_';
    }
    return out;
}

fs::path zip_path(const fs::path& updates, std::string_view version)
{
    return updates / ("GSSCoop-" + safe_name(version) + ".zip");
}

std::optional<std::vector<std::uint8_t>> read_whole(const fs::path& path, std::uint64_t max)
{
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec || size > max)
    {
        return std::nullopt;
    }
    std::ifstream in(path, std::ios::binary);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!in || static_cast<std::uint64_t>(in.gcount()) != size)
    {
        return std::nullopt;
    }
    return bytes;
}

bool zip_matches(const fs::path& zip, const core::ReleaseOffer& offer)
{
    std::error_code ec;
    return fs::exists(zip, ec) && fs::file_size(zip, ec) == offer.size && sha256_file(zip) == offer.sha256;
}

} // namespace

Updater::Updater(Paths paths, std::string current_version) : m_paths(std::move(paths))
{
    m_status.current = std::move(current_version);
}

Updater::~Updater()
{
    stop();
}

void Updater::start(bool check)
{
    if (std::exchange(m_started, true))
    {
        return;
    }
    m_worker = std::thread([this, check] { run_start(check); });
}

bool Updater::install()
{
    std::optional<core::ReleaseOffer> offer;
    {
        std::lock_guard lock(m_mutex);
        if (!m_status.can_install() || !m_offer)
        {
            return false;
        }
        offer = m_offer;
        m_status.phase = core::UpdateStatus::Phase::Downloading;
        m_status.progress = 0.0f;
        m_status.detail.clear();
        ++m_revision;
    }
    // Available and Failed are the last thing a run sets, so the worker is done or about to be.
    if (m_worker.joinable())
    {
        m_worker.join();
    }
    m_cancel = false;
    m_worker = std::thread([this, o = std::move(*offer)]() mutable { run_install(std::move(o)); });
    return true;
}

void Updater::stop()
{
    m_cancel = true;
    if (m_worker.joinable())
    {
        m_worker.join();
    }
}

core::UpdateStatus Updater::status() const
{
    std::lock_guard lock(m_mutex);
    return m_status;
}

std::vector<Updater::LogLine> Updater::take_log()
{
    std::lock_guard lock(m_mutex);
    return std::exchange(m_log, {});
}

void Updater::log(bool warning, std::string text)
{
    std::lock_guard lock(m_mutex);
    m_log.push_back({warning, std::move(text)});
}

void Updater::fail(std::string why)
{
    log(true, std::format("update to {} failed: {}", m_offer ? m_offer->version : std::string("?"), why));
    change([&](core::UpdateStatus& s) {
        s.phase = core::UpdateStatus::Phase::Failed;
        s.progress.reset();
        s.detail = std::move(why);
    });
}

void Updater::refuse(std::string why)
{
    log(true, std::format("GSSCoop {} can't be installed from the game: {}",
                          m_offer ? m_offer->version : std::string("?"), why));
    change([&](core::UpdateStatus& s) {
        s.phase = core::UpdateStatus::Phase::Available;
        s.progress.reset();
        s.problem = std::move(why);
    });
}

void Updater::run_start(bool check)
{
    const std::size_t tidied = remove_leftovers(m_paths.mod_dir, m_paths.updates / k_leftovers);
    if (tidied > 0)
    {
        log(false, std::format("removed {} old file(s) the last update left behind", tidied));
    }
    prune_backups(m_paths.updates, k_backups_kept);
    forget_old_downloads();

    std::optional<core::ReleaseMarker> marker;
    if (const auto text = read_whole(m_paths.mod_dir / "release.txt", 4096))
    {
        marker = core::parse_release_marker(std::string(text->begin(), text->end()));
    }
    const std::string dll_hash = sha256_file(m_paths.mod_dir / "dlls" / "main.dll");
    const bool release = core::is_release_install(marker, m_status.current, dll_hash);
    log(false, std::format("GSSCoop {} is {}", m_status.current, release ? "a release build" : "a dev build"));
    change([&](core::UpdateStatus& s) {
        s.release_build = release;
        s.phase = check ? core::UpdateStatus::Phase::Checking : core::UpdateStatus::Phase::Off;
    });
    if (check)
    {
        check_releases();
    }
}

void Updater::check_releases()
{
    std::string text;
    const auto result = https_get(
        core::k_releases_url, "application/vnd.github+json",
        [&](std::span<const std::uint8_t> chunk) {
            if (text.size() + chunk.size() > k_max_list_bytes)
            {
                return false;
            }
            text.append(chunk.begin(), chunk.end());
            return true;
        },
        &m_cancel);
    core::ReleaseCheck found;
    if (result.ok)
    {
        found = core::newest_release(text, m_status.current);
    }
    const std::string error = result.ok ? found.error : result.error;
    if (!error.empty())
    {
        log(true, "could not look for updates: " + error);
        change([&](core::UpdateStatus& s) {
            s.phase = core::UpdateStatus::Phase::CheckFailed;
            s.detail = error;
        });
        return;
    }
    if (!found.offer)
    {
        log(false, "no newer GSSCoop release on GitHub");
        change([](core::UpdateStatus& s) { s.phase = core::UpdateStatus::Phase::UpToDate; });
        return;
    }
    const core::ReleaseOffer& offer = *found.offer;
    log(!offer.problem.empty(), std::format("GSSCoop {} is out ({}){}", offer.version, offer.page,
                                            offer.problem.empty() ? "" : "; " + offer.problem));
    {
        std::lock_guard lock(m_mutex);
        m_offer = offer;
    }
    change([&](core::UpdateStatus& s) {
        s.phase = core::UpdateStatus::Phase::Available;
        s.latest = offer.version;
        s.page = offer.page;
        s.problem = offer.problem;
    });
}

void Updater::run_install(core::ReleaseOffer offer)
{
    log(false, std::format("updating to GSSCoop {} from {}", offer.version, offer.asset_name));
    const fs::path zip = fetch_zip(offer);
    if (!zip.empty())
    {
        install_zip(offer, zip);
    }
}

fs::path Updater::fetch_zip(const core::ReleaseOffer& offer)
{
    std::error_code ec;
    fs::create_directories(m_paths.updates, ec);
    const fs::path zip = zip_path(m_paths.updates, offer.version);
    if (zip_matches(zip, offer))
    {
        log(false, "using the zip downloaded before: " + text_of(zip));
        return zip;
    }
    fs::path part = zip;
    part += ".part";
    std::uint64_t received = 0;
    Sha256 hash;
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        if (!out || !hash.ok())
        {
            fail("could not write to " + text_of(m_paths.updates));
            return {};
        }
        const auto result = https_get(
            offer.asset_url, "application/octet-stream",
            [&](std::span<const std::uint8_t> chunk) {
                if (received + chunk.size() > offer.size)
                {
                    return false;
                }
                out.write(reinterpret_cast<const char*>(chunk.data()), static_cast<std::streamsize>(chunk.size()));
                hash.add(chunk);
                received += chunk.size();
                const float done = static_cast<float>(received) / offer.size;
                change([&](core::UpdateStatus& s) { s.progress = done; });
                return static_cast<bool>(out);
            },
            &m_cancel);
        out.close();
        if (!result.ok || !out)
        {
            fs::remove(part, ec);
            fail(result.ok ? "could not save the download" : "the download failed: " + result.error);
            return {};
        }
    }
    if (received != offer.size || hash.finish() != offer.sha256)
    {
        fs::remove(part, ec);
        fail("the download did not match the size and SHA-256 GitHub gives for it");
        return {};
    }
    fs::rename(part, zip, ec);
    if (ec)
    {
        fail("could not keep the download in " + text_of(m_paths.updates));
        return {};
    }
    log(false, std::format("downloaded {} bytes, SHA-256 checked: {}", received, text_of(zip)));
    return zip;
}

void Updater::install_zip(const core::ReleaseOffer& offer, const fs::path& zip)
{
    change([](core::UpdateStatus& s) {
        s.phase = core::UpdateStatus::Phase::Installing;
        s.progress.reset();
    });
    const auto bytes = read_whole(zip, core::k_max_release_zip);
    const auto entries = bytes ? core::read_zip_entries(*bytes) : std::nullopt;
    if (!entries)
    {
        std::error_code ec;
        fs::remove(zip, ec);
        fail("the zip could not be read");
        return;
    }
    const core::UpdatePlan plan = core::plan_update(*entries);
    if (!plan.problem.empty())
    {
        refuse(plan.problem);
        return;
    }
    if (plan.ue4ss_dll)
    {
        const auto ue4ss = core::extract_zip_entry(*bytes, (*entries)[*plan.ue4ss_dll], core::k_max_update_bytes);
        const std::string installed = sha256_file(m_paths.ue4ss_dll);
        if (!ue4ss || installed.empty() || sha256_hex(*ue4ss) != installed)
        {
            log(false, "to install it by hand, extract " + text_of(zip) + " into GSS2\\Binaries (back up GSSCoop.ini)");
            refuse("it comes with another UE4SS, which has to be installed by hand");
            return;
        }
    }
    std::vector<NewFile> files;
    for (const auto& [index, path] : plan.files)
    {
        auto data = core::extract_zip_entry(*bytes, (*entries)[index], core::k_max_update_bytes);
        if (!data)
        {
            std::error_code ec;
            fs::remove(zip, ec);
            fail("the zip is damaged (" + path + ")");
            return;
        }
        files.push_back({path, std::move(*data)});
    }
    const fs::path backup = new_backup_dir(m_paths.updates, m_status.current);
    const InstallResult result = install_files(m_paths.mod_dir, files, backup, m_paths.updates / k_leftovers);
    if (!result.ok)
    {
        std::error_code ec;
        fs::remove_all(backup, ec);
        fail(result.error);
        return;
    }
    log(false, std::format("installed GSSCoop {} ({} files); the old files are in {}. Restart the game to use it.",
                           offer.version, files.size(), text_of(backup)));
    change([&](core::UpdateStatus& s) {
        s.phase = core::UpdateStatus::Phase::Installed;
        s.detail = text_of(backup);
    });
}

void Updater::forget_old_downloads()
{
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(m_paths.updates, ec))
    {
        const std::string name = text_of(entry.path().filename());
        const bool part = name.ends_with(".zip.part");
        if (!name.starts_with("GSSCoop-") || !(part || name.ends_with(".zip")))
        {
            continue;
        }
        const std::string version = name.substr(8, name.size() - 8 - (part ? 9 : 4));
        if (part || !core::is_newer_version(version, m_status.current))
        {
            fs::remove(entry.path(), ec);
        }
    }
}

} // namespace gsscoop::platform
