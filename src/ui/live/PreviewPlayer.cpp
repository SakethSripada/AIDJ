#include "PreviewPlayer.h"
#include <algorithm>

namespace spritz::ui
{
namespace
{
constexpr int blockSize = 64;
}

void PreviewPlayer::prepare (double rate, int maxFrames)
{
    const juce::SpinLock::ScopedLockType hold (lock);
    deviceRate = rate;
    converter.prepare (engineRate, rate, (int) (maxFrames * engineRate / rate) + 2 * blockSize + 8);
    for (auto& channel : out) channel.assign ((std::size_t) maxFrames, 0.0f);
}

void PreviewPlayer::play (AssetRef asset, double fromSeconds, double rate, float gain)
{
    collect();
    if (asset == nullptr) return stop();
    auto next = std::make_unique<Voice>();
    next->at = std::clamp ((Frame) (fromSeconds * rate), (Frame) 0, asset->frames());
    next->asset = std::move (asset);
    next->gain = gain;
    heardFrames = (double) next->at;

    std::unique_ptr<Voice> old;
    {
        const juce::SpinLock::ScopedLockType hold (lock);
        if (rate != engineRate)
        {
            engineRate = rate;
            if (deviceRate > 0) converter.prepare (engineRate, deviceRate, (int) (out[0].size() * engineRate / deviceRate) + 2 * blockSize + 8);
        }
        converter.reset();
        old = std::exchange (current, std::move (next));
        level = 0;
    }
    shouldPlay = true;
}

void PreviewPlayer::collect()
{
    std::unique_ptr<Voice> old;
    const juce::SpinLock::ScopedLockType hold (lock);
    old = std::move (retired);
}

void PreviewPlayer::fill (Voice& voice, int outputFrames) noexcept
{
    std::array<float, blockSize> left, right, stemLeft, stemRight;
    while (converter.missingFor (outputFrames) > 0)
    {
        left.fill (0.0f);
        right.fill (0.0f);
        for (int s = 0; s < voice.asset->stems(); ++s)
        {
            voice.asset->read (s, voice.at, stemLeft, stemRight);
            for (std::size_t i = 0; i < blockSize; ++i) { left[i] += stemLeft[i]; right[i] += stemRight[i]; }
        }
        converter.put (left.data(), right.data(), blockSize);
        voice.at += blockSize;
    }
}

void PreviewPlayer::addTo (float* left, float* right, int frames) noexcept
{
    const juce::SpinLock::ScopedTryLockType hold (lock);
    if (! hold.isLocked() || current == nullptr) return;
    if (current->at >= current->asset->frames()) shouldPlay = false;

    const float target = shouldPlay.load() ? 1.0f : 0.0f, step = (float) (1.0 / (0.01 * std::max (8000.0, deviceRate)));
    const float gain = current->gain * volume.load();
    for (int done = 0; done < frames && (level > 0.0f || target > 0.0f);)
    {
        const int part = std::min ((int) out[0].size(), frames - done);
        if (part == 0) return;
        fill (*current, part);
        converter.take (out[0].data(), out[1].data(), part);
        for (int i = 0; i < part; ++i)
        {
            level = std::clamp (level + (target > level ? step : -step), 0.0f, 1.0f);
            if (left != nullptr) left[done + i] += out[0][(std::size_t) i] * gain * level;
            if (right != nullptr) right[done + i] += out[1][(std::size_t) i] * gain * level;
        }
        done += part;
    }
    heardFrames = (double) current->at;

    if (level <= 0.0f && target <= 0.0f && retired == nullptr) retired = std::move (current);
}
}
