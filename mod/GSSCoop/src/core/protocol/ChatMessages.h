#pragma once
// Text chat (docs/systems/ui.md, "Chat"); part of the Message variant in Protocol.h. Lines go through the host,
// which cleans them, limits how fast each player may send and stamps the sender.
#include "core/Types.h"
#include "MsgType.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>

namespace gsscoop::core
{

// UTF-8 bytes in one line; strings carry a u8 length.
inline constexpr std::size_t k_max_chat_bytes = 200;

inline bool valid_chat_text(const std::string& text)
{
    return !text.empty() && text.size() <= k_max_chat_bytes;
}

// A client's line, to the host, which passes it on as a ChatLine.
struct ChatSayMsg
{
    static constexpr MsgType k_type = MsgType::ChatSay;
    static constexpr Direction k_dir = Direction::ToHost;
    std::string text;

    static constexpr auto k_fields = std::tuple{&ChatSayMsg::text};
    bool valid() const { return valid_chat_text(text); }
};

// Host: a line said by sender, the host included, to every client. The sender gets its own line back.
struct ChatLineMsg
{
    static constexpr MsgType k_type = MsgType::ChatLine;
    static constexpr Direction k_dir = Direction::ToClient;
    PlayerId sender{k_no_player};
    std::string text;

    static constexpr auto k_fields = std::tuple{&ChatLineMsg::sender, &ChatLineMsg::text};
    bool valid() const { return sender != k_no_player && valid_chat_text(text); }
};

enum class ChatRefusal : std::uint8_t
{
    TooFast = 1,
    Empty = 2, // nothing was left once control characters were taken out
};

// Host: the client's last line was not passed on.
struct ChatRefusedMsg
{
    static constexpr MsgType k_type = MsgType::ChatRefused;
    static constexpr Direction k_dir = Direction::ToClient;
    ChatRefusal reason{ChatRefusal::TooFast};

    static constexpr auto k_fields = std::tuple{&ChatRefusedMsg::reason};
    bool valid() const { return reason >= ChatRefusal::TooFast && reason <= ChatRefusal::Empty; }
};

} // namespace gsscoop::core
