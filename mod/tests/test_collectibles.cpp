#include "Check.h"
#include "core/sync/CollectibleSync.h"

#include <string>

using namespace gsscoop::core;

namespace
{

const std::string k_slingshot =
    "/Game/Maps/Demo_map_Environment.Demo_map_Environment:PersistentLevel.CollectibleCard_BP_Child007_2";
const std::string k_portal = "/Game/Maps/Sublevels/SandPiles.SandPiles:PersistentLevel.CollectibleCard_BP_Child014_2";
const std::string k_slingshot_class =
    "/CollectibleItems/Blueprints/CollectibleCard_BP_Child007.CollectibleCard_BP_Child007_C";

} // namespace

TEST(collectible_card_is_taken_once)
{
    CollectibleSync sync;
    CHECK(sync.take(k_slingshot));
    CHECK(!sync.take(k_slingshot));
    CHECK(sync.take(k_portal));
    CHECK_EQ(sync.taken().size(), std::size_t{2});
    CHECK(sync.is_taken(k_portal));
    CHECK(!sync.take(""));
    CHECK(!sync.take(std::string(300, 'a')));
}

TEST(collectible_list_adds_only_new_cards_in_order)
{
    CollectibleSync sync;
    auto fresh = sync.add_all({k_portal});
    CHECK_EQ(fresh.size(), std::size_t{1});
    fresh = sync.add_all({k_slingshot, k_portal});
    CHECK_EQ(fresh.size(), std::size_t{1});
    CHECK(fresh[0] == k_slingshot);
    CHECK(sync.add_all({k_portal, k_slingshot}).empty());
    CHECK(sync.taken()[0] == k_portal);
}

TEST(collectible_list_is_capped)
{
    CollectibleSync sync;
    for (std::size_t i = 0; i < k_max_taken_cards + 5; ++i)
    {
        sync.take("/Game/A.A:PersistentLevel.CollectibleCard_BP_Child001_" + std::to_string(i));
    }
    CHECK_EQ(sync.taken().size(), k_max_taken_cards);
    CHECK((CollectiblesTakenMsg{sync.taken()}.valid()));
}

TEST(collectible_ask_waits_for_an_answer)
{
    CollectibleSync sync;
    CHECK(sync.ask(k_slingshot, 10.0));
    CHECK(sync.asking(k_slingshot, 11.0));
    CHECK(!sync.ask(k_slingshot, 11.0));
    // no answer in time: the next click may ask again
    CHECK(!sync.asking(k_slingshot, 10.0 + CollectibleSync::k_ask_timeout));
    CHECK(sync.ask(k_slingshot, 10.0 + CollectibleSync::k_ask_timeout));
    sync.answered(k_slingshot);
    CHECK(!sync.asking(k_slingshot, 30.0));
    sync.take(k_slingshot);
    CHECK(!sync.ask(k_slingshot, 30.0));
    CHECK(!sync.ask("", 30.0));
    sync.reset();
    CHECK(sync.ask(k_slingshot, 30.0));
    CHECK(sync.taken().empty());
}

TEST(collectible_take_args_round_trip)
{
    const CollectibleTake take{k_slingshot, k_slingshot_class};
    const auto back = decode_take(encode_take(take));
    CHECK(back.has_value());
    CHECK(back->card == k_slingshot);
    CHECK(back->card_class == k_slingshot_class);
    CHECK(!decode_take({}).has_value());
    Bytes longer = encode_take(take);
    longer.push_back(1);
    CHECK(!decode_take(longer).has_value());
    CHECK(!(CollectibleTake{k_slingshot, ""}.valid()));
    CHECK(!(CollectibleTake{"", k_slingshot_class}.valid()));
}

TEST(collectible_refusal_round_trip)
{
    CHECK(decode_card_refusal(encode_card_refusal(CardRefusal::Taken)) == CardRefusal::Taken);
    CHECK(decode_card_refusal(encode_card_refusal(CardRefusal::NotACard)) == CardRefusal::NotACard);
    CHECK(decode_card_refusal({}) == CardRefusal::None);
    const Bytes bad{7};
    CHECK(decode_card_refusal(bad) == CardRefusal::None);
    CHECK(std::string(card_refusal_text(CardRefusal::Taken)).find("first") != std::string::npos);
}

TEST(collectible_soft_path_join_and_split)
{
    const std::string asset = "/Game/Maps/Demo_map_Environment.Demo_map_Environment";
    const std::string sub = "PersistentLevel.CollectibleCard_BP_Child007_2";
    CHECK(join_soft_path(asset, sub) == k_slingshot);
    CHECK(join_soft_path(asset, "") == asset);
    const auto [a, s] = split_soft_path(k_slingshot);
    CHECK(a == asset);
    CHECK(s == sub);
    const auto [only, none] = split_soft_path(asset);
    CHECK(only == asset);
    CHECK(none.empty());
}

TEST(collectible_card_paths)
{
    CHECK(is_card_path(k_slingshot));
    CHECK(is_card_path(k_portal));
    CHECK(is_card_path("/Game/A.A:PersistentLevel.Base_CollectibleCard_BP_C_1"));
    CHECK(!is_card_path("/Game/A.A:PersistentLevel.PickUpItem_Key_2"));
    CHECK(!is_card_path("/Game/A.A:PersistentLevel.CollectibleCard_BP_"));
    CHECK(!is_card_path("/Game/A.A"));
    CHECK(!is_card_path("Game/A.A:PersistentLevel.CollectibleCard_BP_Child007_2"));
    CHECK(!is_card_path("/Game/A.A:Other.CollectibleCard_BP_Child007_2"));
    CHECK(!is_card_path(k_slingshot_class));
}

TEST(collectible_messages_reject_bad_values)
{
    CHECK((CollectiblesTakenMsg{}.valid()));
    CHECK((CollectiblesTakenMsg{{k_slingshot, k_portal}}.valid()));
    CHECK(!(CollectiblesTakenMsg{{k_slingshot, ""}}.valid()));
    CHECK(!(CollectiblesTakenMsg{{std::string(300, 'a')}}.valid()));
    CHECK(!(CollectiblesTakenMsg{std::vector<std::string>(k_max_taken_cards + 1, k_slingshot)}.valid()));
}
