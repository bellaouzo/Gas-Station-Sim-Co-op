#pragma once
// Mail read on the PC (docs/systems/quests.md, "Implemented: mail read state"); part of the Message variant.
#include "MsgType.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// Lists carry a u8 count and strings a u8 length.
inline constexpr std::size_t k_max_mails = 255;
inline constexpr std::size_t k_max_mail_path = 255;

inline bool valid_mail_list(const std::vector<std::string>& mails)
{
    return mails.size() <= k_max_mails && std::all_of(mails.begin(), mails.end(), [](const std::string& m) {
               return !m.empty() && m.size() <= k_max_mail_path;
           });
}

// Host: every mail class read on the station, on change and to joiners.
struct MailReadMsg
{
    static constexpr MsgType k_type = MsgType::MailRead;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<std::string> mails;

    static constexpr auto k_fields = std::tuple{&MailReadMsg::mails};
    bool valid() const { return valid_mail_list(mails); }
};

// Client: mail its player opened.
struct MailOpenedMsg
{
    static constexpr MsgType k_type = MsgType::MailOpened;
    static constexpr Direction k_dir = Direction::ToHost;
    std::vector<std::string> mails;

    static constexpr auto k_fields = std::tuple{&MailOpenedMsg::mails};
    bool valid() const { return !mails.empty() && valid_mail_list(mails); }
};

} // namespace gsscoop::core
