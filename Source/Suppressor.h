// Dynamic resonance suppressor. Plain C++, no framework.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

struct Settings {
    float depth = 0.3f;        // 0..1
    float sharpness = 0.4f;    // 0..1, higher = narrower cuts
    float threshold = 6.0f;    // dB above the local average before cutting
    float attackMs = 10.0f;
    float releaseMs = 120.0f;
    float lowHz = 100.0f;
    float highHz = 16000.0f;
    float maxCutDb = 4.0f;     // never cut more than this
    float ear = 0.7f;          // 0..1, focus on where hearing is most sensitive
    float mix = 1.0f;          // 0..1
    float outputDb = 0.0f;
    bool delta = false;        // listen to what is being removed
};

class Suppressor {
public:
    Settings settings;

    void prepare(double rate, int channels) {
        sampleRate = rate;
        size = rate <= 50000 ? 2048 : rate <= 100000 ? 4096 : 8192;
        hop = size / 4;
        const int bins = size / 2 + 1;
        const double twoPi = 6.283185307179586;

        window.resize(size);
        for (int i = 0; i < size; ++i)
            window[i] = (float) std::sqrt(0.5 - 0.5 * std::cos(twoPi * i / size));
        twiddle.resize(size / 2);
        for (int i = 0; i < size / 2; ++i)
            twiddle[i] = std::polar(1.0f, (float) (-twoPi * i / size));

        ch.assign(channels, Channel());
        for (auto& c : ch) {
            c.in.assign(size, 0.0f);
            c.out.assign(size, 0.0f);
            c.spec.assign(size, {});
        }
        power.assign(bins, 0.0f);
        level.assign(bins, 0.0f);
        sum.assign(bins + 1, 0.0);
        cut.assign(bins, 0.0f);
        pos = count = 0;
    }

    int latency() const { return size; }
    int fftSize() const { return size; }
    // Current gain reduction per bin, in dB (positive = cut).
    const std::vector<float>& reduction() const { return cut; }

    // Processes in place. data[channel][sample]
    void process(float* const* data, int numSamples) {
        const float mix = settings.mix;
        const float gain = std::pow(10.0f, settings.outputDb / 20.0f);
        for (int n = 0; n < numSamples; ++n) {
            for (size_t c = 0; c < ch.size(); ++c) {
                auto& s = ch[c];
                const float dry = s.in[pos];       // delayed by exactly `size`
                s.in[pos] = data[c][n];
                const float wet = s.out[pos];
                s.out[pos] = 0.0f;
                float y = dry + mix * (wet - dry);
                if (settings.delta) y = dry - y;
                data[c][n] = y * gain;
            }
            pos = (pos + 1) % size;
            if (++count == hop) { count = 0; frame(); }
        }
    }

private:
    struct Channel {
        std::vector<float> in, out;
        std::vector<std::complex<float>> spec;
    };

    void fft(std::vector<std::complex<float>>& a, bool inverse) {
        for (int i = 1, j = 0; i < size; ++i) {
            int bit = size >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(a[i], a[j]);
        }
        for (int len = 2; len <= size; len <<= 1) {
            const int step = size / len;
            for (int i = 0; i < size; i += len)
                for (int k = 0; k < len / 2; ++k) {
                    auto w = twiddle[k * step];
                    if (inverse) w = std::conj(w);
                    const auto u = a[i + k], v = a[i + k + len / 2] * w;
                    a[i + k] = u + v;
                    a[i + k + len / 2] = u - v;
                }
        }
    }

    void frame() {
        const int bins = size / 2 + 1;
        std::fill(power.begin(), power.end(), 0.0f);
        for (auto& s : ch) {
            for (int i = 0; i < size; ++i)
                s.spec[i] = s.in[(pos + i) % size] * window[i];
            fft(s.spec, false);
            // stereo linked: the louder channel drives both, so the image stays put
            for (int k = 0; k < bins; ++k)
                power[k] = std::max(power[k], std::norm(s.spec[k]));
        }

        for (int k = 0; k < bins; ++k) {
            level[k] = 10.0f * std::log10(power[k] + 1.0e-9f);
            sum[k + 1] = sum[k] + level[k];
        }

        // half-width of the neighbourhood average, in octaves
        const float octaves = 1.0f - 0.85f * settings.sharpness;
        const float ratio = std::pow(2.0f, octaves * 0.5f);
        const float binHz = (float) sampleRate / size;
        const float frameMs = 1000.0f * hop / (float) sampleRate;
        const float att = std::exp(-frameMs / std::max(0.1f, settings.attackMs));
        const float rel = std::exp(-frameMs / std::max(0.1f, settings.releaseMs));

        for (int k = 0; k < bins; ++k) {
            const int lo = std::max(0, std::min((int) (k / ratio), k - 4));
            const int hi = std::min(bins - 1, std::max((int) (k * ratio), k + 4));
            const float average = (float) ((sum[hi + 1] - sum[lo]) / (hi - lo + 1));
            const float hz = k * binHz;
            float target = 0.0f;
            // 1 near 3.5 kHz, falling to 0 three octaves away
            const float away = std::abs(std::log2(std::max(hz, 20.0f) / 3500.0f));
            const float near = std::max(0.0f, 1.0f - away / 3.0f);
            const float weight = 1.0f + settings.ear * (1.5f * near - 0.75f);
            if (hz >= settings.lowHz && hz <= settings.highHz && level[k] > -40.0f) {
                const float excess = level[k] - average - settings.threshold;
                target = std::min(settings.maxCutDb, std::max(0.0f, excess) * settings.depth * 1.5f * weight);
            }
            const float coeff = target > cut[k] ? att : rel;
            cut[k] = target + coeff * (cut[k] - target);
        }

        for (auto& s : ch) {
            for (int k = 0; k < bins; ++k) {
                const float g = std::pow(10.0f, -cut[k] / 20.0f);
                s.spec[k] *= g;
                if (k > 0 && k < size / 2) s.spec[size - k] *= g;
            }
            fft(s.spec, true);
            // sqrt-Hann twice at 75% overlap sums to 2, hence 0.5
            for (int i = 0; i < size; ++i)
                s.out[(pos + i) % size] += s.spec[i].real() * window[i] * (0.5f / size);
        }
    }

    double sampleRate = 44100.0;
    int size = 2048, hop = 512, pos = 0, count = 0;
    std::vector<float> window, power, level, cut;
    std::vector<double> sum;
    std::vector<std::complex<float>> twiddle;
    std::vector<Channel> ch;
};
