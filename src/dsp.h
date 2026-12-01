// Camra Voice - effets audio (48 kHz, mono float)
#pragma once
#include <cmath>
#include <cstring>
#include <vector>
#include <algorithm>
#include "rnnoise.h"

static const float FS = 48000.0f;
static const float PI_F = 3.14159265358979f;

static inline float DbToLin(float db) { return powf(10.0f, db / 20.0f); }
static inline float Clamp1(float x) { return x > 1.f ? 1.f : (x < -1.f ? -1.f : x); }

// Liste des paramètres d'un effet (tous en float, pour la sauvegarde générique)
#define FX_FIELDS(X)       \
    X(denoise, 0)          \
    X(gate, 1)             \
    X(gateDb, -50)         \
    X(pitch, 0)            \
    X(robotHz, 0)          \
    X(drive, 0)            \
    X(crushBits, 0)        \
    X(crushDown, 1)        \
    X(hpHz, 0)             \
    X(lpHz, 0)             \
    X(echoMs, 0)           \
    X(echoFb, 0.35f)       \
    X(echoMix, 0.35f)      \
    X(reverb, 0)           \
    X(roomSize, 0.7f)      \
    X(volumeDb, 0)

struct FxParams {
#define X(n, d) float n = d;
    FX_FIELDS(X)
#undef X
    bool operator==(const FxParams& o) const { return memcmp(this, &o, sizeof *this) == 0; }
};

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set(bool high, float f, float q = 0.707f) {
        f = std::min(std::max(f, 10.f), FS * 0.45f);
        float w = 2 * PI_F * f / FS, c = cosf(w), al = sinf(w) / (2 * q), a0 = 1 + al;
        if (high) { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = (1 + c) / 2; }
        else      { b0 = (1 - c) / 2; b1 = 1 - c;    b2 = (1 - c) / 2; }
        a1 = -2 * c; a2 = 1 - al;
        b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;
    }
    float run(float x) { float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};

// FFT complexe en place (radix 2)
static void Fft(float* re, float* im, int n, bool inverse) {
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
    }
    for (int len = 2; len <= n; len <<= 1) {
        float ang = 2 * PI_F / len * (inverse ? 1 : -1);
        float wr = cosf(ang), wi = sinf(ang);
        for (int i = 0; i < n; i += len) {
            float cr = 1, ci = 0;
            for (int k = 0; k < len / 2; k++) {
                int a = i + k, b = a + len / 2;
                float tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
                re[b] = re[a] - tr; im[b] = im[a] - ti;
                re[a] += tr; im[a] += ti;
                float ncr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = ncr;
            }
        }
    }
}

// Changement de hauteur par vocodeur de phase (fenêtre 1024, recouvrement x4 : ~21 ms de latence)
struct PitchShifter {
    static const int N = 1024, OS = 4, H = N / OS;
    float ring[N] = {}, win[N], outAcc[N] = {}, outQ[H] = {};
    float lastPh[N / 2 + 1] = {}, sumPh[N / 2 + 1] = {}, aMag[N / 2 + 1], aFrq[N / 2 + 1], sMag[N / 2 + 1], sFrq[N / 2 + 1];
    float re[N], im[N];
    int wp = 0, cnt = 0, qp = 0;
    PitchShifter() { for (int i = 0; i < N; i++) win[i] = 0.5f - 0.5f * cosf(2 * PI_F * i / N); }
    void reset() {
        memset(ring, 0, sizeof ring); memset(outAcc, 0, sizeof outAcc); memset(outQ, 0, sizeof outQ);
        memset(lastPh, 0, sizeof lastPh); memset(sumPh, 0, sizeof sumPh);
        wp = cnt = qp = 0;
    }
    float run(float x, float ratio) {
        ring[wp] = x; wp = (wp + 1) % N;
        float y = outQ[qp++];
        if (++cnt == H) { cnt = 0; qp = 0; frame(ratio); }
        return y;
    }
    void frame(float ratio) {
        const float expct = 2 * PI_F * H / N;
        for (int i = 0; i < N; i++) { re[i] = ring[(wp + i) % N] * win[i]; im[i] = 0; }
        Fft(re, im, N, false);
        for (int k = 0; k <= N / 2; k++) {
            float mag = sqrtf(re[k] * re[k] + im[k] * im[k]), ph = atan2f(im[k], re[k]);
            float d = ph - lastPh[k] - k * expct; lastPh[k] = ph;
            d -= 2 * PI_F * floorf(d / (2 * PI_F) + 0.5f);
            aMag[k] = mag; aFrq[k] = k + d * OS / (2 * PI_F);
            sMag[k] = 0; sFrq[k] = 0;
        }
        for (int k = 0; k <= N / 2; k++) {
            int j = (int)(k * ratio + 0.5f);
            if (j <= N / 2) { sMag[j] += aMag[k]; sFrq[j] = aFrq[k] * ratio; }
        }
        for (int k = 0; k <= N / 2; k++) {
            sumPh[k] += 2 * PI_F * (sFrq[k] - k) / OS + k * expct;
            sumPh[k] = fmodf(sumPh[k], 2 * PI_F);
            re[k] = sMag[k] * cosf(sumPh[k]); im[k] = sMag[k] * sinf(sumPh[k]);
        }
        im[0] = 0; im[N / 2] = 0;
        for (int k = 1; k < N / 2; k++) { re[N - k] = re[k]; im[N - k] = -im[k]; }
        Fft(re, im, N, true);
        const float g = 1.0f / N / 1.5f; // normalisation IFFT + fenêtres de Hann² recouvrées x4
        for (int i = 0; i < N; i++) outAcc[i] += re[i] * win[i] * g;
        for (int i = 0; i < H; i++) outQ[i] = outAcc[i];
        memmove(outAcc, outAcc + H, (N - H) * sizeof(float));
        memset(outAcc + N - H, 0, H * sizeof(float));
    }
};

