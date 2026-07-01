#include "chat_log.h"

namespace
{
void copyToBuffer(char* dest, size_t destSize, const String& value)
{
    if(destSize == 0)
    {
        return;
    }
    size_t n = min(destSize - 1, static_cast<size_t>(value.length()));
    memcpy(dest, value.c_str(), n);
    dest[n] = '\0';
}
}

void ChatLog::begin(ChatLogEntry* entries, uint16_t capacity, bool inPsram)
{
    m_entries = entries;
    m_capacity = capacity;
    m_size = 0;
    m_start = 0;
    m_seq = 0;
    m_inPsram = inPsram;
}

void ChatLog::append(const char* direction, const String& callsign, const String& text,
                     const char* status, const String& utc, uint32_t nowMillis)
{
    if(m_entries == nullptr || m_capacity == 0)
    {
        return;
    }

    String cleanText = text;
    cleanText.replace("\r", " ");
    cleanText.replace("\n", " ");
    cleanText.trim();
    if(cleanText.isEmpty())
    {
        return;
    }

    uint16_t entryIndex{0};
    if(m_size < m_capacity)
    {
        entryIndex = (m_start + m_size) % m_capacity;
        m_size++;
    }
    else
    {
        entryIndex = m_start;
        m_start = (m_start + 1) % m_capacity;
    }

    ChatLogEntry& entry = m_entries[entryIndex];
    memset(&entry, 0, sizeof(entry));
    entry.id = ++m_seq;
    entry.receivedMillis = nowMillis;
    copyToBuffer(entry.direction, sizeof(entry.direction), String(direction == nullptr ? "" : direction));
    copyToBuffer(entry.utc, sizeof(entry.utc), utc);

    String cleanCallsign = callsign;
    cleanCallsign.trim();
    cleanCallsign.toUpperCase();
    copyToBuffer(entry.callsign, sizeof(entry.callsign), cleanCallsign);
    copyToBuffer(entry.text, sizeof(entry.text), cleanText);
    copyToBuffer(entry.status, sizeof(entry.status), String(status == nullptr ? "" : status));
}

const ChatLogEntry& ChatLog::entryAtOffset(uint16_t offset) const
{
    static ChatLogEntry empty{};
    if(m_entries == nullptr || m_capacity == 0 || offset >= m_size)
    {
        return empty;
    }
    uint16_t index = (m_start + offset) % m_capacity;
    return m_entries[index];
}
