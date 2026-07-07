#pragma once

#include <Arduino.h>
#include "rsms1_frames.h"

namespace rsms1
{
static constexpr uint8_t PICTURE_RECORD_160X120_25{0x00};
static constexpr uint8_t PICTURE_RECORD_160X120_50{0x01};
static constexpr uint8_t PICTURE_RECORD_160X120_75{0x02};
static constexpr uint8_t PICTURE_RECORD_320X240_25{0x08};
static constexpr uint8_t PICTURE_RECORD_320X240_50{0x09};
static constexpr uint8_t PICTURE_RECORD_320X240_75{0x0A};
static constexpr uint8_t PICTURE_RECORD_640X480_25{0x10};
static constexpr uint8_t PICTURE_RECORD_640X480_50{0x11};
static constexpr uint8_t PICTURE_RECORD_640X480_75{0x12};
static constexpr uint8_t PICTURE_RECORD_320X240{PICTURE_RECORD_320X240_50};
static constexpr uint8_t PICTURE_RECORD_640X480{PICTURE_RECORD_640X480_75};
static constexpr uint8_t PICTURE_RECORD_METADATA{0x60};
static constexpr uint16_t PICTURE_TILE_SIZE{16};

struct PictureGeometry
{
    uint16_t width{0};
    uint16_t height{0};
    uint8_t tilesX{0};
    uint8_t tilesY{0};
    uint16_t tileCount{0};
};

struct PictureTileFrame
{
    bool isPicture{false};
    bool validControl{false};
    bool validTileChecksum{false};
    String source;
    String destination;
    String control;
    uint8_t sequence{0};
    uint8_t check{0};
    uint8_t record{0};
    uint8_t x{0};
    uint8_t y{0};
    const uint8_t* jpeg{nullptr};
    size_t jpegLength{0};
    String error;
};

struct PictureRawFrame
{
    bool isPicture{false};
    bool validControl{false};
    bool validPayloadChecksum{false};
    String source;
    String destination;
    String control;
    uint8_t sequence{0};
    uint8_t check{0};
    uint8_t record{0};
    const uint8_t* payload{nullptr};
    size_t payloadLength{0};
    uint8_t payloadChecksum{0};
    String error;
};

bool pictureGeometryForRecord(uint8_t record, PictureGeometry& geometry);
uint8_t pictureQualityForRecord(uint8_t record);
uint8_t pictureControlCheck(const String& source, const String& destination, uint8_t sequence);
String pictureControlField(const String& source, const String& destination, uint8_t sequence);
uint8_t picturePayloadChecksum(const uint8_t* payload, size_t payloadLengthWithoutChecksum);
uint8_t pictureTileChecksum(uint8_t record, uint8_t x, uint8_t y,
                            const uint8_t* jpeg, size_t jpegLength);
bool parsePictureRawFrame(const char* raw, uint16_t length, uint8_t* scratch,
                          size_t scratchCapacity, PictureRawFrame& frame);
bool parsePictureTileFrame(const char* raw, uint16_t length, uint8_t* scratch,
                           size_t scratchCapacity, PictureTileFrame& frame);
bool buildPictureTileFrame(const String& source, const String& destination, uint8_t sequence,
                           uint8_t record, uint8_t x, uint8_t y,
                           const uint8_t* jpeg, size_t jpegLength,
                           uint8_t* output, size_t outputCapacity, uint16_t& outputLength,
                           String& control, String& error);
}
