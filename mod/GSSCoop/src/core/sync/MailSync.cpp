#include "MailSync.h"

#include <algorithm>

namespace gsscoop::core
{
namespace
{

bool fits(const std::string& mail)
{
    return !mail.empty() && mail.size() <= k_max_mail_path;
}

} // namespace

std::vector<std::string> MailSync::learn(std::span<const std::string> mails)
{
    std::vector<std::string> added;
    for (const auto& mail : mails)
    {
        if (fits(mail) && m_read.size() < k_max_mails && m_read.insert(mail).second)
        {
            added.push_back(mail);
        }
    }
    return added;
}

std::vector<std::string> MailSync::opened_here(std::span<const MailEntry> local)
{
    std::vector<std::string> opened;
    for (const auto& e : local)
    {
        if (e.opened && !m_read.contains(e.mail))
        {
            opened.push_back(e.mail);
        }
    }
    return learn(opened);
}

std::vector<std::string> MailSync::to_mark(std::span<const MailEntry> local) const
{
    std::vector<std::string> out;
    for (const auto& e : local)
    {
        if (!e.opened && m_read.contains(e.mail) && std::find(out.begin(), out.end(), e.mail) == out.end())
        {
            out.push_back(e.mail);
        }
    }
    return out;
}

std::vector<std::string> MailSync::read_list() const
{
    return {m_read.begin(), m_read.end()};
}

bool any_unread(std::span<const MailEntry> local)
{
    return std::any_of(local.begin(), local.end(), [](const MailEntry& e) { return !e.opened; });
}

} // namespace gsscoop::core
