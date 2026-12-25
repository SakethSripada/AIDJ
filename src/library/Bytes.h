#pragma once

#include <bit>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/** Numbers and text in the bytes of a database field, the same on every machine. */
namespace spritz::library
{
class ByteWriter
{
public:
    std::vector<unsigned char> bytes;

    void byte (std::uint8_t value)              { bytes.push_back (value); }
    void number16 (std::uint16_t value)         { little (value, 2); }
    void single (float value)                   { little (std::bit_cast<std::uint32_t> (value), 4); }
    void real (double value)                    { little (std::bit_cast<std::uint64_t> (value), 8); }
    void number32 (std::uint32_t value)         { little (value, 4); }

    /** Small numbers take one byte. */
    void count (std::uint64_t value)
    {
        for (; value >= 0x80; value >>= 7) byte ((std::uint8_t) (value | 0x80));
        byte ((std::uint8_t) value);
    }

    void integer (std::int64_t value)           { count (((std::uint64_t) value << 1) ^ (std::uint64_t) (value >> 63)); }

    void text (std::string_view value)
    {
        count (value.size());
        bytes.insert (bytes.end(), value.begin(), value.end());
    }

private:
    void little (std::uint64_t value, int size) { for (int i = 0; i < size; ++i) byte ((std::uint8_t) (value >> (8 * i))); }
};

/** Reading past the end gives zeros and sets `failed`, so damage has to be checked for only once. */
class ByteReader
{
public:
    explicit ByteReader (std::span<const unsigned char> data) : bytes (data) {}

    bool failed = false;

    std::uint8_t byte()
    {
        if (at < bytes.size()) return bytes[at++];
        failed = true;
        return 0;
    }

    std::uint16_t number16()                    { return (std::uint16_t) little (2); }
    std::uint32_t number32()                    { return (std::uint32_t) little (4); }
    float single()                              { return std::bit_cast<float> ((std::uint32_t) little (4)); }
    double real()                               { return std::bit_cast<double> (little (8)); }

    std::uint64_t count()
    {
        std::uint64_t value = 0;
        for (int shift = 0; shift < 64; shift += 7)
        {
            const auto next = byte();
            value |= (std::uint64_t) (next & 0x7f) << shift;
            if (next < 0x80) return value;
        }
        failed = true;
        return 0;
    }

    /** A count of things that take at least `bytesEach`, so that a damaged one can't ask for all memory. */
    std::size_t countOf (std::size_t bytesEach)
    {
        const auto value = count();
        if (value <= (bytes.size() - at) / bytesEach) return (std::size_t) value;
        failed = true;
        return 0;
    }

    std::int64_t integer()
    {
        const auto value = count();
        return (std::int64_t) (value >> 1) ^ -(std::int64_t) (value & 1);
    }

    std::string text()
    {
        const auto size = countOf (1);
        std::string value ((const char*) bytes.data() + at, size);
        at += size;
        return value;
    }

private:
    std::uint64_t little (int size)
    {
        std::uint64_t value = 0;
        for (int i = 0; i < size; ++i) value |= (std::uint64_t) byte() << (8 * i);
        return value;
    }

    std::span<const unsigned char> bytes;
    std::size_t at = 0;
};
}