// Réduction de bruit par réseau de neurones : RNNoise (Xiph.Org / Mozilla, licence BSD), version figée.
// Trames de 10 ms (480 échantillons à 48 kHz) : 10 ms de retard. Ventilateur, souffle, grondement, clavier...
struct NoiseSuppressor {
    static const int N = 480;
    DenoiseState* st = nullptr;
    float in[N] = {}, out[N] = {};
    int pos = 0;
    NoiseSuppressor() = default;
    NoiseSuppressor(const NoiseSuppressor&) = delete;
    NoiseSuppressor& operator=(const NoiseSuppressor&) = delete;
    ~NoiseSuppressor() { if (st) rnnoise_destroy(st); }
    void reset() {
        if (st) rnnoise_destroy(st);
        st = rnnoise_create(nullptr);
        memset(in, 0, sizeof in); memset(out, 0, sizeof out); pos = 0;
    }
    float run(float x) {
        in[pos] = x * 32768.f;                   // RNNoise travaille à l'échelle 16 bits
        float y = out[pos] * (1.f / 32768.f);
        if (++pos == N) { pos = 0; if (st) rnnoise_process_frame(st, out, in); }
        return y;
    }
};

struct Comb {
    std::vector<float> b; size_t i = 0; float store = 0;
    float run(float x, float fb, float damp) {
        float o = b[i];
        store = o * (1 - damp) + store * damp;
        b[i] = x + store * fb;
        if (++i >= b.size()) i = 0;
        return o;
    }
};
struct Allpass {
    std::vector<float> b; size_t i = 0;
    float run(float x) {
        float bo = b[i], o = -x + bo;
        b[i] = x + bo * 0.5f;
        if (++i >= b.size()) i = 0;
        return o;
    }
};

// Chaîne d'effets complète (un état par flux)
struct FxChain {
    // porte de bruit
    float env = 0, gateGain = 0;
    NoiseSuppressor denoise;
    bool denoiseRun = false; int denoiseWarm = 0; float denoiseMix = 0;
    PitchShifter pitch;
    bool pitchRun = false; int pitchWarm = 0; float pitchMix = 0, pitchRatio = 1;
    double ringPhase = 0;
    Biquad hp, lp; float hpSet = -1, lpSet = -1;
    float holdVal = 0; int holdCnt = 0;
    std::vector<float> echo = std::vector<float>(48000 * 2 + 16, 0.f); size_t echoW = 0;
    Comb combs[4]; Allpass aps[2];

    FxChain() {
        const int cs[4] = { 1116, 1188, 1277, 1356 }, as[2] = { 556, 441 };
        for (int k = 0; k < 4; k++) combs[k].b.assign((size_t)(cs[k] * 48.0 / 44.1), 0.f);
        for (int k = 0; k < 2; k++) aps[k].b.assign((size_t)(as[k] * 48.0 / 44.1), 0.f);
    }

