#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <Runtime/Core/Log.h>

namespace SnowyArk
{
class EditorConsole
{
    friend class TestRunner;

private:
    std::vector<LogMessage> m_Messages;
    std::string m_Filter;
    uint64_t m_Revision = 0;
    bool m_AutoScroll = true;

public:
    void Draw();
};
}
