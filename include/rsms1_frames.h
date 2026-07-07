#pragma once

#include <Arduino.h>

namespace rsms1
{
static constexpr size_t FRAME_BUFFER_SIZE{512};

// App-level RS-MS1 text frames carried over Bluetooth SPP or D-Star app data.
// This deliberately excludes RF DV framing, fill frames, and native 20-char DV text.
struct TextFrame
{
    bool isMessage{false};
    bool validAddressChecksum{false};
    bool validTextChecksum{false};
    bool hasPictureBinding{false};
    String source;
    String destination;
    String control;
    String text;
    uint8_t pictureNumber{0};
    String error;
};

// RS-MS1 text checksum: additive 8-bit sum over unescaped user text bytes.
uint8_t textChecksum(const char* text, size_t length);
uint8_t textChecksum(const uint8_t* text, size_t length);
// RS-MS1 address/control checksum used in the "0011xx" text control field.
uint8_t addressChecksum(const String& source, const String& destination);
String textControlField(const String& source, const String& destination);
// Empirical reserved-byte set from bench captures. Do not escape every <0x20 byte.
bool shouldEscape(uint8_t value);
bool appendByte(uint8_t* output, size_t capacity, uint16_t& pos, uint8_t value);
bool appendEscapedByte(uint8_t* output, size_t capacity, uint16_t& pos, uint8_t value);
bool unescapeBytes(const uint8_t* input, size_t inputLength, uint8_t* output,
                   size_t outputCapacity, size_t& outputLength);
bool isSixHexField(const String& value);
bool parseTextFrame(const char* raw, uint16_t length, TextFrame& frame);
String payloadCallsign(String callsign, const char* fallback);
uint8_t asciiBitDistance(char left, char right);
bool buildTextFrame(const String& source, const String& destination, const String& text,
                    uint8_t* output, size_t outputCapacity, uint16_t& outputLength,
                    String& control, String& error);
bool buildPictureTextFrame(const String& source, const String& destination, const String& text,
                           uint8_t pictureNumber, uint8_t* output, size_t outputCapacity,
                           uint16_t& outputLength, String& control, String& error);
}