    float run(float x, const FxParams& p) {
        // 0. réduction de bruit (RNNoise), avec fondu à l'activation / la coupure comme la hauteur
        const bool dOn = p.denoise > 0.5f;
        if (dOn && !denoiseRun) { denoise.reset(); denoiseRun = true; denoiseWarm = NoiseSuppressor::N; }
        if (denoiseRun) {
            float wet = denoise.run(x);
            if (denoiseWarm > 0) denoiseWarm--;
            else denoiseMix = dOn ? std::min(1.f, denoiseMix + 1.f / 960) : std::max(0.f, denoiseMix - 1.f / 960);
            x += (wet - x) * denoiseMix;
            if (!dOn && denoiseMix <= 0) { denoiseRun = false; denoiseWarm = 0; }
        }
        // 1. porte de bruit
        if (p.gate > 0.5f) {
            float a = fabsf(x);
            env = a > env ? a : env * 0.9995f;
            float target = env > DbToLin(p.gateDb) ? 1.f : 0.f;
            gateGain += (target - gateGain) * (target > gateGain ? 0.01f : 0.0006f);
            x *= gateGain;
        }
        // 2. hauteur. Fondu de 20 ms quand on l'active / la coupe (le vocodeur a ~21 ms de retard sur
        //    le son direct : basculer d'un coup ferait un clic). À l'activation, on attend que le
        //    vocodeur soit rempli avant le fondu.
        const bool pOn = fabsf(p.pitch) > 0.01f;
        if (pOn) pitchRatio = powf(2.f, p.pitch / 12.f);
        if (pOn && !pitchRun) { pitch.reset(); pitchRun = true; pitchWarm = PitchShifter::N; }
        if (pitchRun) {
            float wet = pitch.run(x, pitchRatio);
            if (pitchWarm > 0) pitchWarm--;
            else pitchMix = pOn ? std::min(1.f, pitchMix + 1.f / 960) : std::max(0.f, pitchMix - 1.f / 960);
            x += (wet - x) * pitchMix;
            if (!pOn && pitchMix <= 0) { pitchRun = false; pitchWarm = 0; }
        }
        // 3. robot (modulation en anneau)
        if (p.robotHz > 0.5f) {
            ringPhase += p.robotHz / FS; if (ringPhase >= 1) ringPhase -= 1;
            x *= sinf(2 * PI_F * (float)ringPhase) * 1.4f;
        }
        // 4. filtres
        if (p.hpHz > 1) { if (hpSet != p.hpHz) { hp.set(true, p.hpHz); hpSet = p.hpHz; } x = hp.run(x); }
        if (p.lpHz > 1) { if (lpSet != p.lpHz) { lp.set(false, p.lpHz); lpSet = p.lpHz; } x = lp.run(x); }
        // 5. saturation
        if (p.drive > 0.001f) {
            x = tanhf(x * DbToLin(p.drive * 48.f));
            if (p.drive > 0.85f) x = x > 0 ? std::min(x * 1.5f, 1.f) : std::max(x * 1.5f, -1.f);
        }
        // 6. bitcrusher
        if (p.crushDown > 1.5f) {
            if (holdCnt <= 0) { holdVal = x; holdCnt = (int)p.crushDown; }
            holdCnt--; x = holdVal;
        }
        if (p.crushBits >= 1.f) { float lv = powf(2.f, p.crushBits - 1); x = roundf(x * lv) / lv; }
        // 7. écho
        if (p.echoMs > 1) {
            size_t d = (size_t)(p.echoMs * 48.f); if (d >= echo.size()) d = echo.size() - 1;
            size_t r = (echoW + echo.size() - d) % echo.size();
            float e = echo[r];
            echo[echoW] = x + e * std::min(p.echoFb, 0.95f);
            echoW = (echoW + 1) % echo.size();
            x = x + e * p.echoMix;
        }
        // 8. réverbération
        if (p.reverb > 0.001f) {
            float in = x * 0.05f, o = 0, fb = 0.7f + p.roomSize * 0.28f;
            for (auto& c : combs) o += c.run(in, fb, 0.2f);
            for (auto& a : aps) o = a.run(o);
            x = x * (1 - p.reverb * 0.5f) + o * p.reverb;
        }
        // 9. volume
        return x * DbToLin(p.volumeDb);
    }
};

// Préréglages par défaut
struct PresetDef { const char* name; FxParams fx; };
static std::vector<PresetDef> DefaultPresets() {
    std::vector<PresetDef> v;
    auto add = [&](const char* n, auto f) { FxParams p; f(p); v.push_back({ n, p }); };
    add("Normal",          [](FxParams&) {});
    add("Grave",           [](FxParams& p) { p.pitch = -5; });
    add("Géant",           [](FxParams& p) { p.pitch = -10; p.reverb = 0.35f; p.roomSize = 0.9f; p.volumeDb = 3; });
    add("Démon",           [](FxParams& p) { p.pitch = -8; p.drive = 0.25f; p.reverb = 0.3f; p.volumeDb = -2; });
    add("Aigu",            [](FxParams& p) { p.pitch = 5; });
    add("Hélium",          [](FxParams& p) { p.pitch = 10; p.hpHz = 150; });
    add("Robot",           [](FxParams& p) { p.robotHz = 70; p.crushBits = 10; p.volumeDb = 2; });
    add("Alien",           [](FxParams& p) { p.pitch = 4; p.robotHz = 380; p.echoMs = 90; p.echoFb = 0.3f; p.echoMix = 0.25f; });
    add("Talkie-walkie",   [](FxParams& p) { p.hpHz = 450; p.lpHz = 2600; p.drive = 0.35f; p.crushBits = 9; });
    add("Téléphone",       [](FxParams& p) { p.hpHz = 300; p.lpHz = 3400; p.crushBits = 8; p.crushDown = 3; });
    add("Cave",            [](FxParams& p) { p.reverb = 0.7f; p.roomSize = 0.95f; p.echoMs = 220; p.echoFb = 0.25f; p.echoMix = 0.2f; });
    add("Écho",            [](FxParams& p) { p.echoMs = 320; p.echoFb = 0.45f; p.echoMix = 0.45f; });
    add("Saturé (énervant)", [](FxParams& p) { p.drive = 1.0f; p.crushBits = 6; p.crushDown = 2; p.volumeDb = 6; p.gateDb = -45; });
    return v;
}
