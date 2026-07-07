#include "rsms1_frames.h"

namespace rsms1
{
namespace
{
uint8_t countSetBits(uint8_t value)
{
    uint8_t count{0};
    while(value)
    {
        count += value & 0x01;
        value >>= 1;
    }
    return count;
}

bool startsWithBytes(const uint8_t* data, size_t length, const char* prefix)
{
    size_t prefixLength = strlen(prefix);
    return length >= prefixLength && memcmp(data, prefix, prefixLength) == 0;
}

String printableAppData(const char* raw, uint16_t length)
{
    String out;
    for(uint16_t i = 0; i < length && out.length() < FRAME_BUFFER_SIZE - 1; i++)
    {
        uint8_t ch = static_cast<uint8_t>(raw[i]);
        if(ch >= 0x20 && ch <= 0x7E)
        {
            out += static_cast<char>(ch);
        }
        else if(ch == '\r' || ch == '\n')
        {
            out += '\n';
        }
    }
    out.trim();
    return out;
}

bool isHexDigitChar(char ch)
{
    return (ch >= '0' && ch <= '9') ||
           (ch >= 'A' && ch <= 'F') ||
           (ch >= 'a' && ch <= 'f');
}

uint8_t hexDigitValue(char ch)
{
    if(ch >= '0' && ch <= '9')
    {
        return ch - '0';
    }
    if(ch >= 'A' && ch <= 'F')
    {
        return ch - 'A' + 10;
    }
    if(ch >= 'a' && ch <= 'f')
    {
        return ch - 'a' + 10;
    }
    return 0;
}

char nearestHexDigit(char ch, bool& ok)
{
    if(ch >= '0' && ch <= '9')
    {
        ok = true;
        return ch;
    }
    if(ch >= 'A' && ch <= 'F')
    {
        ok = true;
        return ch;
    }
    if(ch >= 'a' && ch <= 'f')
    {
        ok = true;
        return static_cast<char>(ch - 'a' + 'A');
    }

    static const char hexDigits[] = "0123456789ABCDEF";
    char best{'0'};
    uint8_t bestDistance{8};
    uint8_t matches{0};
    for(uint8_t i = 0; i < 16; i++)
    {
        uint8_t distance = asciiBitDistance(ch, hexDigits[i]);
        if(distance < bestDistance)
        {
            bestDistance = distance;
            best = hexDigits[i];
            matches = 1;
        }
        else if(distance == bestDistance)
        {
            matches++;
        }
    }
    ok = bestDistance <= 1 && matches == 1;
    return best;
}

bool canonicalizeSixHexDigits(String& value, int start)
{
    if(start < 0 || start + 6 > static_cast<int>(value.length()))
    {
        return false;
    }
    for(uint8_t i = 0; i < 6; i++)
    {
        bool ok{false};
        char normalized = nearestHexDigit(value[start + i], ok);
        if(!ok)
        {
            return false;
        }
        value.setCharAt(start + i, normalized);
    }
    return true;
}

uint8_t asciiBitDistanceToLiteral(const String& value, const char* literal, uint8_t length)
{
    if(value.length() < length)
    {
        return 255;
    }
    uint8_t distance{0};
    for(uint8_t i = 0; i < length; i++)
    {
        distance += asciiBitDistance(value[i], literal[i]);
    }
    return distance;
}

int findNthByte(const uint8_t* data, size_t length, uint8_t targetByte, uint8_t targetCount)
{
    uint8_t count{0};
    for(size_t i = 0; i < length; i++)
    {
        if(data[i] == targetByte)
        {
            count++;
            if(count == targetCount)
            {
                return static_cast<int>(i);
            }
        }
    }
    return -1;
}

String bytesToString(const uint8_t* data, size_t length)
{
    String value;
    value.reserve(length);
    for(size_t i = 0; i < length; i++)
    {
        if(data[i] != '\0')
        {
            value += static_cast<char>(data[i]);
        }
    }
    return value;
}
}

uint8_t asciiBitDistance(char left, char right)
{
    return countSetBits(static_cast<uint8_t>(left) ^ static_cast<uint8_t>(right));
}

uint8_t textChecksum(const char* text, size_t length)
{
    uint8_t checksum = 0;
    for(size_t i = 0; i < length; i++)
    {
        checksum += static_cast<uint8_t>(text[i]);
    }
    return checksum;
}

uint8_t textChecksum(const uint8_t* text, size_t length)
{
    uint8_t checksum = 0;
    for(size_t i = 0; i < length; i++)
    {
        checksum += text[i];
    }
    return checksum;
}

uint8_t addressChecksum(const String& source, const String& destination)
{
    uint8_t checksum = 0x1A;
    for(size_t i = 0; i < static_cast<size_t>(source.length()); i++)
    {
        checksum += static_cast<uint8_t>(source[i]);
    }
    for(size_t i = 0; i < static_cast<size_t>(destination.length()); i++)
    {
        checksum += static_cast<uint8_t>(destination[i]);
    }
    return checksum;
}

String textControlField(const String& source, const String& destination)
{
    uint8_t checksum = addressChecksum(source, destination);
    char control[7];
    snprintf(control, sizeof(control), "0011%02X", checksum);
    return String(control);
}

bool shouldEscape(uint8_t value)
{
    switch(value)
    {
    case 0x00:
    case 0x0D:
    case 0x11:
    case 0x13:
    case 0x1A:
    case 0x24:
    case 0x2C:
    case 0xE7:
    case 0xEF:
    case 0xFD:
    case 0xFE:
    case 0xFF:
        return true;
    default:
        return false;
    }
}

bool appendByte(uint8_t* output, size_t capacity, uint16_t& pos, uint8_t value)
{
    if(pos >= capacity)
    {
        return false;
    }
    output[pos++] = value;
    return true;
}

bool appendEscapedByte(uint8_t* output, size_t capacity, uint16_t& pos, uint8_t value)
{
    if(shouldEscape(value))
    {
        if(pos + 2 > capacity)
        {
            return false;
        }
        output[pos++] = 0xEF;
        output[pos++] = value ^ 0x80;
        return true;
    }
    return appendByte(output, capacity, pos, value);
}

bool unescapeBytes(const uint8_t* input, size_t inputLength, uint8_t* output,
                   size_t outputCapacity, size_t& outputLength)
{
    outputLength = 0;
    for(size_t i = 0; i < inputLength; i++)
    {
        uint8_t value = input[i];
        if(value == 0xEF)
        {
            if(i + 1 >= inputLength)
            {
                return false;
            }
            value = input[++i] ^ 0x80;
        }
        if(outputLength >= outputCapacity)
        {
            return false;
        }
        output[outputLength++] = value;
    }
    return true;
}

bool isSixHexField(const String& value)
{
    if(value.length() != 6)
    {
        return false;
    }
    for(uint8_t i = 0; i < 6; i++)
    {
        if(!isHexDigitChar(value[i]))
        {
            return false;
        }
    }
    return true;
}

bool parseTextFrame(const char* raw, uint16_t length, TextFrame& frame)
{
    const uint8_t* data = reinterpret_cast<const uint8_t*>(raw);
    frame = TextFrame{};
    if(!startsWithBytes(data, length, "$$Msg,"))
    {
        String printable = printableAppData(raw, length);
        if(printable.length() < 6 || asciiBitDistanceToLiteral(printable, "$$Msg,", 6) > 2)
        {
            frame.error = "not-message";
            return false;
        }
    }
    frame.isMessage = true;

    int firstComma = findNthByte(data, length, ',', 1);
    int secondComma = findNthByte(data, length, ',', 2);
    int thirdComma = findNthByte(data, length, ',', 3);
    if(firstComma < 0 || secondComma < 0 || thirdComma < 0 ||
       thirdComma + 7 > static_cast<int>(length))
    {
        frame.error = "bad-header";
        return false;
    }

    frame.source = bytesToString(data + firstComma + 1, secondComma - firstComma - 1);
    frame.destination = bytesToString(data + secondComma + 1, thirdComma - secondComma - 1);
    frame.control = bytesToString(data + thirdComma + 1, 6);
    if(!isSixHexField(frame.control) || !frame.control.startsWith("0011"))
    {
        String recoveredControl = frame.control;
        if(canonicalizeSixHexDigits(recoveredControl, 0))
        {
            frame.control = recoveredControl;
        }
    }
    frame.control.toUpperCase();
    if(!isSixHexField(frame.control) || !frame.control.startsWith("0011"))
    {
        frame.error = "bad-control";
        return false;
    }

    String expectedControl = textControlField(frame.source, frame.destination);
    frame.validAddressChecksum = frame.control == expectedControl;

    size_t payloadStart = thirdComma + 1 + 6;
    if(payloadStart >= length)
    {
        frame.error = "empty-payload";
        return false;
    }

    uint8_t payload[FRAME_BUFFER_SIZE];
    size_t payloadLength{0};
    if(!unescapeBytes(data + payloadStart, length - payloadStart,
                      payload, sizeof(payload), payloadLength) ||
       payloadLength == 0)
    {
        frame.error = "bad-escape";
        return false;
    }

    size_t textChecksumIndex = payloadLength - 1;
    if(payloadLength >= 5)
    {
        size_t suffixStart = payloadLength - 4;
        if(payload[suffixStart] == ',' &&
           isHexDigitChar(static_cast<char>(payload[suffixStart + 1])) &&
           isHexDigitChar(static_cast<char>(payload[suffixStart + 2])))
        {
            uint8_t expectedSuffixChecksum = payload[suffixStart + 1] + payload[suffixStart + 2];
            if(payload[payloadLength - 1] == expectedSuffixChecksum)
            {
                frame.hasPictureBinding = true;
                frame.pictureNumber = (hexDigitValue(static_cast<char>(payload[suffixStart + 1])) << 4) |
                                      hexDigitValue(static_cast<char>(payload[suffixStart + 2]));
                textChecksumIndex = suffixStart - 1;
            }
        }
    }

    size_t textLength = textChecksumIndex;
    uint8_t expectedTextChecksum = textChecksum(payload, textLength);
    uint8_t actualTextChecksum = payload[textChecksumIndex];
    frame.validTextChecksum = expectedTextChecksum == actualTextChecksum;
    frame.text = bytesToString(payload, textLength);
    if(!frame.validAddressChecksum)
    {
        frame.error = "bad-address-checksum";
        return false;
    }
    if(!frame.validTextChecksum)
    {
        frame.error = "bad-text-checksum";
        return false;
    }
    return true;
}

String payloadCallsign(String callsign, const char* fallback)
{
    callsign.trim();
    callsign.toUpperCase();
    if(callsign.isEmpty())
    {
        callsign = fallback;
    }
    return callsign.substring(0, 8);
}

bool buildTextFrame(const String& source, const String& destination, const String& text,
                    uint8_t* output, size_t outputCapacity, uint16_t& outputLength,
                    String& control, String& error)
{
    outputLength = 0;
    control = textControlField(source, destination);
    String prefix = String("$$Msg,") + source + "," + destination + "," + control;

    uint16_t needed = prefix.length() + 2; // CR + NUL terminator
    for(size_t i = 0; i < static_cast<size_t>(text.length()); i++)
    {
        needed += shouldEscape(static_cast<uint8_t>(text[i])) ? 2 : 1;
    }
    uint8_t checksum = textChecksum(text.c_str(), text.length());
    needed += shouldEscape(checksum) ? 2 : 1;
    if(needed > outputCapacity)
    {
        error = "payload-too-large";
        return false;
    }

    uint16_t pos{0};
    for(size_t i = 0; i < static_cast<size_t>(prefix.length()); i++)
    {
        output[pos++] = static_cast<uint8_t>(prefix[i]);
    }
    for(size_t i = 0; i < static_cast<size_t>(text.length()); i++)
    {
        if(!appendEscapedByte(output, outputCapacity, pos, static_cast<uint8_t>(text[i])))
        {
            error = "payload-too-large";
            return false;
        }
    }
    if(!appendEscapedByte(output, outputCapacity, pos, checksum) ||
       !appendByte(output, outputCapacity, pos, '\r') ||
       !appendByte(output, outputCapacity, pos, '\0'))
    {
        error = "payload-too-large";
        return false;
    }
    outputLength = pos;
    return true;
}

bool buildPictureTextFrame(const String& source, const String& destination, const String& text,
                           uint8_t pictureNumber, uint8_t* output, size_t outputCapacity,
                           uint16_t& outputLength, String& control, String& error)
{
    outputLength = 0;
    control = textControlField(source, destination);
    String prefix = String("$$Msg,") + source + "," + destination + "," + control;

    char pictureHex[3];
    snprintf(pictureHex, sizeof(pictureHex), "%02X", pictureNumber);
    uint8_t suffixChecksum = static_cast<uint8_t>(pictureHex[0]) +
                             static_cast<uint8_t>(pictureHex[1]);

    uint16_t needed = prefix.length() + 4 + 2; // suffix + CR + NUL terminator
    for(size_t i = 0; i < static_cast<size_t>(text.length()); i++)
    {
        needed += shouldEscape(static_cast<uint8_t>(text[i])) ? 2 : 1;
    }
    uint8_t checksum = textChecksum(text.c_str(), text.length());
    needed += shouldEscape(checksum) ? 2 : 1;
    if(needed > outputCapacity)
    {
        error = "payload-too-large";
        return false;
    }

    uint16_t pos{0};
    for(size_t i = 0; i < static_cast<size_t>(prefix.length()); i++)
    {
        output[pos++] = static_cast<uint8_t>(prefix[i]);
    }
    for(size_t i = 0; i < static_cast<size_t>(text.length()); i++)
    {
        if(!appendEscapedByte(output, outputCapacity, pos, static_cast<uint8_t>(text[i])))
        {
            error = "payload-too-large";
            return false;
        }
    }
    if(!appendEscapedByte(output, outputCapacity, pos, checksum) ||
       !appendByte(output, outputCapacity, pos, ',') ||
       !appendByte(output, outputCapacity, pos, pictureHex[0]) ||
       !appendByte(output, outputCapacity, pos, pictureHex[1]) ||
       !appendByte(output, outputCapacity, pos, suffixChecksum) ||
       !appendByte(output, outputCapacity, pos, '\r') ||
       !appendByte(output, outputCapacity, pos, '\0'))
    {
        error = "payload-too-large";
        return false;
    }
    outputLength = pos;
    return true;
}
}
