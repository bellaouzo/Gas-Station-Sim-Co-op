#include "Check.h"
#include "core/protocol/MailMessages.h"
#include "core/sync/MailListSync.h"
#include "core/sync/MailSync.h"

#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::string k_uncle1 = "/Game/Blueprints/Events/Mails/Mail_Uncle_01.Mail_Uncle_01_C";
const std::string k_uncle2 = "/Game/Blueprints/Events/Mails/Mail_Uncle_02.Mail_Uncle_02_C";
const std::string k_vacuum = "/Game/Blueprints/Events/Mails/Mail_Vacuum.Mail_Vacuum_C";

} // namespace

TEST(mail_opened_here_is_returned_once)
{
    MailSync sync;
    const std::vector<MailEntry> local{{k_uncle1, true}, {k_uncle2, false}};
    const auto first = sync.opened_here(local);
    CHECK_EQ(first.size(), std::size_t{1});
    CHECK(first.front() == k_uncle1);
    CHECK(sync.opened_here(local).empty());
    CHECK(sync.knows(k_uncle1));
    CHECK(!sync.knows(k_uncle2));
}

TEST(mail_read_elsewhere_is_marked_here)
{
    MailSync sync;
    sync.learn(std::vector<std::string>{k_uncle2, k_vacuum});
    const std::vector<MailEntry> local{{k_uncle1, false}, {k_uncle2, false}, {k_uncle2, false}, {k_vacuum, true}};
    const auto marks = sync.to_mark(local);
    CHECK_EQ(marks.size(), std::size_t{1});
    CHECK(marks.front() == k_uncle2);
    // read elsewhere, so not reported back as opened here
    CHECK(sync.opened_here(std::vector<MailEntry>{{k_uncle2, true}}).empty());
}

TEST(mail_not_here_yet_is_marked_when_it_arrives)
{
    MailSync sync;
    sync.learn(std::vector<std::string>{k_vacuum});
    CHECK(sync.to_mark(std::vector<MailEntry>{{k_uncle1, false}}).empty());
    CHECK_EQ(sync.to_mark(std::vector<MailEntry>{{k_uncle1, false}, {k_vacuum, false}}).size(), std::size_t{1});
}

TEST(mail_learn_returns_only_new_and_skips_bad_paths)
{
    MailSync sync;
    CHECK_EQ(sync.learn(std::vector<std::string>{k_uncle1, k_uncle1, ""}).size(), std::size_t{1});
    CHECK_EQ(sync.learn(std::vector<std::string>{k_uncle1, k_uncle2}).size(), std::size_t{1});
    CHECK(sync.learn(std::vector<std::string>{std::string(300, 'x')}).empty());
    CHECK_EQ(sync.read_list().size(), std::size_t{2});
    sync.reset();
    CHECK(sync.read_list().empty());
}

TEST(mail_read_list_fits_the_wire)
{
    MailSync sync;
    std::vector<std::string> many;
    for (int i = 0; i < 300; ++i)
    {
        many.push_back("/Game/Mails/Mail_" + std::to_string(i));
    }
    sync.learn(many);
    const auto list = sync.read_list();
    CHECK_EQ(list.size(), k_max_mails);
    CHECK(MailReadMsg{list}.valid());
}

TEST(mail_any_unread)
{
    CHECK(!any_unread(std::vector<MailEntry>{}));
    CHECK(!any_unread(std::vector<MailEntry>{{k_uncle1, true}}));
    CHECK(any_unread(std::vector<MailEntry>{{k_uncle1, true}, {k_uncle2, false}}));
}

TEST(mail_messages_reject_bad_lists)
{
    const MailReadMsg with_empty{{k_uncle1, ""}};
    const MailOpenedMsg too_long{{std::string(256, 'x')}};
    const MailOpenedMsg one{{k_uncle1}};
    CHECK(MailReadMsg{}.valid());
    CHECK(!with_empty.valid());
    CHECK(!MailOpenedMsg{}.valid());
    CHECK(!too_long.valid());
    CHECK(one.valid());
}

