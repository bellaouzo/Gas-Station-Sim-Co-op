#pragma once
// Bookkeeping for the field mirror: the host's last sent text per entry, object and field, and the
// client's values that are waiting for their object.
#include "core/protocol/MirrorMessages.h"
#include "core/Types.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gsscoop::core
{

Bytes text_bytes(std::string_view text);
std::string bytes_text(const Bytes& bytes);

// "A, B,C" gives {"A", "B", "C"}; empty names are dropped.
std::vector<std::string_view> split_names(std::string_view list);

class FieldSync
{
  public:
    // host: true once per period for each entry, the first time at once
    bool due(std::uint16_t entry, double now, double period);
    // host: the entry's next due() is true whatever its period
    void mark_due(std::uint16_t entry) { m_next.erase(entry); }

    // host: the fields whose text differs from the last call, remembered as sent. A missing reading
    // (nullopt) is never sent and doesn't forget the last value. Texts over k_max_mirror_text are
    // skipped and returned in too_long.
    std::vector<TextValue> changed(std::uint16_t entry, NetId entity,
                                   const std::vector<std::optional<std::string>>& texts,
                                   std::vector<std::uint8_t>* too_long = nullptr);
    // host: forgets the objects of entry that are not in live
    void prune(std::uint16_t entry, const std::vector<NetId>& live);
    // host: every value sent so far, one message per object, for a joining player
    std::vector<FieldValuesMsg> snapshot() const;

    // client: keeps values whose object isn't there yet; a newer value for the same field replaces the older
    void hold(const FieldValuesMsg& msg);
    std::vector<FieldValuesMsg> take_held();
    bool holding() const { return !m_held.empty(); }

    // client: the host's latest value of every field written here, so this game's own changes can be put back
    void applied(const FieldValuesMsg& msg);
    std::vector<FieldValuesMsg> host_values() const;

    void clear();

  private:
    using Key = std::pair<std::uint16_t, NetId>;
    using Values = std::map<std::uint8_t, Bytes>;

    static FieldValuesMsg to_msg(const Key& key, const Values& values);

    std::map<std::uint16_t, double> m_next;
    std::map<Key, Values> m_sent;
    std::map<Key, Values> m_held;
    std::map<Key, Values> m_applied;
};

} // namespace gsscoop::core
