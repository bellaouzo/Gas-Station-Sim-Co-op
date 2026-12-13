#include "Check.h"
#include "core/Faults.h"
#include "core/protocol/MessageList.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/session/Outbox.h"
#include "SessionLoopback.h"

#include <stdexcept>
#include <string>
#include <vector>

using namespace gsscoop::core;
using namespace gsscoop::test;

namespace
{

struct Log
{
    std::vector<std::string> calls;
};

} // namespace

TEST(router_direction_table)
{
    CHECK(direction_of<MoneyDeltaMsg>() == Direction::ToHost);
    CHECK(direction_of<ActionRequestMsg>() == Direction::ToHost);
    CHECK(direction_of<MoneyStateMsg>() == Direction::ToClient);
    CHECK(direction_of<EntityBindMsg>() == Direction::ToClient);
    CHECK(direction_of<NozzlePoseMsg>() == Direction::Both);
    CHECK(direction_of<ItemGoneMsg>() == Direction::Both);
    CHECK(direction_of<HelloMsg>() == Direction::None);
    CHECK(direction_of<TransformMsg>() == Direction::None);
    CHECK(direction_of(Message{ShelfDeltaMsg{}}) == Direction::ToHost);
    CHECK(accepts(Direction::ToHost, Role::Host) && !accepts(Direction::ToHost, Role::Client));
    CHECK(accepts(Direction::ToClient, Role::Client) && !accepts(Direction::ToClient, Role::Host));
    CHECK(accepts(Direction::Both, Role::Host) && accepts(Direction::Both, Role::Client));
    CHECK(!accepts(Direction::None, Role::Host) && !accepts(Direction::None, Role::Client));
}

TEST(router_drops_messages_coming_the_wrong_way)
{
    MessageRouter<Log> router;
    router.on<MoneyDeltaMsg>([](Log& log, PlayerId from, const MoneyDeltaMsg& m) {
        log.calls.push_back(std::to_string(from) + ":" + std::to_string(static_cast<int>(m.delta)));
    });
    router.on<MoneyStateMsg>([](Log& log, PlayerId, const MoneyStateMsg&) { log.calls.push_back("state"); });
    Log log;
    CHECK(router.route(log, Role::Host, 2, MoneyDeltaMsg{5.f}));
    CHECK(!router.route(log, Role::Client, k_host_player, MoneyDeltaMsg{5.f}));
    CHECK(!router.route(log, Role::Host, 2, MoneyStateMsg{1.f}));
    CHECK(router.route(log, Role::Client, k_host_player, MoneyStateMsg{1.f}));
    CHECK(!router.route(log, Role::Host, 2, ShelfDeltaMsg{})); // nobody takes it
    CHECK(log.calls == std::vector<std::string>({"2:5", "state"}));
}

TEST(router_runs_handlers_in_order_first_ahead)
{
    MessageRouter<Log> router;
    router.on<CustomerGoneMsg>([](Log& log, PlayerId, const CustomerGoneMsg&) { log.calls.push_back("a"); });
    router.on<CustomerGoneMsg>([](Log& log, PlayerId, const CustomerGoneMsg&) { log.calls.push_back("b"); });
    router.on<CustomerGoneMsg>([](Log& log, PlayerId, const CustomerGoneMsg&) { log.calls.push_back("c"); }, true);
    router.on<NozzlePoseMsg>([](Log& log, PlayerId, const NozzlePoseMsg&) { log.calls.push_back("pose"); });
    Log log;
    CHECK(router.route(log, Role::Client, k_host_player, CustomerGoneMsg{4}));
    CHECK(router.route(log, Role::Host, 3, NozzlePoseMsg{}));
    CHECK(router.route(log, Role::Client, k_host_player, NozzlePoseMsg{}));
    CHECK(log.calls == std::vector<std::string>({"c", "a", "b", "pose", "pose"}));
}

TEST(router_a_throwing_handler_does_not_stop_the_others)
{
    MessageRouter<Log> router;
    std::vector<std::string> faults;
    router.on_fault([&faults](MsgType type, const std::string& owner) {
        faults.push_back(owner + ":" + std::to_string(static_cast<int>(type)) + ":" + current_error());
    });
    router.owner("first");
    router.on<CustomerGoneMsg>([](Log& log, PlayerId, const CustomerGoneMsg&) { log.calls.push_back("a"); });
    router.owner("second");
    router.on<CustomerGoneMsg>([](Log&, PlayerId, const CustomerGoneMsg&) { throw std::runtime_error("no replica"); });
    router.owner("third");
    router.on<CustomerGoneMsg>([](Log& log, PlayerId, const CustomerGoneMsg&) { log.calls.push_back("c"); });
    Log log;
    CHECK(router.route(log, Role::Client, k_host_player, CustomerGoneMsg{4}));
    CHECK(log.calls == std::vector<std::string>({"a", "c"}));
    const std::string want = "second:" + std::to_string(static_cast<int>(MsgType::CustomerGone)) + ":no replica";
    CHECK(faults == std::vector<std::string>({want}));
}

