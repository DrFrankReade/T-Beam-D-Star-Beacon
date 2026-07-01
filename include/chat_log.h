#pragma once

#include <Arduino.h>

static constexpr uint16_t CHAT_LOG_TEXT_SIZE{132};
static constexpr uint8_t CHAT_LOG_STATUS_SIZE{24};

// Fixed-size chat entries keep /api/chat allocation-free after startup.
// The backing array is supplied by main.cpp and normally lives in PSRAM on the T-Beam.
struct ChatLogEntry
{
    uint32_t id{0};
    uint32_t receivedMillis{0};
    char direction[3]{0};
    char utc[10]{0};
    char callsign[9]{0};
    char text[CHAT_LOG_TEXT_SIZE]{0};
    char status[CHAT_LOG_STATUS_SIZE]{0};
};

class ChatLog
{
public:
    // ChatLog does not own entries; begin() may be called with an internal-RAM
    // fallback first and replaced with a larger PSRAM ring during startup.
    void begin(ChatLogEntry* entries, uint16_t capacity, bool inPsram);
    void append(const char* direction, const String& callsign, const String& text,
                const char* status, const String& utc, uint32_t nowMillis);

    uint16_t capacity() const { return m_capacity; }
    uint16_t size() const { return m_size; }
    uint32_t newestId() const { return m_seq; }
    bool inPsram() const { return m_inPsram; }
    const ChatLogEntry& entryAtOffset(uint16_t offset) const;

private:
    ChatLogEntry* m_entries{nullptr};
    uint16_t m_capacity{0};
    uint16_t m_size{0};
    uint16_t m_start{0};
    uint32_t m_seq{0};
    bool m_inPsram{false};
};
