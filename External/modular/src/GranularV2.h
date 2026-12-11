#pragma once
#include "RackTypes.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace anks {
// Wet-only, causal stereo granular reader. prepare() owns all allocation; reset()
// invalidates history by changing its extent instead of clearing the ring.
class GranularV2 {
    struct Frame { float left = 0, right = 0; };
    struct Grain {
        double read = 0, step = 1, invLength = 1;
        double panL = 1, panR = 1, softness = 1;
        int age = 0, length = 1, window = 0;
    };
    struct Windows {
        static constexpr int size = 1024;
        std::array<std::array<float, size + 1>, 3> table{};
        Windows() {
            for (int i = 0; i <= size; ++i) {
                const double t = double(i) / size;
                table[0][size_t(i)] = float(.5 - .5 * std::cos(6.2831853071795864769 * t));
                table[1][size_t(i)] = float(1 - std::abs(2 * t - 1));
                table[2][size_t(i)] = float(std::min({1., t / .15, (1 - t) / .15}));
            }
        }
        double at(int shape, double phase) const {
            const double x = std::clamp(phase, 0., 1.) * size;
            const int i = std::min(size - 1, int(x));
            const auto& t = table[size_t(shape)];
            return t[size_t(i)] + (t[size_t(i + 1)] - t[size_t(i)]) * (x - i);
        }
        static const Windows& shared() { static const Windows tables; return tables; }
    };
    struct Controls {
        double size = .08, density = 20, position = .3, scatter = .1;
        double width = .6, scan = 1, softness = 1;
    };
    std::vector<Frame> history;
    std::array<Grain, 16> grains{};
    const Windows* windows = nullptr;
    Controls target{}, current{};
    double rate = 48000, controlSlew = .03, step = 1, bpm = 120;
    double untilSpawn = 0, scanDelta = 0, hostPpq = 0;
    uint64_t captured = 0, sinceConfigure = 0;
    size_t write = 0;
    int count = 0, controlCounter = 0, mode = 1, window = 0;
    int fadeLeft = 0, fadeLength = 1;
    bool frozen = false, reverse = false, gate = true, ready = false, hasHost = false;
    uint32_t random = 0x9e3779b9u;
    Stereo lastOutput{}, fadeFrom{};

