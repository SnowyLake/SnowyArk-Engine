#include <Editor/UI/EditorConsole.h>

#include <imgui.h>
#include <imgui_stdlib.h>

namespace SnowyArk
{
void EditorConsole::Draw()
{
    const bool updated = Log::CopyHistory(m_Revision, m_Messages);
    if (ImGui::Button("Options"))
    {
        ImGui::OpenPopup("Options");
    }
    if (ImGui::BeginPopup("Options"))
    {
        ImGui::Checkbox("Auto-scroll", &m_AutoScroll);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear"))
    {
        Log::ClearHistory();
        Log::CopyHistory(m_Revision, m_Messages);
    }
    ImGui::SameLine();
    const bool copy = ImGui::Button("Copy");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##Filter", "Filter", &m_Filter);
    ImGui::Separator();

    std::string clipboard;
    if (ImGui::BeginChild("Messages", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
    {
        const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 1.0f));
        for (const auto& message : m_Messages)
        {
            if (!m_Filter.empty() && message.text.find(m_Filter) == std::string::npos)
            {
                continue;
            }
            ImGui::TextUnformatted(message.text.c_str());
            if (copy)
            {
                clipboard += message.text;
                clipboard += '\n';
            }
        }
        ImGui::PopStyleVar();
        if (updated && m_AutoScroll && atBottom)
        {
            ImGui::SetScrollHereY(1.0f);
        }
    }
    ImGui::EndChild();
    if (copy)
    {
        ImGui::SetClipboardText(clipboard.c_str());
    }
}
}
