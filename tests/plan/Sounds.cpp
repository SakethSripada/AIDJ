#include "Sounds.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>

namespace spritz::plan::test
{
namespace
{
constexpr double rate = 44100;
constexpr Frame fiveMinutes = 44100 * 300;

class Clicks : public PcmAsset
{
public:
    explicit Clicks (BeatGrid g) : grid (std::move (g)) {}
    Frame frames() const override           { return fiveMinutes; }
    int stems() const override              { return 1; }

    bool read (int, Frame start, std::span<float> l, std::span<float> r) const noexcept override
    {
        for (std::size_t i = 0; i < l.size(); ++i)
        {
            const double seconds = (double) (start + (Frame) i) / rate, beat = std::floor (grid.beatAt (seconds) + 1.0e-6);
            const double since = seconds - grid.secondsAt (beat);
            l[i] = r[i] = since >= 0 && since < 0.01 ? (float) (0.5 * std::exp (-since * 500) * std::cos (since * 9000)) : 0.0f;
        }
        return true;
    }

private:
    BeatGrid grid;
};

class Sine : public PcmAsset
{
public:
    Sine (int period, int s) : wave ((std::size_t) period), count (s)
    {
        for (int i = 0; i < period; ++i) wave[(std::size_t) i] = 0.3f / (float) count * (float) std::sin (2 * std::numbers::pi * i / period);
    }

    Frame frames() const override           { return fiveMinutes; }
    int stems() const override              { return count; }

    bool read (int, Frame start, std::span<float> l, std::span<float> r) const noexcept override
    {
        const auto period = (Frame) wave.size();
        auto at = (std::size_t) (((start % period) + period) % period);

        for (std::size_t i = 0; i < l.size(); ++i)
        {
            l[i] = r[i] = wave[at];
            if (++at == wave.size()) at = 0;
        }
        return true;
    }

private:
    std::vector<float> wave;
    int count;
};

class Band : public PcmAsset
{
public:
    Band (const BeatGrid& grid, int period) : drums (grid), bass (period, 1), melody (period / 2, 1), voice (period / 3, 1) {}
    Frame frames() const override           { return fiveMinutes; }
    int stems() const override              { return numStems; }

    bool read (int stem, Frame start, std::span<float> l, std::span<float> r) const noexcept override
    {
        const PcmAsset* parts[] = { &drums, &bass, &melody, &voice };
        return parts[stem]->read (0, start, l, r);
    }

private:
    Clicks drums;
    Sine bass, melody, voice;
};
}

AssetRef clicks (const BeatGrid& grid)                  { return std::make_shared<const Clicks> (grid); }
AssetRef note (int stems)                               { return std::make_shared<const Sine> (notePeriod, stems); }
AssetRef band (const BeatGrid& grid, int period)        { return std::make_shared<const Band> (grid, period); }

CompileOptions playing (std::function<AssetRef (const Track&)> make, const TrackSource& tracks, std::initializer_list<TrackId> ids)
{
    std::map<TrackId, AssetRef> sounds;
    for (const auto id : ids) sounds[id] = make (*tracks.find (id));

    CompileOptions o;
    o.asset = [sounds] (TrackId id) { return sounds.at (id); };
    return o;
}

engine::RenderResult rendered (const Compiled& c, Frame from, Frame to)
{
    engine::RenderRequest request;
    request.plan = c.plan;
    request.from = std::max<Frame> (0, from);
    request.to = to;
    request.withDecks = true;
    request.preRollSeconds = 1;
    return engine::render (request);
}

double clickNear (const std::vector<float>& x, Frame at)
{
    double energy = 0, moment = 0;
    for (Frame i = std::max<Frame> (0, at - 1500); i < std::min<Frame> ((Frame) x.size(), at + 1500); ++i)
    {
        const double e = (double) x[(std::size_t) i] * x[(std::size_t) i];
        energy += e;
        moment += e * (double) i;
    }
    return energy > 0.01 ? moment / energy : -1;
}

double levelOf (const std::vector<float>& x, Frame from, Frame length)
{
    double sum = 0;
    for (Frame i = from; i < from + length; ++i) sum += (double) x[(std::size_t) i] * x[(std::size_t) i];
    return std::sqrt (sum / (double) length);
}
}
