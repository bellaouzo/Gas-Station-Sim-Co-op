#include "Check.h"
#include "StubTransport.h"

#include "core/session/Actions.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/session/Session.h"

#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace gsscoop::core;

namespace
{

constexpr ActionId k_add_one = 7;  // dummy action: reply and broadcast the argument + 1

Bytes u32_bytes(std::uint32_t v)
{
    ByteWriter w;
    w.u32(v);
    return w.take();
}

std::uint32_t read_u32(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    const std::uint32_t v = r.u32();
    return r.ok() && r.at_end() ? v : 0;
}

ActionReply add_one(PlayerId, NetId, std::span<const std::uint8_t> args)
{
    ByteReader r(args);
    const std::uint32_t v = r.u32();
    if (!r.ok() || !r.at_end())
    {
        return ActionReply{ActionStatus::BadArgs, {}, std::nullopt};
    }
    return ActionReply{ActionStatus::Accepted, u32_bytes(v + 1), u32_bytes(v + 1)};
}

class Capture final : public gsscoop::test::StubTransport
{
  public:
    void send(PeerId peer, Bytes data, Channel) override { out.emplace_back(peer, std::move(data)); }
    void disconnect(PeerId) override {}
    std::vector<std::pair<PeerId, Bytes>> out;
};

constexpr PeerId k_host_peer = 1;
constexpr PeerId k_client_peer = 11;

// One host and one client Session, wired in memory.
struct Pair
{
    Capture host_net;
    Capture client_net;
    Session host{host_net, SessionConfig{Role::Host, "Host"}};
    Session client{client_net, SessionConfig{Role::Client, "Bob"}};

    Pair()
    {
        host.set_map("DemoMapka");
        client.set_map("DemoMapka");
        host.handle({TransportEvent::Kind::Connected, k_client_peer, {}});
        client.handle({TransportEvent::Kind::Connected, k_host_peer, {}});
        pump();
        host.take_events();
        client.take_events();
    }

    void pump()
    {
        for (int round = 0; round < 10; ++round)
        {
            auto to_client = std::exchange(host_net.out, {});
            auto to_host = std::exchange(client_net.out, {});
            if (to_client.empty() && to_host.empty())
            {
                return;
            }
            for (auto& [peer, data] : to_client)
            {
                client.handle({TransportEvent::Kind::Received, k_host_peer, std::move(data)});
            }
            for (auto& [peer, data] : to_host)
            {
                host.handle({TransportEvent::Kind::Received, k_client_peer, std::move(data)});
            }
        }
    }
};

} // namespace

TEST(actions_messages_round_trip_and_reject_bad_ids)
{
    const auto req = decode(encode(ActionRequestMsg{5, k_add_one, 9, u32_bytes(41)}));
    CHECK(req && std::get<ActionRequestMsg>(*req).args == u32_bytes(41));
    const auto res = decode(encode(ActionResultMsg{5, ActionStatus::Denied, {}}));
    CHECK(res && std::get<ActionResultMsg>(*res).status == ActionStatus::Denied);
    const auto app = decode(encode(ActionAppliedMsg{k_add_one, 9, 2, u32_bytes(42)}));
    CHECK(app && std::get<ActionAppliedMsg>(*app).by == 2);

    CHECK(!decode(encode(ActionRequestMsg{0, k_add_one, 9, {}})).has_value());
    CHECK(!decode(encode(ActionRequestMsg{5, 0, 9, {}})).has_value());
    CHECK(!decode(encode(ActionResultMsg{5, ActionStatus::TimedOut, {}})).has_value());  // local only
    CHECK(!decode(encode(ActionAppliedMsg{0, 9, 2, {}})).has_value());
}

