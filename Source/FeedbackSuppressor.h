#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <vector>

// JUCE에 의존하지 않는 DSP 코어. process()에서는 메모리를 할당하지 않는다.
class FeedbackSuppressor {
public:
    static constexpr int kNotches = 12, kChannels = 2;
    static constexpr float kPi = 3.14159265f;
    struct Settings { float sensitivity = 0.5f, maxDepthDb = 18, q = 30, releaseSec = 20; bool hold = false; };
    struct Notch { float freq = 0, target = 0, depth = 0, idle = 0; };  // freq == 0 : 비어 있음
    static constexpr int kBands = 240;          // 화면용: 40 Hz ~ 16 kHz 로그 간격
    struct View { std::atomic<float> freq{0}, depth{0}, target{0}; };
    std::array<std::atomic<float>, kBands> spectrum{};
    std::array<View, kNotches> view{};
    static float bandFreq(float b) { return 40.0f * std::pow(400.0f, b / (kBands - 1)); }
    void publish() {
        for (int k = 0; k < kNotches; ++k) {
            view[k].freq = notches[k].freq; view[k].depth = notches[k].depth; view[k].target = notches[k].target;
        }
    }
    Settings settings;
    std::array<Notch, kNotches> notches{};

    void prepare(double sampleRate) {
        sr = (float) sampleRate;
        n = sr > 60000 ? 8192 : 4096;
        hop = n / 4;
        ring.assign(n, 0); win.resize(n); spec.resize(n); db.resize(n / 2);
        for (int i = 0; i < n; ++i) win[i] = 0.5f - 0.5f * std::cos(2 * kPi * i / n);
        reset();
    }
    void reset() {
        notches.fill({}); state = {}; cands = {}; coefs = {};
        std::fill(ring.begin(), ring.end(), 0.0f);
        pos = sinceFft = tick = 0;
        for (auto& v : spectrum) v = -100.0f;
        publish();
    }
    void process(float* const* io, int numCh, int numSamples) {
        numCh = std::min(numCh, kChannels);
        if (numCh < 1) return;
        for (int s = 0; s < numSamples; ++s) {
            if (tick == 0) updateFilters();
            tick = (tick + 1) % 32;
            float mono = 0;
            for (int c = 0; c < numCh; ++c) {
                float x = io[c][s];
                for (int k = 0; k < kNotches; ++k) {
                    if (notches[k].freq <= 0) continue;
                    auto& f = coefs[k]; auto& z = state[c][k];
                    float y = f.b0 * x + z[0];
                    z[0] = f.b1 * x - f.a1 * y + z[1];
                    z[1] = f.b2 * x - f.a2 * y;
                    x = y;
                }
                io[c][s] = x;
                mono += x / numCh;
            }
            ring[pos] = mono;                  // 필터를 거친 신호를 분석
            pos = (pos + 1) % n;
            if (++sinceFft >= hop) { sinceFft = 0; analyse(); }
        }
    }
private:
    struct Coef { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct Cand { float freq = 0, first = 0; int hits = 0, miss = 0; };
    std::array<Coef, kNotches> coefs{};
    std::array<std::array<std::array<float, 2>, kNotches>, kChannels> state{};
    std::array<Cand, 16> cands{};
    std::vector<float> ring, win, db;
    std::vector<std::complex<float>> spec;
    float sr = 48000;
    int n = 4096, hop = 1024, pos = 0, sinceFft = 0, tick = 0;

