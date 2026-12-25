#include "engine/deck/TapeReader.h"
#include <algorithm>
#include <cmath>

namespace spritz::engine
{
TapeReader::TapeReader()
{
    for (auto& buffer : scratch) buffer.resize (longestFade);
}

bool TapeReader::isResident (const Course& course, const PcmAsset& asset, Frame tape) noexcept
{
    float left, right;
    return asset.read (0, tape + course.pieceAt (tape).offset, { &left, 1 }, { &right, 1 });
}

/** How alike both sides of a seam are, from 0 to 1. Two alike sounds add up to twice the level and two
    different ones to 3 dB more, and a fade has to make up for one or the other. */
float TapeReader::likenessAt (const PcmAsset& asset, const Piece& piece) noexcept
{
    if (lastSeam.asset == &asset && lastSeam.end == piece.end && lastSeam.offset == piece.offset && lastSeam.nextOffset == piece.nextOffset)
        return lastSeam.likeness;

    const auto length = (std::size_t) piece.fadeFrames;
    std::array<std::span<float>, 4> x;
    for (std::size_t i = 0; i < 4; ++i) x[i] = std::span (scratch[i]).first (length);

    double both = 0, before = 0, after = 0;

    for (int stem = 0; stem < asset.stems(); ++stem)
    {
        asset.read (stem, piece.end - piece.fadeFrames + piece.offset, x[0], x[1]);
        asset.read (stem, piece.end - piece.fadeFrames + piece.nextOffset, x[2], x[3]);

        for (std::size_t i = 0; i < length; ++i)
        {
            both   += (double) (x[0][i] * x[2][i]) + (double) (x[1][i] * x[3][i]);
            before += (double) (x[0][i] * x[0][i]) + (double) (x[1][i] * x[1][i]);
            after  += (double) (x[2][i] * x[2][i]) + (double) (x[3][i] * x[3][i]);
        }
    }

    const double level = std::sqrt (before * after);
    lastSeam = { &asset, piece.end, piece.offset, piece.nextOffset, level > 0 ? (float) std::clamp (both / level, 0.0, 1.0) : 1.0f };
    return lastSeam.likeness;
}

bool TapeReader::read (const Course& course, const PcmAsset& asset, Frame start, int frames, const ChannelPointers& out) noexcept
{
    bool isComplete = true;

    for (int done = 0; done < frames;)
    {
        const Frame tape = start + done;
        auto piece = course.pieceAt (tape);
        piece.fadeFrames = std::min (piece.fadeFrames, longestFade);
        // The last piece never ends, and what is before the track has a negative place: the difference might not fit.
        const int wanted = frames - done;
        const int count = piece.end - wanted > tape ? wanted : (int) std::max<Frame> (1, piece.end - tape);

        for (int stem = 0; stem < asset.stems(); ++stem)
        {
            float* const left = out[(std::size_t) stem * 2] + done;
            float* const right = out[(std::size_t) stem * 2 + 1] + done;
            isComplete &= asset.read (stem, tape + piece.offset, { left, (std::size_t) count }, { right, (std::size_t) count });
        }

        const Frame fadeStart = piece.end - piece.fadeFrames;

        if (piece.jumps() && piece.fadeFrames > 0 && tape + count > fadeStart)
        {
            const float likeness = likenessAt (asset, piece);
            const auto skipped = (int) std::max<Frame> (0, fadeStart - tape);
            const auto fading = (std::size_t) (count - skipped);
            const auto position = (float) (tape + skipped - fadeStart);
            const auto newLeft = std::span (scratch[0]).first (fading), newRight = std::span (scratch[1]).first (fading);

            for (int stem = 0; stem < asset.stems(); ++stem)
            {
                float* const left = out[(std::size_t) stem * 2] + done + skipped;
                float* const right = out[(std::size_t) stem * 2 + 1] + done + skipped;
                isComplete &= asset.read (stem, tape + skipped + piece.nextOffset, newLeft, newRight);

                for (std::size_t i = 0; i < fading; ++i)
                {
                    const float in = (position + (float) i + 0.5f) / (float) piece.fadeFrames, away = 1.0f - in;
                    const float level = 1.0f / std::sqrt (in * in + away * away + 2.0f * likeness * in * away);
                    left[i] = level * (away * left[i] + in * newLeft[i]);
                    right[i] = level * (away * right[i] + in * newRight[i]);
                }
            }
        }

        done += count;
    }

    return isComplete;
}
}