TEST(actions_host_answers_unknown_bad_denied_and_throwing)
{
    ActionHost host;
    host.on(k_add_one, add_one);
    host.on(8, [](PlayerId, NetId, std::span<const std::uint8_t>) { return ActionReply{ActionStatus::Denied, {}, u32_bytes(1)}; });
    host.on(9, [](PlayerId, NetId, std::span<const std::uint8_t>) -> ActionReply { throw std::runtime_error("boom"); });

    CHECK(host.handle(2, ActionRequestMsg{1, 99, 0, {}}).result.status == ActionStatus::UnknownAction);
    CHECK(host.handle(2, ActionRequestMsg{2, k_add_one, 0, {}}).result.status == ActionStatus::BadArgs);
    const auto denied = host.handle(2, ActionRequestMsg{3, 8, 0, {}});
    CHECK(denied.result.status == ActionStatus::Denied);
    CHECK(!denied.applied.has_value());  // only accepted actions are broadcast
    CHECK(host.handle(2, ActionRequestMsg{4, 9, 0, {}}).result.status == ActionStatus::Denied);

    const auto ok = host.handle(3, ActionRequestMsg{5, k_add_one, 12, u32_bytes(1)});
    CHECK_EQ(ok.result.request, RequestId{5});
    CHECK_EQ(read_u32(ok.result.data), std::uint32_t{2});
    CHECK(ok.applied && ok.applied->by == 3 && ok.applied->entity == 12);
}

TEST(actions_client_matches_results_once_and_times_out)
{
    ActionClient client;
    std::vector<ActionOutcome> done;
    auto keep = [&](const ActionOutcome& o) { done.push_back(o); };
    const auto a = client.request(k_add_one, 0, {}, 0.0, keep);
    const auto b = client.request(k_add_one, 0, {}, 5.0, keep);
    CHECK(a.request != 0 && b.request != 0 && a.request != b.request);
    CHECK_EQ(client.pending(), std::size_t{2});

    CHECK(client.on_result(ActionResultMsg{a.request, ActionStatus::Accepted, u32_bytes(3)}));
    CHECK(!client.on_result(ActionResultMsg{a.request, ActionStatus::Accepted, {}}));  // already finished
    CHECK(!client.on_result(ActionResultMsg{999, ActionStatus::Accepted, {}}));
    CHECK_EQ(done.size(), std::size_t{1});
    CHECK_EQ(read_u32(done[0].data), std::uint32_t{3});

    CHECK_EQ(client.expire(10.0, 10.0), std::size_t{0});  // b is only 5 s old
    CHECK_EQ(client.expire(15.0, 10.0), std::size_t{1});
    CHECK(done.size() == 2 && done[1].status == ActionStatus::TimedOut && done[1].request == b.request);

    client.request(k_add_one, 0, {}, 20.0, keep);
    client.fail_all();
    CHECK(client.pending() == 0 && done.size() == 3 && done[2].status == ActionStatus::TimedOut);
}

TEST(actions_dummy_action_round_trips_through_sessions)
{
    Pair net;
    CHECK(net.client.active());

    ActionHost host_actions;
    host_actions.on(k_add_one, add_one);
    ActionClient client_actions;
    std::optional<ActionOutcome> result;
    std::optional<ActionAppliedMsg> seen;
    client_actions.listen(k_add_one, [&](const ActionAppliedMsg& m) { seen = m; });

    net.client.send_to_host(client_actions.request(k_add_one, 9, u32_bytes(41), 0.0,
                                                   [&](const ActionOutcome& o) { result = o; }));
    net.pump();

    for (const auto& e : net.host.take_events())
    {
        const auto* got = std::get_if<ev::Received>(&e);
        if (const auto* req = got ? std::get_if<ActionRequestMsg>(&got->msg) : nullptr)
        {
            CHECK_EQ(got->from, PlayerId{2});
            auto out = host_actions.handle(got->from, *req);
            net.host.send_to_player(got->from, out.result);
            if (out.applied)
            {
                net.host.broadcast(*out.applied);
            }
        }
    }
    net.pump();
    for (const auto& e : net.client.take_events())
    {
        const auto* got = std::get_if<ev::Received>(&e);
        if (const auto* r = got ? std::get_if<ActionResultMsg>(&got->msg) : nullptr)
        {
            client_actions.on_result(*r);
        }
        else if (const auto* a = got ? std::get_if<ActionAppliedMsg>(&got->msg) : nullptr)
        {
            client_actions.on_applied(*a);
        }
    }

    CHECK(result && result->status == ActionStatus::Accepted && result->entity == 9);
    CHECK(result && read_u32(result->data) == 42);
    CHECK(seen && seen->by == 2 && read_u32(seen->data) == 42);
    CHECK_EQ(client_actions.pending(), std::size_t{0});
}
