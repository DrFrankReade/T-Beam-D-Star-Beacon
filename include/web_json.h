#pragma once

#include <Arduino.h>

class FixedBufferPrint : public Print
{
public:
    FixedBufferPrint(char* buffer, size_t capacity);

    using Print::write;

    void reset();
    void setBuffer(char* buffer, size_t capacity);
    size_t write(uint8_t ch) override;
    size_t write(const uint8_t* buffer, size_t size) override;
    const char* c_str();
    bool overflowed() const;
    size_t length() const;
    size_t capacity() const;

private:
    char* m_buffer;
    size_t m_capacity;
    size_t m_pos{0};
    bool m_overflow{false};
};

// Small JSON helpers for allocation-free WebServer responses.
// All untrusted RF/app text must pass through these escaping helpers before
// being sent to the browser.
void printJsonText(Print& out, const char* value, size_t length);
void printJsonString(Print& out, const String& value);
void printJsonCString(Print& out, const char* value);
void printJsonStringField(Print& out, const char* name, const String& value, bool comma = true);
void printJsonCStringField(Print& out, const char* name, const char* value, bool comma = true);
void printJsonNumberField(Print& out, const char* name, long value, bool comma = true);
void printJsonBoolField(Print& out, const char* name, bool value, bool comma = true);
