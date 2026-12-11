#include "MailListSync.h"

#include <algorithm>
#include <utility>

namespace gsscoop::core
{
namespace
{

bool has(std::span<const MailEntry> local, const std::string& mail)
{
    return std::any_of(local.begin(), local.end(), [&](const MailEntry& e) { return e.mail == mail; });
}

} // namespace

std::vector<MailListEntry> mail_list(std::span<const MailEntry> local)
{
    std::vector<MailListEntry> out;
    std::set<std::string> seen;
    for (auto it = local.rbegin(); it != local.rend() && out.size() < k_max_mails; ++it)
    {
        if (!it->mail.empty() && it->mail.size() <= k_max_mail_path && it->arrived.valid() &&
            seen.insert(it->mail).second)
        {
            out.push_back(MailListEntry{it->mail, it->arrived, it->opened});
        }
    }
    std::reverse(out.begin(), out.end());
    return out;
}

std::optional<std::vector<MailListEntry>> MailListSync::changed(std::span<const MailEntry> local)
{
    auto list = mail_list(local);
    std::set<std::string> classes;
    for (const auto& e : list)
    {
        classes.insert(e.mail);
    }
    if (classes == m_sent)
    {
        return std::nullopt;
    }
    m_sent = std::move(classes);
    return list;
}

std::vector<MailListEntry> missing_mail(std::span<const MailEntry> local, std::span<const MailListEntry> host,
                                        const MailSync& read)
{
    std::vector<MailListEntry> out;
    for (const auto& e : host)
    {
        const bool listed =
            std::any_of(out.begin(), out.end(), [&](const MailListEntry& o) { return o.mail == e.mail; });
        if (!e.mail.empty() && !listed && !has(local, e.mail))
        {
            out.push_back(MailListEntry{e.mail, e.arrived, e.opened || read.knows(e.mail)});
        }
    }
    return out;
}

} // namespace gsscoop::core