TEST(mail_list_keeps_one_entry_per_class)
{
    const EventClock day1{1, 8, 0, 0.33f};
    const EventClock day2{2, 9, 0, 0.37f};
    const std::vector<MailEntry> local{{k_uncle1, true, day1}, {k_uncle2, false, day2}, {k_uncle1, false, day2}};
    const auto list = mail_list(local);
    CHECK_EQ(list.size(), std::size_t{2});
    CHECK(list[0].mail == k_uncle2);
    CHECK(list[1].mail == k_uncle1);
    CHECK(list[1].arrived == day2);
    CHECK(!list[1].opened);
    CHECK(MailListMsg{list}.valid());
}

TEST(mail_list_fits_the_wire_and_keeps_the_newest)
{
    std::vector<MailEntry> local;
    for (int i = 0; i < 300; ++i)
    {
        local.push_back({"/Game/Mails/Mail_" + std::to_string(i), false, EventClock{i, 0, 0, 0.f}});
    }
    local.push_back({"", false, {}});
    local.push_back({std::string(300, 'x'), false, {}});
    const auto list = mail_list(local);
    CHECK_EQ(list.size(), k_max_mails);
    CHECK(list.back().mail == "/Game/Mails/Mail_299");
    CHECK(list.front().mail == "/Game/Mails/Mail_45");
    CHECK(MailListMsg{list}.valid());
}

TEST(mail_list_is_sent_when_its_classes_change)
{
    MailListSync sync;
    std::vector<MailEntry> local{{k_uncle1, false, {}}};
    CHECK(sync.changed(local).has_value());
    CHECK(!sync.changed(local).has_value());
    // reading a mail or a later copy of one isn't a change
    local = {{k_uncle1, true, {}}, {k_uncle1, false, {}}};
    CHECK(!sync.changed(local).has_value());
    local.push_back({k_vacuum, false, {}});
    const auto list = sync.changed(local);
    CHECK(list.has_value() && list->size() == std::size_t{2});
    sync.reset();
    CHECK(sync.changed(local).has_value());
}

TEST(mail_missing_here_is_added_with_the_read_flag)
{
    MailSync read;
    read.learn(std::vector<std::string>{k_vacuum});
    const EventClock day3{3, 10, 15, 0.42f};
    const std::vector<MailListEntry> host{
        {k_uncle1, {}, true}, {k_uncle2, day3, false}, {k_vacuum, {}, false}, {k_uncle2, {}, false}, {"", {}, false}};
    // mail only this game has stays
    const std::vector<MailEntry> local{{k_uncle1, false, {}}, {"/Game/Mails/Mail_Ahead", false, {}}};
    const auto missing = missing_mail(local, host, read);
    CHECK_EQ(missing.size(), std::size_t{2});
    CHECK(missing[0].mail == k_uncle2);
    CHECK(missing[0].arrived == day3);
    CHECK(!missing[0].opened);
    CHECK(missing[1].mail == k_vacuum);
    CHECK(missing[1].opened);
    CHECK(missing_mail(local, std::vector<MailListEntry>{}, read).empty());
}

TEST(mail_list_message_rejects_bad_entries)
{
    const MailListMsg no_path{{MailListEntry{"", {}, false}}};
    const MailListMsg bad_time{{MailListEntry{k_uncle1, EventClock{-1, 0, 0, 0.f}, false}}};
    const MailListMsg too_long{{MailListEntry{std::string(256, 'x'), {}, false}}};
    const MailListMsg one{{MailListEntry{k_uncle1, EventClock{2, 3, 4, 0.5f}, true}}};
    CHECK(MailListMsg{}.valid());
    CHECK(!no_path.valid());
    CHECK(!bad_time.valid());
    CHECK(!too_long.valid());
    CHECK(one.valid());
}