TEST(router_without_a_fault_handler_lets_the_exception_out)
{
    MessageRouter<Log> router;
    router.on<CustomerGoneMsg>([](Log&, PlayerId, const CustomerGoneMsg&) { throw std::runtime_error("no replica"); });
    Log log;
    bool thrown = false;
    try
    {
        router.route(log, Role::Client, k_host_player, CustomerGoneMsg{4});
    }
    catch (const std::runtime_error&)
    {
        thrown = true;
    }
    CHECK(thrown);
}

TEST(outbox_sends_in_order_on_flush)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    clear_all(lb, 2);

    Outbox out;
    out.broadcast(MoneyStateMsg{1.f});
    out.to_player(3, MoneyStateMsg{2.f});
    out.broadcast_except(2, ItemTransformsMsg{2, 1, 1.0, {}}, Channel::Unreliable);
    out.broadcast(ItemGoneMsg{4}, Channel::Unreliable);
    out.to_host(MoneyDeltaMsg{1.f}); // a host has no host: dropped
    CHECK_EQ(out.size(), std::size_t{5});
    CHECK(lb.host().transport.sent.empty());
    out.flush(lb.host().session);
    CHECK_EQ(out.size(), std::size_t{0});

    const auto& sent = lb.host().transport.sent;
    CHECK_EQ(sent.size(), std::size_t{6});
    const Channel channels[] = {Channel::Reliable,   Channel::Reliable,   Channel::Reliable,
                                Channel::Unreliable, Channel::Unreliable, Channel::Unreliable};
    const PeerId peers[] = {Loopback::peer_of(0), Loopback::peer_of(1), Loopback::peer_of(1),
                            Loopback::peer_of(1), Loopback::peer_of(0), Loopback::peer_of(1)};
    for (std::size_t i = 0; i < sent.size() && i < 6; ++i)
    {
        CHECK_EQ(sent[i].channel, channels[i]);
        CHECK_EQ(sent[i].peer, peers[i]);
    }
    lb.pump();
    CHECK_EQ(received_of<MoneyStateMsg>(lb.client(0).events).size(), std::size_t{1});
    CHECK_EQ(received_of<MoneyStateMsg>(lb.client(1).events).size(), std::size_t{2});
    CHECK(received_of<ItemTransformsMsg>(lb.client(0).events).empty());
}

TEST(outbox_client_sends_only_to_the_host)
{
    Loopback lb;
    lb.connect("A");
    clear_all(lb, 1);

    Outbox out;
    out.to_host(MoneyDeltaMsg{3.f});
    out.to_host(NozzlePoseMsg{}, Channel::Unreliable);
    out.broadcast(MoneyStateMsg{1.f}); // a client can't broadcast: dropped
    out.flush(lb.client(0).session);
    const auto& sent = lb.client(0).transport.sent;
    CHECK_EQ(sent.size(), std::size_t{2});
    CHECK(sent.size() == 2 && sent[0].channel == Channel::Reliable && sent[1].channel == Channel::Unreliable);
    lb.pump();
    const auto deltas = received_of<MoneyDeltaMsg>(lb.host().events);
    CHECK(deltas.size() == 1 && deltas[0].from == 2 && deltas[0].msg.delta == 3.f);

    out.to_host(MoneyDeltaMsg{4.f});
    out.clear();
    out.flush(lb.client(0).session);
    CHECK(lb.client(0).transport.sent.empty());
}

TEST(message_ref_knows_type_and_direction)
{
    const MoneyDeltaMsg delta{4.f};
    const MessageRef typed = delta;
    CHECK(typed.type() == MsgType::MoneyDelta && typed.direction() == Direction::ToHost);
    CHECK(typed.get_if<MoneyDeltaMsg>() == &delta && !typed.get_if<MoneyStateMsg>());

    const Message held{delta};
    const MessageRef any = held;
    CHECK(any.type() == MsgType::MoneyDelta && any.direction() == Direction::ToHost);
    CHECK(any.get_if<MoneyDeltaMsg>() == &std::get<MoneyDeltaMsg>(held));
    CHECK(encode(typed) == encode(any));

    const Message copy = to_message(typed);
    CHECK(std::holds_alternative<MoneyDeltaMsg>(copy) && std::get<MoneyDeltaMsg>(copy).delta == 4.f);
    CHECK(MessageRef(Message{HelloMsg{}}).direction() == Direction::None);
}

TEST(message_list_keeps_copies_in_order)
{
    MessageList list;
    {
        const MoneyDeltaMsg gone_after_push{2.f};
        list.push(gone_after_push);
    }
    list.push(Message{EntityGoneMsg{7}});
    CHECK_EQ(list.size(), std::size_t{2});
    CHECK(list.at(0).get_if<MoneyDeltaMsg>() && list.at(0).get_if<MoneyDeltaMsg>()->delta == 2.f);

    std::vector<MsgType> seen;
    const MessageList taken = list.take();
    for (const auto& msg : taken)
    {
        seen.push_back(msg.type());
    }
    CHECK(seen == std::vector<MsgType>({MsgType::MoneyDelta, MsgType::EntityGone}));
    CHECK_EQ(list.size(), std::size_t{0});
    CHECK(!(list.begin() != list.end()));
}