    void updateFilters() {
        for (int k = 0; k < kNotches; ++k) {
            auto& nt = notches[k];
            if (nt.freq <= 0) continue;
            nt.depth += 0.08f * (std::min(nt.target, settings.maxDepthDb) - nt.depth);  // 클릭 방지
            float A = std::pow(10.0f, -nt.depth / 40), w = 2 * kPi * nt.freq / sr;
            float al = std::sin(w) / (2 * settings.q), a0 = 1 + al / A, cw = std::cos(w);
            coefs[k] = { (1 + al * A) / a0, -2 * cw / a0, (1 - al * A) / a0, -2 * cw / a0, (1 - al / A) / a0 };
        }
    }
    void fft() {
        for (int i = 1, j = 0; i < n; ++i) {
            int bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(spec[i], spec[j]);
        }
        for (int len = 2; len <= n; len <<= 1) {
            auto wl = std::polar(1.0f, -2 * kPi / len);
            for (int i = 0; i < n; i += len) {
                std::complex<float> w = 1;
                for (int k = 0; k < len / 2; ++k, w *= wl) {
                    auto u = spec[i + k], v = spec[i + k + len / 2] * w;
                    spec[i + k] = u + v; spec[i + k + len / 2] = u - v;
                }
            }
        }
    }
    float around(int bin) const {
        float m = -200;
        for (int i = std::max(0, bin - 2); i <= std::min(n / 2 - 1, bin + 2); ++i) m = std::max(m, db[i]);
        return m;
    }
    void analyse() {
        const float dt = hop / sr;
        for (auto& nt : notches) {
            if (nt.freq <= 0 || settings.hold) continue;
            nt.idle += dt;
            if (nt.idle > settings.releaseSec) {
                nt.target -= 1.5f * dt;                 // 천천히 해제
                if (nt.target <= 0) nt = {};
            }
        }
        for (int i = 0; i < n; ++i) spec[i] = ring[(pos + i) % n] * win[i];
        fft();
        float power = 0;
        for (int i = 0; i < n / 2; ++i) {
            float m = std::abs(spec[i]) * 4 / n;        // 0 dB = 풀스케일 사인
            power += m * m;
            db[i] = 20 * std::log10(m + 1e-9f);
        }
        const float avg = 10 * std::log10(power / (n / 2) + 1e-18f);
        const float s = settings.sensitivity;
        const int need = (int) std::lround(16 - 11 * s);
        for (int b = 0; b < kBands; ++b) {
            int a = std::min(n / 2 - 1, (int) (bandFreq(b - 0.5f) * n / sr));
            int z = std::min(n / 2 - 1, (int) (bandFreq(b + 0.5f) * n / sr));
            float m = db[a];
            for (int i = a + 1; i <= z; ++i) m = std::max(m, db[i]);
            spectrum[b] = m;
        }
        std::array<bool, 16> seen{};
        const int lo = std::max(8, (int) (80 * n / sr)), hi = std::min(n / 2 - 9, (int) (12000 * n / sr));
        for (int i = lo; i < hi; ++i) {
            const float p = db[i];
            if (p < -55 || p <= db[i - 1] || p < db[i + 1]) continue;
            if (p - avg < 24 - 10 * s) continue;                          // 평균 대비 돌출
            if (p - std::max(db[i - 6], db[i + 6]) < 18) continue;        // 좁은 피크
            const float harm = 18 - 10 * s;                               // 배음이 있으면 악기/목소리
            if (p - around(2 * i) < harm || (3 * i < n / 2 && p - around(3 * i) < harm)) continue;
            if (around(i / 2) > p - harm || around(i / 3) > p - harm || around(i / 4) > p - harm) continue;
            const float d = 0.5f * (db[i - 1] - db[i + 1]) / (db[i - 1] - 2 * p + db[i + 1]);
            const float f = (i + d) * sr / n;
            int slot = -1;
            for (int c = 0; c < 16; ++c)
                if (cands[c].hits > 0 && std::abs(f - cands[c].freq) < cands[c].freq * 0.015f) { slot = c; break; }
            if (slot < 0)
                for (int c = 0; c < 16; ++c)
                    if (cands[c].hits == 0) { slot = c; cands[c] = { f, p, 0, 0 }; break; }
            if (slot < 0) continue;
            auto& c = cands[slot];
            seen[slot] = true; c.freq = f; c.miss = 0; ++c.hits;
            if (c.hits >= need) {
                if (p >= c.first - 3) suppress(f);       // 줄어드는 음은 제외
                c = {};
            }
        }
        for (int c = 0; c < 16; ++c)
            if (!seen[c] && cands[c].hits > 0 && ++cands[c].miss > 1) cands[c] = {};
        publish();
    }
    void suppress(float f) {
        for (auto& nt : notches)
            if (nt.freq > 0 && std::abs(f - nt.freq) < nt.freq * 0.03f) {
                nt.target = std::min(nt.target + 6, settings.maxDepthDb); nt.idle = 0; return;
            }
        int best = -1;
        for (int k = 0; k < kNotches; ++k)
            if (notches[k].freq <= 0) { best = k; break; }
        if (best < 0) {
            if (settings.hold) return;                   // 고정 중에는 기존 필터를 빼앗지 않음
            best = 0;
            for (int k = 1; k < kNotches; ++k) if (notches[k].idle > notches[best].idle) best = k;
        }
        notches[best] = { f, std::min(9.0f, settings.maxDepthDb), 0, 0 };
        for (auto& ch : state) ch[best] = {};
    }
};
