#include "rsms1_picture.h"

namespace rsms1
{
namespace
{
bool startsWithBytes(const uint8_t* data, size_t length, const char* prefix)
{
    size_t prefixLength = strlen(prefix);
    return length >= prefixLength && memcmp(data, prefix, prefixLength) == 0;
}

bool isHexDigit(char ch)
{
    return (ch >= '0' && ch <= '9') ||
           (ch >= 'A' && ch <= 'F') ||
           (ch >= 'a' && ch <= 'f');
}

uint8_t hexValue(char ch)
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

bool parseHexByte(const char* text, uint8_t& value)
{
    if(!isHexDigit(text[0]) || !isHexDigit(text[1]))
    {
        return false;
    }
    value = (hexValue(text[0]) << 4) | hexValue(text[1]);
    return true;
}

bool parseControlField(const String& control, uint8_t& sequence, uint8_t& check)
{
    return control.length() == 4 &&
           parseHexByte(control.c_str(), sequence) &&
           parseHexByte(control.c_str() + 2, check);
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

bool pictureGeometryForRecord(uint8_t record, PictureGeometry& geometry)
{
    if(record >= PICTURE_RECORD_160X120_25 && record <= PICTURE_RECORD_160X120_75)
    {
        geometry.width = 160;
        geometry.height = 128;
        geometry.tilesX = 10;
        geometry.tilesY = 8;
        geometry.tileCount = 80;
        return true;
    }
    if(record >= PICTURE_RECORD_320X240_25 && record <= PICTURE_RECORD_320X240_75)
    {
        geometry.width = 320;
        geometry.height = 240;
        geometry.tilesX = 20;
        geometry.tilesY = 15;
        geometry.tileCount = 300;
        return true;
    }
    if(record >= PICTURE_RECORD_640X480_25 && record <= PICTURE_RECORD_640X480_75)
    {
        geometry.width = 640;
        geometry.height = 480;
        geometry.tilesX = 40;
        geometry.tilesY = 30;
        geometry.tileCount = 1200;
        return true;
    }
    geometry = PictureGeometry{};
    return false;
}

uint8_t pictureQualityForRecord(uint8_t record)
{
    if((record >= PICTURE_RECORD_160X120_25 && record <= PICTURE_RECORD_160X120_75) ||
       (record >= PICTURE_RECORD_320X240_25 && record <= PICTURE_RECORD_320X240_75) ||
       (record >= PICTURE_RECORD_640X480_25 && record <= PICTURE_RECORD_640X480_75))
    {
        switch(record & 0x07)
        {
        case 0:
            return 25;
        case 1:
            return 50;
        case 2:
            return 75;
        default:
            break;
        }
    }
    return 0;
}

uint8_t pictureControlCheck(const String& source, const String& destination, uint8_t sequence)
{
    char pictureHex[3];
    snprintf(pictureHex, sizeof(pictureHex), "%02X", sequence);

    uint8_t check = 0x58;
    for(size_t i = 0; i < static_cast<size_t>(source.length()); i++)
    {
        check += static_cast<uint8_t>(source[i]);
    }
    for(size_t i = 0; i < static_cast<size_t>(destination.length()); i++)
    {
        check += static_cast<uint8_t>(destination[i]);
    }
    check += static_cast<uint8_t>(pictureHex[0]);
    check += static_cast<uint8_t>(pictureHex[1]);
    return check;
}

String pictureControlField(const String& source, const String& destination, uint8_t sequence)
{
    char control[5];
    snprintf(control, sizeof(control), "%02X%02X", sequence, pictureControlCheck(source, destination, sequence));
    return String(control);
}

uint8_t pictureTileChecksum(uint8_t record, uint8_t x, uint8_t y,
                            const uint8_t* jpeg, size_t jpegLength)
{
    uint8_t checksum = picturePayloadChecksum(&record, 1);
    checksum += x;
    checksum += y;
    for(size_t i = 0; i < jpegLength; i++)
    {
        checksum += jpeg[i];
    }
    return checksum;
}

uint8_t picturePayloadChecksum(const uint8_t* payload, size_t payloadLengthWithoutChecksum)
{
    uint8_t checksum{0};
    for(size_t i = 0; i < payloadLengthWithoutChecksum; i++)
    {
        checksum += payload[i];
    }
    return checksum;
}

bool parsePictureRawFrame(const char* raw, uint16_t length, uint8_t* scratch,
                          size_t scratchCapacity, PictureRawFrame& frame)
{
    const uint8_t* data = reinterpret_cast<const uint8_t*>(raw);
    frame = PictureRawFrame{};
    if(!startsWithBytes(data, length, "$$Pic,"))
    {
        frame.error = "not-picture";
        return false;
    }
    frame.isPicture = true;

    int firstComma = findNthByte(data, length, ',', 1);
    int secondComma = findNthByte(data, length, ',', 2);
    int thirdComma = findNthByte(data, length, ',', 3);
    if(firstComma < 0 || secondComma < 0)
    {
        frame.error = "bad-header";
        return false;
    }

    frame.source = bytesToString(data + firstComma + 1, secondComma - firstComma - 1);
    size_t payloadStart{0};

    if(thirdComma >= 0 && thirdComma + 5 <= static_cast<int>(length))
    {
        frame.destination = bytesToString(data + secondComma + 1, thirdComma - secondComma - 1);
        frame.control = bytesToString(data + thirdComma + 1, 4);
        payloadStart = thirdComma + 1 + 4;
    }
    else
    {
        bool recovered{false};
        size_t destinationStart = secondComma + 1;
        size_t maxControlStart = min(length > 4 ? length - 4 : destinationStart,
                                     destinationStart + 8);
        for(size_t controlStart = destinationStart; controlStart <= maxControlStart; controlStart++)
        {
            if(controlStart + 4 > length)
            {
                break;
            }
            String recoveredDestination = bytesToString(data + destinationStart,
                                                        controlStart - destinationStart);
            String recoveredControl = bytesToString(data + controlStart, 4);
            recoveredControl.toUpperCase();
            uint8_t sequence{0};
            uint8_t check{0};
            size_t candidatePayloadStart = controlStart + 4;
            size_t candidatePayloadLength{0};
            if(parseControlField(recoveredControl, sequence, check) &&
               candidatePayloadStart < length &&
               unescapeBytes(data + candidatePayloadStart, length - candidatePayloadStart,
                             scratch, scratchCapacity, candidatePayloadLength) &&
               candidatePayloadLength >= 2 &&
               scratch[candidatePayloadLength - 1] == picturePayloadChecksum(scratch, candidatePayloadLength - 1))
            {
                frame.destination = recoveredDestination;
                frame.control = recoveredControl;
                frame.sequence = sequence;
                frame.check = check;
                payloadStart = candidatePayloadStart;
                recovered = true;
                break;
            }
        }
        if(!recovered)
        {
            frame.error = "bad-header";
            return false;
        }
    }

    frame.control.toUpperCase();
    if(frame.sequence == 0 && frame.check == 0 &&
       !parseControlField(frame.control, frame.sequence, frame.check))
    {
        frame.error = "bad-control";
        return false;
    }

    frame.validControl = true;

    if(payloadStart >= length)
    {
        frame.error = "empty-payload";
        return false;
    }

    size_t payloadLength{0};
    if(!unescapeBytes(data + payloadStart, length - payloadStart,
                      scratch, scratchCapacity, payloadLength) ||
       payloadLength < 2)
    {
        frame.error = "bad-escape";
        return false;
    }

    frame.payload = scratch;
    frame.payloadLength = payloadLength;
    frame.record = scratch[0];
    frame.payloadChecksum = scratch[payloadLength - 1];
    frame.validPayloadChecksum = frame.payloadChecksum == picturePayloadChecksum(scratch, payloadLength - 1);
    if(!frame.validPayloadChecksum)
    {
        frame.error = "bad-picture-payload-checksum";
        return false;
    }
    return true;
}

bool parsePictureTileFrame(const char* raw, uint16_t length, uint8_t* scratch,
                           size_t scratchCapacity, PictureTileFrame& frame)
{
    frame = PictureTileFrame{};
    PictureRawFrame rawFrame;
    if(!parsePictureRawFrame(raw, length, scratch, scratchCapacity, rawFrame))
    {
        frame.isPicture = rawFrame.isPicture;
        frame.source = rawFrame.source;
        frame.destination = rawFrame.destination;
        frame.control = rawFrame.control;
        frame.sequence = rawFrame.sequence;
        frame.check = rawFrame.check;
        frame.validControl = rawFrame.validControl;
        frame.error = rawFrame.error;
        return false;
    }

    if(rawFrame.payloadLength < 5)
    {
        frame.error = "short-tile-record";
        return false;
    }
    frame.isPicture = true;
    frame.validControl = rawFrame.validControl;
    frame.source = rawFrame.source;
    frame.destination = rawFrame.destination;
    frame.control = rawFrame.control;
    frame.sequence = rawFrame.sequence;
    frame.check = rawFrame.check;
    frame.record = rawFrame.payload[0];
    frame.x = rawFrame.payload[1];
    frame.y = rawFrame.payload[2];
    frame.jpeg = rawFrame.payload + 3;
    frame.jpegLength = rawFrame.payloadLength - 4;
    uint8_t actualChecksum = rawFrame.payload[rawFrame.payloadLength - 1];
    frame.validTileChecksum = actualChecksum == pictureTileChecksum(frame.record, frame.x, frame.y,
                                                                    frame.jpeg, frame.jpegLength);
    if(!frame.validTileChecksum)
    {
        frame.error = "bad-tile-checksum";
        return false;
    }

    PictureGeometry geometry;
    if(!pictureGeometryForRecord(frame.record, geometry) ||
       frame.x >= geometry.tilesX || frame.y >= geometry.tilesY)
    {
        frame.error = "bad-tile-coordinate";
        return false;
    }
    return true;
}

bool buildPictureTileFrame(const String& source, const String& destination, uint8_t sequence,
                           uint8_t record, uint8_t x, uint8_t y,
                           const uint8_t* jpeg, size_t jpegLength,
                           uint8_t* output, size_t outputCapacity, uint16_t& outputLength,
                           String& control, String& error)
{
    outputLength = 0;
    PictureGeometry geometry;
    if(!pictureGeometryForRecord(record, geometry))
    {
        error = "bad-record";
        return false;
    }
    if(x >= geometry.tilesX || y >= geometry.tilesY)
    {
        error = "bad-tile-coordinate";
        return false;
    }
    if(jpeg == nullptr || jpegLength == 0)
    {
        error = "empty-tile";
        return false;
    }

    control = pictureControlField(source, destination, sequence);
    String prefix = String("$$Pic,") + source + "," + destination + "," + control;

    uint8_t checksum = pictureTileChecksum(record, x, y, jpeg, jpegLength);
    uint16_t needed = prefix.length() + 1; // CR terminator
    uint8_t headerBytes[3] = {record, x, y};
    for(uint8_t value: headerBytes)
    {
        needed += shouldEscape(value) ? 2 : 1;
    }
    for(size_t i = 0; i < jpegLength; i++)
    {
        needed += shouldEscape(jpeg[i]) ? 2 : 1;
    }
    needed += shouldEscape(checksum) ? 2 : 1;
    if(needed > outputCapacity)
    {
        error = "picture-frame-too-large";
        return false;
    }

    uint16_t pos{0};
    for(size_t i = 0; i < static_cast<size_t>(prefix.length()); i++)
    {
        output[pos++] = static_cast<uint8_t>(prefix[i]);
    }
    for(uint8_t value: headerBytes)
    {
        if(!appendEscapedByte(output, outputCapacity, pos, value))
        {
            error = "picture-frame-too-large";
            return false;
        }
    }
    for(size_t i = 0; i < jpegLength; i++)
    {
        if(!appendEscapedByte(output, outputCapacity, pos, jpeg[i]))
        {
            error = "picture-frame-too-large";
            return false;
        }
    }
    if(!appendEscapedByte(output, outputCapacity, pos, checksum) ||
       !appendByte(output, outputCapacity, pos, '\r'))
    {
        error = "picture-frame-too-large";
        return false;
    }
    outputLength = pos;
    return true;
}

}
