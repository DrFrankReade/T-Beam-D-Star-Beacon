#include "web_json.h"

FixedBufferPrint::FixedBufferPrint(char* buffer, size_t capacity):
    m_buffer(buffer),
    m_capacity(capacity)
{
    reset();
}

void FixedBufferPrint::reset()
{
    m_pos = 0;
    m_overflow = false;
    if(m_capacity > 0)
    {
        m_buffer[0] = '\0';
    }
}

void FixedBufferPrint::setBuffer(char* buffer, size_t capacity)
{
    m_buffer = buffer;
    m_capacity = capacity;
    reset();
}

size_t FixedBufferPrint::write(uint8_t ch)
{
    if(m_capacity == 0)
    {
        return 1;
    }
    if(m_pos + 1 < m_capacity)
    {
        m_buffer[m_pos++] = static_cast<char>(ch);
        m_buffer[m_pos] = '\0';
    }
    else
    {
        m_overflow = true;
    }
    return 1;
}

size_t FixedBufferPrint::write(const uint8_t* buffer, size_t size)
{
    for(size_t i = 0; i < size; i++)
    {
        write(buffer[i]);
    }
    return size;
}

const char* FixedBufferPrint::c_str()
{
    if(m_capacity > 0)
    {
        m_buffer[m_pos < m_capacity ? m_pos : m_capacity - 1] = '\0';
    }
    return m_buffer;
}

bool FixedBufferPrint::overflowed() const
{
    return m_overflow;
}

size_t FixedBufferPrint::length() const
{
    return m_pos;
}

size_t FixedBufferPrint::capacity() const
{
    return m_capacity;
}

void printJsonText(Print& out, const char* value, size_t length)
{
    out.print('"');
    for(size_t i = 0; i < length; i++)
    {
        char c = value[i];
        switch(c)
        {
        case '"':
            out.print("\\\"");
            break;
        case '\\':
            out.print("\\\\");
            break;
        case '\n':
            out.print("\\n");
            break;
        case '\r':
            out.print("\\r");
            break;
        case '\t':
            out.print("\\t");
            break;
        default:
            if(static_cast<uint8_t>(c) < 0x20)
            {
                out.print(' ');
            }
            else
            {
                out.print(c);
            }
            break;
        }
    }
    out.print('"');
}

void printJsonString(Print& out, const String& value)
{
    printJsonText(out, value.c_str(), value.length());
}

void printJsonCString(Print& out, const char* value)
{
    if(value == nullptr)
    {
        printJsonText(out, "", 0);
        return;
    }
    printJsonText(out, value, strlen(value));
}

void printJsonStringField(Print& out, const char* name, const String& value, bool comma)
{
    out.print('"');
    out.print(name);
    out.print("\":");
    printJsonString(out, value);
    if(comma)
    {
        out.print(',');
    }
}

void printJsonCStringField(Print& out, const char* name, const char* value, bool comma)
{
    out.print('"');
    out.print(name);
    out.print("\":");
    printJsonCString(out, value);
    if(comma)
    {
        out.print(',');
    }
}

void printJsonNumberField(Print& out, const char* name, long value, bool comma)
{
    out.print('"');
    out.print(name);
    out.print("\":");
    out.print(value);
    if(comma)
    {
        out.print(',');
    }
}

void printJsonBoolField(Print& out, const char* name, bool value, bool comma)
{
    out.print('"');
    out.print(name);
    out.print("\":");
    out.print(value ? "true" : "false");
    if(comma)
    {
        out.print(',');
    }
}
