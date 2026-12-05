#pragma once

#include "McpServer.h"

#include <algorithm>
#include <memory>
#include <mutex>
#include <vector>

namespace NextStudio::Mcp
{
// Owned by the stdio queue. Only admitted tools/call requests get a ticket;
// removing it at dispatch is the point beyond which cancellation has no effect.
class PendingCalls
{
    struct Entry
    {
        juce::String key;
        bool cancelled = false;
    };

public:
    using Ticket = std::shared_ptr<Entry>;

    Ticket enqueue(const juce::var &id)
    {
        if (!Server::isValidRequestId(id))
            return {};
        auto ticket = std::make_shared<Entry>(Entry{keyFor(id), false});
        std::scoped_lock lock(m_mutex);
        m_waiting.push_back(ticket);
        return ticket;
    }

    void cancel(const juce::var &id)
    {
        if (!Server::isValidRequestId(id))
            return;
        const auto key = keyFor(id);
        std::scoped_lock lock(m_mutex);
        for (auto &entry : m_waiting)
            if (entry->key == key)
                entry->cancelled = true;
    }

    bool begin(const Ticket &ticket)
    {
        if (!ticket)
            return true;
        std::scoped_lock lock(m_mutex);
        const auto it = std::find(m_waiting.begin(), m_waiting.end(), ticket);
        if (it == m_waiting.end())
            return false;
        m_waiting.erase(it);
        return !ticket->cancelled;
    }

private:
    static juce::String keyFor(const juce::var &id)
    {
        // JSON strings remain distinct from numbers. Normalise 42.0 and 42
        // without converting int64 IDs through a lossy double.
        if (id.isDouble() && static_cast<double>(id) >= -0x1p63 && static_cast<double>(id) < 0x1p63)
            return juce::String(static_cast<juce::int64>(static_cast<double>(id)));
        return juce::JSON::toString(id, true);
    }

    std::mutex m_mutex;
    std::vector<Ticket> m_waiting;
};
} // namespace NextStudio::Mcp
