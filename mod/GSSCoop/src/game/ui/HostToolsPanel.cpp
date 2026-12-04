#include "HostToolsPanel.h"

#include "HostToolsStyle.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <fstream>
#include <iterator>

namespace gsscoop::game
{
namespace
{

namespace ts = tools_style;

constexpr const char* k_restore_prefix = "save:restore:";

struct Quick
{
    const char* id;
    const char* name;
    const char* sub;
};

constexpr Quick k_quick[] = {
    {"money:10k", "+ $10,000", "Shared wallet"},
    {"fuel:fill", "Fill fuel tank", "Station tank to max"},
    {"item:restock", "Restock everything", "Warehouse +50 each"},
    {"event:clean", "Clean the station", "All trash and dirt"},
    {"time:morning", "Skip to morning", ""},
    {"pop:max", "Max popularity", "Level and progress"},
    {"delivery:both", "Call delivery now", "Truck and tanker"},
    {"event:sandstorm", "Start sandstorm", "Desert only"},
};

std::string upper(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](char c) { return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); });
    return text;
}

std::string button_label(const core::ToolRow& row, core::GiveAmount amount)
{
    return row.uses_amount ? row.verb + " " + core::amount_suffix(amount) : row.verb;
}

bool shift_down()
{
    return ImGui::GetIO().KeyShift;
}

} // namespace