    static double value(double v, double minimum, double maximum, double fallback) {
        return std::isfinite(v) ? std::clamp(v, minimum, maximum) : fallback;
    }
    double random01() {
        random ^= random << 13; random ^= random >> 17; random ^= random << 5;
        return double(random) / 4294967296.;
    }
    void push(Stereo x) {
        history[write] = {float(value(x.left, -16, 16, 0)), float(value(x.right, -16, 16, 0))};
        if (++write == history.size()) write = 0;
        ++captured;
    }
    Stereo read(double position) const {
        const double oldest = double(captured > history.size() ? captured - history.size() : 0);
        const double latest = double(captured) - 2;
        if (!std::isfinite(position) || position < oldest || position > latest) return {};
        const auto absolute = uint64_t(position);
        const double fraction = position - double(absolute);
        int64_t index = int64_t(write) - int64_t(captured - absolute);
        if (index < 0) index += int64_t(history.size());
        size_t next = size_t(index) + 1;
        if (next == history.size()) next = 0;
        const auto& a = history[size_t(index)];
        const auto& b = history[next];
        return {a.left + (b.left - a.left) * fraction, a.right + (b.right - a.right) * fraction};
    }
    void advanceControls() {
        auto smooth = [&](double& v, double t) { v += controlSlew * (t - v); };
        smooth(current.size, target.size); smooth(current.density, target.density);
        smooth(current.position, target.position); smooth(current.scatter, target.scatter);
        smooth(current.width, target.width); smooth(current.scan, target.scan);
        smooth(current.softness, target.softness);
    }
    double subdivision() const {
        static constexpr double divisions[] = {.25, .5, 1, 2, 3, 4, 6, 8, 12, 16, 24, 32};
        const double maximum = double(grains.size()) / current.size / (bpm / 60);
        const double desired = std::min(current.density / (bpm / 60), maximum);
        double best = divisions[0], distance = 1e9;
        for (double n : divisions) {
            if (n > maximum) continue;
            const double d = std::abs(std::log(desired / n));
            if (d < distance) { distance = d; best = n; }
        }
        return best;
    }
    double interval() {
        const double density = mode == 3 ? subdivision() * bpm / 60 : current.density;
        double samples = rate / std::clamp(density, .125, 128.);
        if (mode == 2) samples *= 1 + (random01() * 2 - 1) * current.scatter * .65;
        // Spread the finite pool over the requested duration: dropping all
        // births while full would bunch grains and create periodic level holes.
        return std::max({1., samples, current.size * rate / double(grains.size())});
    }
    void alignToHost(double ppq) {
        const double phase = ppq * subdivision();
        const double fraction = phase - std::floor(phase);
        untilSpawn = fraction < 1e-8 ? 0 : (1 - fraction) * interval();
    }
    void spawn() {
        if (count == int(grains.size()) || captured < 4) return;
        const double oldest = double(captured > history.size() ? captured - history.size() : 0);
        const double latest = double(captured) - 2;
        const double capacity = double(history.size()) - 2;
        const double velocity = reverse ? -step : step;
        const int requested = std::max(16, int(std::round(current.size * rate)));
        double duration = requested - 1;

        // Bound the *complete* trajectory, including the advancing overwrite
        // boundary. A grain is never wrapped around a tiny captured fragment.
        if (frozen) duration = std::min(duration, (latest - oldest) / step);
        else if (velocity > 1) duration = std::min(duration, (latest - oldest) / (velocity - 1));
        else if (velocity < 0) {
            duration = std::min({duration, latest / step, capacity / (1 + step)});
        } else if (velocity < 1) duration = std::min(duration, capacity / (1 - velocity));
        const int length = 1 + int(std::floor(std::max(0., duration)));
        if (length < 16) { untilSpawn = std::min(untilSpawn, rate * .001); return; }
        duration = length - 1;
        double lower = oldest, upper = latest;
        if (frozen) {
            lower += std::max(0., -velocity * duration);
            upper -= std::max(0., velocity * duration);
        } else {
            lower = std::max({oldest, -velocity * duration,
                double(captured) - double(history.size()) + (1 - velocity) * duration});
            upper += std::min(0., (1 - velocity) * duration);
        }
        if (lower > upper) return;
        const double lookahead = std::max(0., (velocity - (frozen ? 0 : 1)) * duration);
        const double jitter = current.scatter * .25 * rate * (random01() * 2 - 1);
        const double anchor = latest - current.position * rate - scanDelta + jitter - lookahead;
        auto& g = grains[size_t(count++)];
        g.read = std::clamp(anchor, lower, upper); g.step = velocity;
        g.age = 0; g.length = length; g.invLength = 1. / length;
        g.softness = current.softness; g.window = window;
        const double pan = (random01() * 2 - 1) * current.width;
        const double angle = (pan + 1) * .7853981633974483096;
        g.panL = 1.4142135623730951 * std::cos(angle);
        g.panR = 1.4142135623730951 * std::sin(angle);
        // Retry sooner while filling rather than wait a nominal density period.
        if (length < requested) untilSpawn = std::min(untilSpawn, std::max(1., length * .5));
    }
public:
    void prepare(double sampleRate) {
        rate = value(sampleRate, 1000, 384000, 48000);
        history.assign(size_t(std::ceil(rate * 2.1)) + 8, {});
        windows = &Windows::shared();
        controlSlew = 1 - std::exp(-16 / (rate * .01));
        ready = true;
        reset();
    }
    void reset() {
        captured = 0; write = 0; count = 0; controlCounter = 0;
        untilSpawn = 0; scanDelta = 0; sinceConfigure = 0; hasHost = false;
        frozen = false; gate = true; random = 0x9e3779b9u;
        lastOutput = fadeFrom = {}; fadeLeft = 0;
    }
    void setGate(bool held) {
        if (held && !gate && frozen) untilSpawn = std::max(0., untilSpawn);
        gate = held;
    }
    void configure(const RackParameters& p, bool first = false) { configure(p, 120, 0, first); }
    void configure(const RackParameters& p, double tempo, double ppq, bool first = false, bool updateClock = true) {
        const int nextMode = std::clamp(p.grainMode, 1, 3);
        const bool changed = nextMode != mode || p.grainFreeze != frozen;
        if (!first && changed) {
            fadeFrom = lastOutput; fadeLength = std::max(1, int(rate * .005));
            fadeLeft = fadeLength; count = 0; untilSpawn = 0;
        }
        const double oldBpm = bpm;
        const bool validPpq = std::isfinite(ppq);
        const double expected = hostPpq + double(sinceConfigure) * oldBpm / (60 * rate);
        const bool seek = updateClock && hasHost && validPpq && std::abs(ppq - expected) > .002;
        mode = nextMode; frozen = p.grainFreeze; reverse = p.grainReverse;
        window = std::clamp(p.grainWindow, 0, 2); bpm = value(tempo, 20, 400, 120);
        target.size = value(p.grainSize, .005, .5, .08);
        target.density = value(p.density, 1, 128, 20);
        target.position = value(p.position, 0, 1.5, .3);
        target.scatter = value(p.scatter, 0, 1, .1);
        target.width = value(p.grainWidth, 0, 1, .6);
        target.scan = value(p.grainScan, -2, 2, 1);
        target.softness = value(p.grainSoftness, 0, 1, 1);
        step = std::exp2(value(p.pitch, -24, 24, 0) / 12);
        if (first) { current = target; controlCounter = 0; untilSpawn = 0; }
        if (updateClock) {
            if (mode == 3 && validPpq && (first || changed || seek || !hasHost)) alignToHost(ppq);
            hostPpq = validPpq ? ppq : 0; hasHost = validPpq; sinceConfigure = 0;
        }
    }
    Stereo next(Stereo input) {
        if (!ready) return {};
        if (--controlCounter <= 0) { controlCounter = 16; advanceControls(); }
        if (!frozen) push(input);
        ++sinceConfigure;
        const double span = double(std::min<uint64_t>(captured, history.size()));
        // 1 follows live input; 0 holds the source cursor; negative values scan
        // backwards. Freeze keeps the default cursor fixed in captured history.
        scanDelta = std::clamp(scanDelta + (1 - current.scan), -span, span);
        --untilSpawn;
        if (captured >= uint64_t(std::max(16., rate * .002)) && (!frozen || gate) && untilSpawn <= 0) {
            untilSpawn += interval();
            spawn();
        }
        Stereo out;
        double weightSum = 0;
        for (int i = 0; i < count;) {
            auto& g = grains[size_t(i)];
            const double phase = (g.age + .5) * g.invLength;
            const double soft = windows->at(g.window, phase);
            const double hard = std::min({1., phase / .04, (1 - phase) / .04});
            const double weight = hard + g.softness * (soft - hard);
            const Stereo x = read(g.read);
            out.left += x.left * weight * g.panL;
            out.right += x.right * weight * g.panR;
            weightSum += weight;
            g.read += g.step;
            if (++g.age >= g.length) grains[size_t(i)] = grains[size_t(--count)];
            else ++i;
        }
        const double gain = 1 / std::max(1., weightSum);
        out.left *= gain; out.right *= gain;
        if (fadeLeft > 0) {
            const double amount = 1 - double(fadeLeft--) / fadeLength;
            out.left = fadeFrom.left + amount * (out.left - fadeFrom.left);
            out.right = fadeFrom.right + amount * (out.right - fadeFrom.right);
        }
        out.left = std::clamp(out.left, -16., 16.);
        out.right = std::clamp(out.right, -16., 16.);
        lastOutput = out;
        return out;
    }
    int activeGrainCount() const { return count; }
    uint64_t capturedSamples() const { return captured; }
    static constexpr int maximumGrains() { return 16; }
    static double maximumTailSeconds(const RackParameters& p) {
        const double size = value(p.grainSize, .005, .5, .08);
        if (p.grainFreeze) return size + .01;
        if (!std::isfinite(p.grainScan) || std::abs(p.grainScan - 1) > 1e-6) return 2.1 + size + .05;
        const double ratio = std::exp2(value(p.pitch, -24, 24, 0) / 12);
        // Reverse playback falls behind the advancing input by the age of the
        // grain plus its backwards travel. Keep that audio alive after note off.
        const double travel = p.grainReverse ? 1 + ratio : std::max(1., ratio);
        return value(p.position, 0, 1.5, .3) + value(p.scatter, 0, 1, .1) * .25
            + size * travel + .05;
    }
};
}
