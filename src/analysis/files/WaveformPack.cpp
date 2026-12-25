#include "WaveformLevels.h"
#include <algorithm>
#include <bit>
#include <cmath>

/** Only the finest level is stored. Each band is written as differences from one column to the next in Rice
    codes, which halves its size: small numbers get few bits, and every 64 columns choose how few. */
namespace spritz::analysis
{
namespace
{
constexpr std::array<unsigned char, 4> signature { 'A', 'W', 'F', '1' };
constexpr std::size_t blockSize = 64;
constexpr unsigned plain = 7;                   // instead of a Rice parameter: the differences as they are
constexpr unsigned longestRun = 24;             // of ones, after which the difference follows as it is
constexpr std::array bands { &Waveform::Column::low, &Waveform::Column::mid, &Waveform::Column::high };

class BitWriter
{
public:
    explicit BitWriter (std::vector<unsigned char>& t) : target (t) {}

    void write (std::uint32_t value, unsigned bits)
    {
        held |= (std::uint64_t) value << count;
        for (count += bits; count >= 8; count -= 8, held >>= 8) target.push_back ((unsigned char) held);
    }

    void finish()       { if (count > 0) write (0, 8 - count); }

private:
    std::vector<unsigned char>& target;
    std::uint64_t held = 0;
    unsigned count = 0;
};

class BitReader
{
public:
    explicit BitReader (std::span<const unsigned char> s) : source (s) {}

    std::uint32_t read (unsigned bits)
    {
        fill();
        const auto value = (std::uint32_t) (held & ((std::uint64_t (1) << bits) - 1));
        take (bits);
        return value;
    }

    unsigned readOnes (unsigned most)
    {
        fill();
        const auto run = std::min ((unsigned) std::countr_one (held), most);
        take (run < most ? run + 1 : run);
        return run;
    }

    bool isExhausted() const    { return missing; }

private:
    void fill()
    {
        for (; count <= 56 && at < source.size(); count += 8) held |= (std::uint64_t) source[at++] << count;
    }

    void take (unsigned bits)
    {
        missing |= bits > count;
        held >>= bits;
        count -= std::min (bits, count);
    }

    std::span<const unsigned char> source;
    std::size_t at = 0;
    std::uint64_t held = 0;
    unsigned count = 0;
    bool missing = false;
};

/** 0, -1, 1, -2, 2 ... become 0, 1, 2, 3, 4 ... */
unsigned folded (std::uint8_t difference)       { return difference < 128 ? 2u * difference : 2u * (256u - difference) - 1u; }
std::uint8_t unfolded (unsigned value)          { return (std::uint8_t) (value % 2 == 0 ? value / 2 : 256u - (value + 1) / 2); }

unsigned bitsFor (std::span<const unsigned> values, unsigned k)
{
    if (k == plain) return (unsigned) values.size() * 8;
    unsigned bits = 0;
    for (const auto v : values) bits += (v >> k) < longestRun ? (v >> k) + 1 + k : longestRun + 8;
    return bits;
}

void writeBand (BitWriter& out, const std::vector<Waveform::Column>& columns, std::uint8_t Waveform::Column::* band)
{
    std::uint8_t last = 0;
    std::array<unsigned, blockSize> values {};

    for (std::size_t start = 0; start < columns.size(); start += blockSize)
    {
        const auto count = std::min (blockSize, columns.size() - start);

        for (std::size_t i = 0; i < count; ++i)
        {
            const auto value = columns[start + i].*band;
            values[i] = folded ((std::uint8_t) (value - last));
            last = value;
        }

        const std::span block (values.data(), count);
        unsigned best = plain;
        for (unsigned k = 0; k < plain; ++k)
            if (bitsFor (block, k) < bitsFor (block, best)) best = k;

        out.write (best, 3);

        for (const auto v : block)
        {
            const auto run = best == plain ? longestRun : v >> best;
            if (best != plain) out.write ((1u << std::min (run, longestRun)) - 1u, std::min (run, longestRun - 1) + 1);
            if (run >= longestRun)  out.write (v, 8);
            else                    out.write (v & ((1u << best) - 1u), best);
        }
    }
}

bool readBand (BitReader& in, std::vector<Waveform::Column>& columns, std::uint8_t Waveform::Column::* band)
{
    std::uint8_t last = 0;

    for (std::size_t start = 0; start < columns.size() && ! in.isExhausted(); start += blockSize)
    {
        const auto k = in.read (3);

        for (std::size_t i = start; i < std::min (columns.size(), start + blockSize); ++i)
        {
            const auto run = k == plain ? longestRun : in.readOnes (longestRun);
            const auto value = run >= longestRun ? in.read (8) : (run << k) + in.read (k);
            last = (std::uint8_t) (last + unfolded (value & 0xff));
            columns[i].*band = last;
        }
    }

    return ! in.isExhausted();
}
}

std::vector<unsigned char> pack (const Waveform& wave)
{
    std::vector<unsigned char> bytes (signature.begin(), signature.end());
    if (wave.levels.empty()) return bytes;

    const bool hasStems = std::all_of (wave.stems.begin(), wave.stems.end(), [&] (auto& s) { return ! s.empty() && s.front().size() == wave.levels.front().size(); });
    BitWriter out (bytes);
    out.write ((std::uint32_t) wave.levels.front().size(), 32);
    out.write ((std::uint32_t) std::llround (wave.seconds * 10000), 32);        // enough for 119 hours
    out.write (hasStems ? 1 : 0, 8);

    for (const auto band : bands) writeBand (out, wave.levels.front(), band);
    if (hasStems)
        for (const auto& stem : wave.stems)
            for (const auto band : bands) writeBand (out, stem.front(), band);

    out.finish();
    return bytes;
}

std::optional<Waveform> unpackWaveform (std::span<const unsigned char> bytes)
{
    if (bytes.size() < signature.size() + 9 || ! std::equal (signature.begin(), signature.end(), bytes.begin())) return {};

    BitReader in (bytes.subspan (signature.size()));
    const std::size_t columns = in.read (32);
    Waveform wave;
    wave.seconds = in.read (32) / 10000.0;
    const bool hasStems = in.read (8) != 0;
    if (columns > bytes.size() * 8) return {};      // each takes three bits or more

    const auto readLevels = [&] (std::vector<std::vector<Waveform::Column>>& levels)
    {
        std::vector<Waveform::Column> finest (columns);
        for (const auto band : bands)
            if (! readBand (in, finest, band)) return false;
        levels = withLevels (std::move (finest));
        return true;
    };

    if (! readLevels (wave.levels)) return {};
    if (hasStems)
        for (auto& stem : wave.stems)
            if (! readLevels (stem)) return {};

    return wave;
}
}