HostToolsPanel::HostToolsPanel(HostToolsBridge& bridge, std::filesystem::path pins_file)
    : m_bridge(bridge), m_pins_file(std::move(pins_file))
{
    std::ifstream in(m_pins_file, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    m_pins = core::Pins::from_text(text);
}

const core::ToolRow* HostToolsPanel::find(const HostToolsView& view, const std::string& id) const
{
    const auto it =
        std::find_if(view.rows.begin(), view.rows.end(), [&](const core::ToolRow& r) { return r.id == id; });
    return it == view.rows.end() ? nullptr : &*it;
}

void HostToolsPanel::toggle_pin(const std::string& id)
{
    m_pins.toggle(id);
    std::error_code ec;
    std::filesystem::create_directories(m_pins_file.parent_path(), ec);
    std::ofstream(m_pins_file, std::ios::binary | std::ios::trunc) << m_pins.to_text();
}

void HostToolsPanel::run(const core::ToolRow& row, core::GiveAmount amount)
{
    if (row.id.starts_with(k_restore_prefix))
    {
        m_confirm = row.id;
        m_open_confirm = true;
        return;
    }
    m_bridge.push(tools_cmd::Run{row.id, row.uses_amount ? amount : core::GiveAmount::One});
}

void HostToolsPanel::render()
{
    const auto view = m_bridge.view();
    if (view->access == HostToolsView::Access::Client)
    {
        ImGui::TextWrapped("The host tools are for the host. You joined someone else's game, so ask the host.");
        return;
    }
    const int frame = ImGui::GetFrameCount();
    if (frame - m_last_frame > 2)
    {
        m_focus_search = true; // the tab was just opened
    }
    m_last_frame = frame;

    ts::StyleScope style;
    const std::string query = m_query.data();
    const auto found = core::search_rows(view->rows, query, query.empty() ? m_category : std::nullopt);
    ImGui::BeginChild("##hosttools", ImVec2(0, 0), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    render_top_bar(*view, found);
    const float height = ImGui::GetContentRegionAvail().y;
    render_nav(*view, height);
    ImGui::SameLine(0, 0);
    render_main(*view, found, height);
    ImGui::SameLine(0, 0);
    render_side(*view, height);
    ImGui::EndChild();
    render_confirm(*view);
}

void HostToolsPanel::render_top_bar(const HostToolsView& view, const std::vector<std::size_t>& found)
{
    const float u = ts::em();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ts::k_bar);
    ImGui::BeginChild("##bar", ImVec2(0, 3.4f * u), ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 0.25f * u);
    ImGui::AlignTextToFramePadding();
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.15f);
    ImGui::TextUnformatted("Host tools");
    ImGui::PopFont();
    ImGui::SameLine();
    ts::badge("HOST ONLY");
    ImGui::SameLine(0, 1.2f * u);

    const float give_width = 17.f * u;
    ImGui::SetNextItemWidth(std::max(ImGui::GetContentRegionAvail().x - give_width, 10.f * u));
    const bool ctrl_f = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::GetIO().KeyCtrl &&
                        ImGui::IsKeyPressed(ImGuiKey_F, false);
    if (std::exchange(m_focus_search, false) || ctrl_f)
    {
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::PushStyleColor(ImGuiCol_Border, ts::k_accent);
    const bool enter = ImGui::InputTextWithHint("##search", "Search items, upgrades, unlocks, actions", m_query.data(),
                                                m_query.size(), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::PopStyleColor();
    const ImVec2 box_max = ImGui::GetItemRectMax();
    const ImVec2 hint = ImGui::CalcTextSize("Ctrl F");
    ImGui::GetWindowDrawList()->AddText(ImVec2(box_max.x - hint.x - 0.8f * u, box_max.y - hint.y - 0.45f * u),
                                        ts::k_muted, "Ctrl F");
    if (ImGui::IsItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
    {
        m_query[0] = '\0';
    }
    if (enter)
    {
        if (!found.empty())
        {
            run(view.rows[found.front()], shift_down() ? core::GiveAmount::Ten : m_amount);
        }
        ImGui::SetKeyboardFocusHere(-1);
    }
    ImGui::SameLine(0, 1.f * u);
    ImGui::AlignTextToFramePadding();
    ts::text_colored(ts::k_muted, "Give");
    for (const auto amount :
         {core::GiveAmount::One, core::GiveAmount::Ten, core::GiveAmount::Hundred, core::GiveAmount::Max})
    {
        ImGui::SameLine(0, 0.4f * u);
        if (ts::toggle_button(core::amount_label(amount), m_amount == amount))
        {
            m_amount = amount;
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void HostToolsPanel::render_nav(const HostToolsView& view, float height)
{
    const float u = ts::em();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ts::k_side);
    ImGui::BeginChild("##nav", ImVec2(15.f * u, height), ImGuiChildFlags_Borders);
    const bool searching = m_query[0] != '\0';
    const auto entry = [&](const char* name, std::size_t count, std::optional<core::ToolCategory> category) {
        const bool selected = searching ? !category : m_category == category;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const ImVec2 size(ImGui::GetContentRegionAvail().x, 2.2f * u);
        ImGui::PushID(name);
        if (ImGui::InvisibleButton("##cat", size))
        {
            m_category = category;
            m_query[0] = '\0';
        }
        ImGui::PopID();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (selected || ImGui::IsItemHovered())
        {
            dl->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y), ts::k_selected, 0.45f * u);
        }
        const float y = at.y + (size.y - ImGui::GetFontSize()) / 2;
        dl->AddText(ImVec2(at.x + 0.7f * u, y), selected ? ts::k_accent : ts::k_soft, name);
        const std::string n = std::to_string(count);
        dl->AddText(ImVec2(at.x + size.x - ImGui::CalcTextSize(n.c_str()).x - 0.7f * u, y), ts::k_dim, n.c_str());
    };
    entry("Everything", view.rows.size(), std::nullopt);
    for (const auto category : core::k_tool_categories)
    {
        const auto count = static_cast<std::size_t>(std::count_if(
            view.rows.begin(), view.rows.end(), [&](const core::ToolRow& r) { return r.category == category; }));
        entry(core::category_name(category), count, category);
    }
    const char* note = "Off unless [Debug] HostTools=on or a launch-two run.";
    ImGui::PushTextWrapPos(0);
    const float note_height = ImGui::CalcTextSize(note, nullptr, false, ImGui::GetContentRegionAvail().x).y;
    ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), height - note_height - 1.2f * u));
    ImGui::PushStyleColor(ImGuiCol_Text, ts::k_dim);
    ImGui::TextUnformatted(note);
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void HostToolsPanel::render_main(const HostToolsView& view, const std::vector<std::size_t>& found, float height)
{
    const float u = ts::em();
    const float side = 19.f * u;
    ImGui::BeginChild("##main", ImVec2(std::max(ImGui::GetContentRegionAvail().x - side, 20.f * u), height),
                      ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
    if (view.access == HostToolsView::Access::Menu)
    {
        ts::text_colored(ts::k_muted, "Load a save for the rest of the tools. The Saves rows work from here.");
    }
    render_quick(view);
    ImGui::Spacing();
    const std::string query = m_query.data();
    const std::string title = query.empty() ? upper(m_category ? core::category_name(*m_category) : "Everything")
                                            : std::format("{} RESULTS FOR \"{}\"", found.size(), upper(query));
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    ts::heading(title.c_str());
    const char* hint = "Enter gives the top match. Shift+Enter gives x10.";
    ImGui::SameLine(std::max(right - ImGui::CalcTextSize(hint).x, ImGui::GetCursorPosX()));
    ts::text_colored(ts::k_dim, hint);
    render_rows(view, found);
    ImGui::EndChild();
}

void HostToolsPanel::render_quick(const HostToolsView& view)
{
    const float u = ts::em();
    std::vector<std::pair<const core::ToolRow*, std::string>> cards; // row, sub line
    for (const auto& quick : k_quick)
    {
        if (const auto* row = find(view, quick.id))
        {
            cards.emplace_back(row, quick.id == std::string_view("time:morning") ? view.morning : quick.sub);
        }
    }
    if (const auto* row = view.test_save.empty() ? nullptr : find(view, view.test_save))
    {
        cards.emplace_back(row, row->name);
    }
    if (cards.empty())
    {
        return;
    }
    ts::heading("QUICK ACTIONS");
    const float gap = 0.6f * u;
    const float width = (ImGui::GetContentRegionAvail().x - 3 * gap) / 4;
    const ImVec2 size(width, 3.6f * u);
    for (std::size_t i = 0; i < cards.size(); ++i)
    {
        const auto& [row, sub] = cards[i];
        if (i % 4 != 0)
        {
            ImGui::SameLine(0, gap);
        }
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::PushID(row->id.c_str());
        if (ImGui::InvisibleButton("##quick", size))
        {
            run(*row, core::GiveAmount::One);
        }
        ImGui::PopID();
        const bool restore = row->id.starts_with(k_restore_prefix);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 end(at.x + size.x, at.y + size.y);
        dl->AddRectFilled(at, end, ImGui::IsItemHovered() ? ts::k_selected : ts::k_card, 0.6f * u);
        dl->AddRect(at, end, restore ? ts::k_accent : ts::k_card_border, 0.6f * u);
        dl->PushClipRect(at, end, true);
        dl->AddText(ImVec2(at.x + 0.9f * u, at.y + 0.6f * u), restore ? ts::k_accent : ts::k_text,
                    restore ? "Restore test save" : row->name.c_str());
        dl->AddText(ImVec2(at.x + 0.9f * u, at.y + 1.9f * u), ts::k_muted, sub.c_str());
        dl->PopClipRect();
    }
}

void HostToolsPanel::render_rows(const HostToolsView& view, const std::vector<std::size_t>& found)
{
    const float u = ts::em();
    ImGui::BeginChild("##rows", ImVec2(0, 0), ImGuiChildFlags_Borders);
    if (found.empty())
    {
        const char* empty = m_query[0] ? "Nothing matches. Try a shorter word." : "Nothing here yet.";
        ImGui::SetCursorPos(ImVec2((ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(empty).x) / 2, 2.5f * u));
        ts::text_colored(ts::k_dim, empty);
        ImGui::EndChild();
        return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(found.size()), 3.6f * u);
    while (clipper.Step())
    {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
        {
            render_row(view.rows[found[static_cast<std::size_t>(i)]], i == 0 && m_query[0] != '\0');
        }
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
}

void HostToolsPanel::render_row(const core::ToolRow& row, bool top)
{
    const float u = ts::em();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const float h = 3.6f * u;
    const ImVec2 end(at.x + w, at.y + h);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (top)
    {
        dl->AddRectFilled(at, end, ts::k_top_match);
        dl->AddRectFilled(at, ImVec2(at.x + 3.f, end.y), ts::k_accent);
    }
    dl->AddLine(ImVec2(at.x, end.y - 1), ImVec2(end.x, end.y - 1), ts::k_line);

    const float tag = 2.6f * u;
    const ImVec2 tag_at(at.x + 0.9f * u, at.y + (h - tag) / 2);
    dl->AddRectFilled(tag_at, ImVec2(tag_at.x + tag, tag_at.y + tag), ts::k_tag, 0.5f * u);
    const ImVec2 tag_size = ImGui::CalcTextSize(row.tag.c_str());
    dl->AddText(ImVec2(tag_at.x + (tag - tag_size.x) / 2, tag_at.y + (tag - tag_size.y) / 2), ts::k_accent,
                row.tag.c_str());

    ImGui::PushID(row.id.c_str());
    const std::string label = button_label(row, m_amount);
    const float button_w = std::max(7.f * u, ImGui::CalcTextSize(label.c_str()).x + 2.f * u);
    const float star = 2.2f * u;
    const float button_x = end.x - 0.9f * u - button_w;
    const float star_x = button_x - 0.5f * u - star;
    const float have_x = star_x - 0.6f * u - 9.f * u;

    const float text_x = tag_at.x + tag + 0.9f * u;
    dl->PushClipRect(ImVec2(text_x, at.y), ImVec2(have_x - 0.5f * u, end.y), true);
    dl->AddText(ImVec2(text_x, at.y + 0.55f * u), ts::k_text, row.name.c_str());
    dl->AddText(ImVec2(text_x, at.y + 1.85f * u), ts::k_muted, row.meta.c_str());
    dl->PopClipRect();
    const ImVec2 have_size = ImGui::CalcTextSize(row.have.c_str());
    dl->PushClipRect(ImVec2(have_x, at.y), ImVec2(star_x, end.y), true);
    dl->AddText(ImVec2(star_x - 0.4f * u - have_size.x, at.y + (h - have_size.y) / 2), ts::k_muted, row.have.c_str());
    dl->PopClipRect();

    ImGui::SetCursorScreenPos(ImVec2(star_x, at.y + (h - star) / 2));
    if (ImGui::InvisibleButton("##pin", ImVec2(star, star)))
    {
        toggle_pin(row.id);
    }
    const bool pinned = m_pins.has(row.id);
    ts::draw_star(dl, ImVec2(star_x + star / 2, at.y + h / 2), 0.55f * u,
                  pinned                   ? ts::k_accent
                  : ImGui::IsItemHovered() ? ts::k_muted
                                           : ts::k_star_off);
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip(pinned ? "Unpin" : "Pin");
    }
    const float button_h = ImGui::GetFrameHeight();
    ImGui::SetCursorScreenPos(ImVec2(button_x, at.y + (h - button_h) / 2));
    if (ts::accent_button(label.c_str(), ImVec2(button_w, 0)))
    {
        run(row, shift_down() ? core::GiveAmount::Ten : m_amount);
    }
    ImGui::PopID();
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy(ImVec2(w, h));
}

} // namespace gsscoop::game
