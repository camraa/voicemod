// Camra Voice - effets audio (48 kHz, mono float)
#pragma once
#include <cmath>
#include <cstdint>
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
    X(volumeDb, 0)         \
    /* personnage */       \
    X(formantOn, 0)        \
    X(formant, 0)          \
    X(whisper, 0)          \
    X(autotune, 0)         \
    X(tuneKey, 0)          \
    X(tuneScale, 0)        \
    X(harmony, 0)          \
    X(harmonyType, 0)      \
    X(vibrato, 0)          \
    X(vibRate, 5.5f)       \
    /* modulation */       \
    X(chorus, 0)           \
    X(flanger, 0)          \
    X(phaser, 0)           \
    X(modRate, 0.5f)       \
    X(tremolo, 0)          \
    X(tremRate, 6)         \
    /* appareil */         \
    X(vocoder, 0)          \
    X(vocoderHz, 110)      \
    X(bassDb, 0)           \
    X(midDb, 0)            \
    X(trebleDb, 0)         \
    X(comp, 0)             \
    /* ambiance */         \
    X(ambience, 0)         \
    X(ambienceDb, -24)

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
    // Filtres de l'égaliseur (formules classiques « Audio EQ Cookbook »)
    void norm(float B0, float B1, float B2, float A0, float A1, float A2) {
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    void setBand(float f, float q) {             // passe-bande, gain 1 au centre
        f = std::min(std::max(f, 10.f), FS * 0.45f);
        float w = 2 * PI_F * f / FS, c = cosf(w), al = sinf(w) / (2 * q);
        norm(al, 0, -al, 1 + al, -2 * c, 1 - al);
    }
    void setPeak(float f, float q, float db) {
        float A = powf(10.f, db / 40.f), w = 2 * PI_F * f / FS, c = cosf(w), al = sinf(w) / (2 * q);
        norm(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void setShelf(bool high, float f, float db) {
        float A = powf(10.f, db / 40.f), w = 2 * PI_F * f / FS, c = cosf(w), s = sinf(w);
        float al = s / 2 * sqrtf(2.f), sq = 2 * sqrtf(A) * al;
        if (high) norm(A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                       (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
        else      norm(A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                       (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
    }
    void clear() { z1 = z2 = 0; }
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
    // timbre : envRatio > 0 garde l'enveloppe du spectre (formants), décalée de ce facteur ; 0 = comme avant
    float envRatio = 0; bool whisper = false; uint32_t rng = 12345;
    float env[N / 2 + 1];
    void Envelope() {                            // moyenne glissante du spectre sur ±6 cases (~±280 Hz)
        const int W = 6;
        double run = 0; int lo = 0, hi = -1;
        for (int k = 0; k <= N / 2; k++) {
            int a = std::max(0, k - W), b = std::min(N / 2, k + W);
            while (hi < b) run += aMag[++hi];
            while (lo < a) run -= aMag[lo++];
            env[k] = (float)(run / (b - a + 1)) + 1e-9f;
        }
    }
    float EnvAt(float k) const {
        if (k < 0) return env[0];
        if (k >= N / 2) return 0.f;
        int i = (int)k; float t = k - i;
        return env[i] + (env[i + 1] - env[i]) * t;
    }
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
        const bool shaped = envRatio > 0 || whisper;
        if (shaped) Envelope();
        for (int k = 0; k <= N / 2; k++) {
            int j = (int)(k * ratio + 0.5f);
            if (j <= N / 2) { sMag[j] += envRatio > 0 ? aMag[k] / env[k] : aMag[k]; sFrq[j] = aFrq[k] * ratio; }
        }
        if (shaped) {
            // Timbre (formants) : l'enveloppe du spectre est remise en place, décalée de envRatio.
            // Chuchotement : on ne garde que l'enveloppe (plus de notes), avec des phases au hasard.
            for (int k = 0; k <= N / 2; k++) {
                float e = EnvAt(envRatio > 0 ? k / envRatio : (float)k);
                if (whisper) sMag[k] = e * 0.9f;
                else if (envRatio > 0) sMag[k] *= e;
            }
        }
        for (int k = 0; k <= N / 2; k++) {
            if (whisper) { rng = rng * 1664525u + 1013904223u; sumPh[k] = (rng >> 8) * (2 * PI_F / 16777216.f); }
            else {
                sumPh[k] += 2 * PI_F * (sFrq[k] - k) / OS + k * expct;
                sumPh[k] = fmodf(sumPh[k], 2 * PI_F);
            }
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

// Détection de la note chantée (pour l'autotune) : méthode YIN, sur le son ramené à 12 kHz.
// Une mesure toutes les ~10 ms ; f0 = 0 quand ce n'est pas une voix tenue (souffle, consonne, silence).
struct PitchTracker {
    static const int W = 512, D = 4;            // fenêtre de 43 ms à 12 kHz
    Biquad aa; float buf[W] = {}; int pos = 0, dec = 0, hop = 0;
    float f0 = 0; bool fresh = false;
    PitchTracker() { aa.set(false, 2500); }
    void push(float x) {
        float y = aa.run(x);
        if (++dec < D) return;
        dec = 0; buf[pos] = y; pos = (pos + 1) % W;
        if (++hop >= 128) { hop = 0; analyze(); }
    }
    void analyze() {
        static const int T = W / 2;
        float x[W], d[T], energy = 0;
        for (int i = 0; i < W; i++) { x[i] = buf[(pos + i) % W]; energy += x[i] * x[i]; }
        fresh = true;
        if (energy / W < 1e-6f) { f0 = 0; return; }     // silence
        d[0] = 1; float run = 0; int best = -1;
        for (int tau = 1; tau < T; tau++) {
            float s = 0;
            for (int j = 0; j < T; j++) { float v = x[j] - x[j + tau]; s += v * v; }
            run += s;
            d[tau] = run > 0 ? s * tau / run : 1;          // différence normalisée cumulée
        }
        const int minTau = 12000 / 1000;                    // 1000 Hz maxi
        for (int tau = minTau; tau < T - 1; tau++)
            if (d[tau] < 0.15f) { while (tau + 1 < T - 1 && d[tau + 1] < d[tau]) tau++; best = tau; break; }
        if (best < 0) { f0 = 0; return; }
        float a = d[best - 1], b = d[best], c = d[best + 1], den = a - 2 * b + c;
        float t = best + (fabsf(den) > 1e-9f ? 0.5f * (a - c) / den : 0.f);
        f0 = 12000.f / t;
        if (f0 < 60 || f0 > 1000) f0 = 0;
    }
};

// Note de la gamme la plus proche (en demi-tons MIDI). scale : 0 chromatique, 1 majeure, 2 mineure.
static inline float NearestNote(float m, int key, int scale) {
    static const bool maj[12] = { 1,0,1,0,1,1,0,1,0,1,0,1 }, min_[12] = { 1,0,1,1,0,1,0,1,1,0,1,0 };
    float best = roundf(m), bd = 99;
    for (int n = (int)floorf(m) - 2; n <= (int)ceilf(m) + 2; n++) {
        int deg = ((n - key) % 12 + 12) % 12;
        bool ok = scale == 1 ? maj[deg] : scale == 2 ? min_[deg] : true;
        if (ok && fabsf(n - m) < bd) { bd = fabsf(n - m); best = (float)n; }
    }
    return best;
}

// Vocodeur à 16 bandes : la voix (modulateur) sculpte un son de synthé (porteuse en dents de scie).
struct Vocoder {
    static const int B = 16;
    Biquad mod[B], car[B]; float env[B] = {};
    double ph = 0; uint32_t rng = 777; float inEnv = 0, outEnv = 0, gain = 1;
    Vocoder() {
        for (int b = 0; b < B; b++) {
            float f = 120.f * powf(7000.f / 120.f, b / (float)(B - 1));
            mod[b].setBand(f, 5.f); car[b].setBand(f, 5.f);
        }
    }
    float run(float x, float hz) {
        ph += hz / FS; if (ph >= 1) ph -= 1;
        rng = rng * 1664525u + 1013904223u;
        float noise = (rng >> 8) * (2.f / 16777216.f) - 1.f;
        float carrier = (float)(2 * ph - 1) + 0.12f * noise;   // un peu de souffle pour les « s » et les « ch »
        float y = 0;
        for (int b = 0; b < B; b++) {
            float m = fabsf(mod[b].run(x));
            env[b] += (m - env[b]) * (m > env[b] ? 0.02f : 0.002f);
            y += car[b].run(carrier) * env[b];
        }
        // niveau de sortie ramené à celui de la voix (gain automatique lent)
        float ax = fabsf(x), ay = fabsf(y);
        inEnv += (ax - inEnv) * 0.001f; outEnv += (ay - outEnv) * 0.001f;
        float g = std::min(inEnv / (outEnv + 1e-4f), 20.f);
        gain += (g - gain) * 0.0005f;           // lissé : pas de pic au démarrage
        return y * gain;
    }
};

// Ligne à retard lue à une position variable (chorus, flanger, vibrato)
struct ModDelay {
    static const int L = 4096;                  // 85 ms
    float b[L] = {}; int w = 0;
    void write(float x) { b[w] = x; w = (w + 1) & (L - 1); }
    float read(float samples) const {           // samples : retard en échantillons (1..L-2), interpolé
        samples = std::min(std::max(samples, 1.f), (float)(L - 2));
        float r = (float)w - samples; if (r < 0) r += L;
        int i = (int)r; float t = r - i;
        return b[i] + (b[(i + 1) & (L - 1)] - b[i]) * t;
    }
};

// Ambiances de fond fabriquées par le programme (aucun fichier son : libres de droits)
// 1 vent, 2 pluie, 3 grésillement radio, 4 vaisseau spatial, 5 bulles sous l'eau
struct Ambience {
    uint32_t rng = 4242; Biquad f1, f2; double t = 0;
    float drop = 0, dropAmp = 0, chirpPh = 0, chirpHz = 0, chirpEnv = 0, crackle = 0;
    int type = -1;
    float noise() { rng = rng * 1664525u + 1013904223u; return (rng >> 8) * (2.f / 16777216.f) - 1.f; }
    float chance(float perSec) { return (rng >> 8) * (1.f / 16777216.f) < perSec / FS ? 1.f : 0.f; }
    float run(int ty) {
        if (ty != type) {                       // nouveau type : filtres adaptés
            type = ty; f1.clear(); f2.clear();
            if (ty == 2) { f1.set(false, 5000); f2.set(true, 300); }
            if (ty == 3) { f1.set(true, 1500); f2.set(false, 7000); }
            if (ty == 4) { f1.set(false, 180); }
        }
        t += 1.0 / FS;
        float n = noise(), y = 0;
        switch (ty) {
        case 1: {   // vent : souffle filtré dont la hauteur et la force varient lentement
            float c = 380 + 260 * sinf((float)(t * 0.21)) + 120 * sinf((float)(t * 0.53));
            if ((int)(t * FS) % 64 == 0) f1.setBand(c, 1.2f);
            float gust = 0.55f + 0.45f * sinf((float)(t * 0.13)) * sinf((float)(t * 0.31));
            y = f1.run(n) * gust * 2.2f;
            break;
        }
        case 2: {   // pluie : bruit doux + gouttes au hasard
            y = f2.run(f1.run(n)) * 0.18f;
            if (chance(90)) { dropAmp = 0.25f + 0.5f * fabsf(noise()); drop = 1; }
            drop *= 0.9965f;
            y += noise() * drop * dropAmp * 0.6f;
            break;
        }
        case 3: {   // grésillement radio : souffle aigu + craquements
            y = f2.run(f1.run(n)) * 0.22f;
            if (chance(25)) crackle = 0.6f + 0.4f * fabsf(noise());
            crackle *= 0.97f;
            y += n * crackle;
            break;
        }
        case 4: {   // vaisseau spatial : ronronnement grave qui pulse doucement
            float tt = (float)t;
            y = 0.30f * sinf(2 * PI_F * 55.f * tt) + 0.18f * sinf(2 * PI_F * 110.4f * tt) + 0.08f * sinf(2 * PI_F * 165.9f * tt);
            y = y * (0.8f + 0.2f * sinf(2 * PI_F * 0.4f * tt)) + f1.run(n) * 0.9f;
            break;
        }
        case 5: {   // bulles : petits sifflements montants au hasard
            if (chirpEnv < 0.01f && chance(7)) { chirpHz = 300 + 500 * fabsf(noise()); chirpEnv = 1; }
            if (chirpEnv > 0.0001f) {
                chirpHz *= 1.00004f; chirpPh += chirpHz / FS; if (chirpPh >= 1) chirpPh -= 1;
                y = sinf(2 * PI_F * chirpPh) * chirpEnv * 0.5f;
                chirpEnv *= 0.9993f;
            }
            y += n * 0.01f;
            break;
        }
        default: break;
        }
        return y;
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
    // personnage : autotune, harmonies (2 voix en plus), vibrato
    PitchTracker tracker; float tuneCorr = 0, tuneTarget = 0;
    PitchShifter harm[2]; bool harmRun = false; int harmWarm = 0; float harmMix = 0;
    ModDelay vibDelay; double vibPh = 0;
    // modulation
    ModDelay chorusDelay, flangerDelay; double modPh = 0, tremPh = 0;
    float apZ[6] = {}, phaserFb = 0;
    // appareil
    Vocoder vocoder;
    Biquad bass, mid, treble; float bassSet = 0, midSet = 0, trebleSet = 0;
    float compEnv = 0;
    // ambiance (seulement sur la voix, pas sur la musique diffusée)
    Ambience amb; bool allowAmbience = true;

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
        //    + autotune (corrige la note vers la gamme), timbre (formants), chuchotement, harmonies
        const bool tuneOn = p.autotune > 0.001f, harmOn = p.harmony > 0.001f;
        const bool pOn = fabsf(p.pitch) > 0.01f || p.formantOn > 0.5f || p.whisper > 0.5f || tuneOn || harmOn;
        if (tuneOn) {
            tracker.push(x);
            if (tracker.fresh) {
                tracker.fresh = false;
                if (tracker.f0 > 0) {
                    float m = 69.f + 12.f * log2f(tracker.f0 / 440.f) + p.pitch;
                    tuneTarget = NearestNote(m, (int)p.tuneKey, (int)p.tuneScale) - m;
                }
            }
            // 100 % = correction immédiate (effet robotique) ; moins = glisse plus doucement vers la note
            float ms = 5.f + (1.f - std::min(p.autotune, 1.f)) * 150.f;
            tuneCorr += (tuneTarget - tuneCorr) / (ms * 48.f);
        } else { tuneCorr = 0; tuneTarget = 0; }
        if (pOn) pitchRatio = powf(2.f, (p.pitch + tuneCorr) / 12.f);
        pitch.envRatio = p.formantOn > 0.5f ? powf(2.f, p.formant / 12.f) : 0.f;
        pitch.whisper = p.whisper > 0.5f;
        if (pOn && !pitchRun) { pitch.reset(); pitchRun = true; pitchWarm = PitchShifter::N; }
        if (harmOn && !harmRun) { for (auto& h : harm) h.reset(); harmRun = true; harmWarm = PitchShifter::N; }
        float harmOut = 0;
        if (harmRun) {
            // accord majeur, accord mineur, octaves (grave + aigu), quinte + octave grave
            static const float iv[4][2] = { { 4, 7 }, { 3, 7 }, { -12, 12 }, { 7, -12 } };
            int t = std::min(std::max((int)p.harmonyType, 0), 3);
            for (int k = 0; k < 2; k++) {
                harm[k].envRatio = pitch.envRatio > 0 ? pitch.envRatio : 1.f;   // garde le timbre : pas d'effet « hélium »
                harmOut += harm[k].run(x, pitchRatio * powf(2.f, iv[t][k] / 12.f));
            }
            if (harmWarm > 0) harmWarm--;
            else harmMix = harmOn ? std::min(1.f, harmMix + 1.f / 960) : std::max(0.f, harmMix - 1.f / 960);
            harmOut *= harmMix * std::min(p.harmony, 1.f) * 0.7f;
            if (!harmOn && harmMix <= 0) { harmRun = false; harmWarm = 0; }
        }
        if (pitchRun) {
            float wet = pitch.run(x, pitchRatio) + harmOut;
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
        // 3b. vocodeur : la voix pilote un son de synthé à la note choisie
        if (p.vocoder > 0.001f) {
            float v = vocoder.run(x, std::min(std::max(p.vocoderHz, 30.f), 1000.f));
            float m = std::min(p.vocoder, 1.f);
            x = x * (1 - m) + v * m;
        }
        // 4. filtres
        if (p.hpHz > 1) { if (hpSet != p.hpHz) { hp.set(true, p.hpHz); hpSet = p.hpHz; } x = hp.run(x); }
        if (p.lpHz > 1) { if (lpSet != p.lpHz) { lp.set(false, p.lpHz); lpSet = p.lpHz; } x = lp.run(x); }
        // 4b. égaliseur : graves (200 Hz), médiums (1 kHz), aigus (4 kHz)
        if (fabsf(p.bassDb) > 0.05f)   { if (bassSet != p.bassDb)     { bass.setShelf(false, 200, p.bassDb); bassSet = p.bassDb; }       x = bass.run(x); }
        if (fabsf(p.midDb) > 0.05f)    { if (midSet != p.midDb)       { mid.setPeak(1000, 0.9f, p.midDb); midSet = p.midDb; }           x = mid.run(x); }
        if (fabsf(p.trebleDb) > 0.05f) { if (trebleSet != p.trebleDb) { treble.setShelf(true, 4000, p.trebleDb); trebleSet = p.trebleDb; } x = treble.run(x); }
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
        // 6b. vibrato : la hauteur ondule (retard qui varie)
        if (p.vibrato > 0.001f) {
            vibDelay.write(x);
            vibPh += std::max(p.vibRate, 0.1f) / FS; if (vibPh >= 1) vibPh -= 1;
            float depth = std::min(p.vibrato, 1.f) * 0.0025f * FS;            // jusqu'à 2,5 ms d'écart
            x = vibDelay.read(depth + 2 + depth * sinf(2 * PI_F * (float)vibPh));
        }
        // 6c. modulation : chorus (voix doublée), flanger (souffle d'avion), phaser (tourbillon)
        if (p.chorus > 0.001f || p.flanger > 0.001f || p.phaser > 0.001f) {
            modPh += std::max(p.modRate, 0.02f) / FS; if (modPh >= 1) modPh -= 1;
        }
        if (p.chorus > 0.001f) {
            chorusDelay.write(x);
            float s1 = sinf(2 * PI_F * (float)modPh), s2 = sinf(2 * PI_F * (float)modPh + 2.1f);
            float wet = 0.5f * (chorusDelay.read((0.020f + 0.006f * s1) * FS) + chorusDelay.read((0.028f + 0.007f * s2) * FS));
            float m = std::min(p.chorus, 1.f);
            x = x * (1 - 0.4f * m) + wet * 0.8f * m;
        }
        if (p.flanger > 0.001f) {
            float d = (0.0012f + 0.0040f * (0.5f + 0.5f * sinf(2 * PI_F * (float)modPh))) * FS;
            float wet = flangerDelay.read(d);
            flangerDelay.write(x + wet * 0.65f);
            float m = std::min(p.flanger, 1.f);
            x = x * (1 - 0.35f * m) + wet * 0.6f * m;
        }
        if (p.phaser > 0.001f) {
            float fc = 250.f * powf(10.f, 0.9f * (0.5f + 0.5f * sinf(2 * PI_F * (float)modPh + 1.f)));   // 250 Hz à 2 kHz
            float tn = tanf(PI_F * fc / FS), a = (tn - 1) / (tn + 1);
            float y = x + phaserFb * 0.5f;
            for (float& z : apZ) { float o = a * y + z; z = y - a * o; y = o; }
            phaserFb = y;
            float m = std::min(p.phaser, 1.f);
            x = x * (1 - 0.5f * m) + y * 0.5f * m * 1.4f;
        }
        // 6d. tremolo : le volume pulse
        if (p.tremolo > 0.001f) {
            tremPh += std::max(p.tremRate, 0.1f) / FS; if (tremPh >= 1) tremPh -= 1;
            x *= 1.f - std::min(p.tremolo, 1.f) * (0.5f + 0.5f * sinf(2 * PI_F * (float)tremPh));
        }
        // 6e. compresseur : voix plus égale et plus présente
        if (p.comp > 0.001f) {
            float c = std::min(p.comp, 1.f), a = fabsf(x);
            compEnv += (a - compEnv) * (a > compEnv ? 0.004f : 0.0002f);
            float lvl = 20.f * log10f(compEnv + 1e-6f), thr = -12.f - 24.f * c, ratio = 1.f + 7.f * c;
            float gr = lvl > thr ? (lvl - thr) * (1.f - 1.f / ratio) : 0.f;
            x *= DbToLin(-gr + (-thr) * (1.f - 1.f / ratio) * 0.5f);
        }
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
        // 8b. ambiance de fond (vent, pluie, radio, vaisseau, bulles), même quand tu ne parles pas
        if (allowAmbience && p.ambience >= 0.5f) x += amb.run((int)(p.ambience + 0.5f)) * DbToLin(p.ambienceDb);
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
    // --- personnages (timbre gardé : pas d'effet « hélium ») ---
    add("Bébé",            [](FxParams& p) { p.pitch = 8; p.formantOn = 1; p.formant = 5; p.hpHz = 180; });
    add("Enfant",          [](FxParams& p) { p.pitch = 5; p.formantOn = 1; p.formant = 3; });
    add("Voix féminine",   [](FxParams& p) { p.pitch = 4; p.formantOn = 1; p.formant = 2; p.trebleDb = 2; });
    add("Voix masculine",  [](FxParams& p) { p.pitch = -4; p.formantOn = 1; p.formant = -2; p.bassDb = 2; });
    add("Colosse",         [](FxParams& p) { p.pitch = -7; p.formantOn = 1; p.formant = -5; p.bassDb = 5; p.comp = 0.5f; p.reverb = 0.3f; p.roomSize = 0.85f; });
    add("Gobelin",         [](FxParams& p) { p.pitch = 3; p.formantOn = 1; p.formant = 6; p.drive = 0.12f; p.midDb = 4; });
    add("Vieillard",       [](FxParams& p) { p.pitch = -1; p.formantOn = 1; p.formant = -1; p.vibrato = 0.2f; p.vibRate = 6.5f; p.tremolo = 0.2f; p.tremRate = 7; p.hpHz = 160; });
    add("Possédé",         [](FxParams& p) { p.pitch = -6; p.harmony = 0.6f; p.harmonyType = 2; p.drive = 0.2f; p.flanger = 0.3f; p.modRate = 0.3f; p.reverb = 0.4f; p.roomSize = 0.9f; });
    add("Fantôme",         [](FxParams& p) { p.whisper = 1; p.formantOn = 1; p.formant = 0; p.flanger = 0.4f; p.modRate = 0.2f; p.reverb = 0.6f; p.roomSize = 0.95f; p.echoMs = 260; p.echoFb = 0.3f; p.echoMix = 0.25f; });
    add("Chuchotement",    [](FxParams& p) { p.whisper = 1; p.formantOn = 1; p.formant = 0; p.volumeDb = 3; });
    // --- musique ---
    add("Chanteur (autotune)", [](FxParams& p) { p.autotune = 1; p.tuneScale = 1; p.comp = 0.4f; p.reverb = 0.15f; });
    add("Chorale",         [](FxParams& p) { p.autotune = 0.8f; p.tuneScale = 1; p.harmony = 0.75f; p.harmonyType = 0; p.chorus = 0.4f; p.reverb = 0.4f; p.roomSize = 0.85f; });
    add("Vocodeur",        [](FxParams& p) { p.vocoder = 1; p.vocoderHz = 110; p.comp = 0.4f; });
    // --- appareils ---
    add("Mégaphone",       [](FxParams& p) { p.hpHz = 600; p.lpHz = 4000; p.midDb = 8; p.drive = 0.45f; p.comp = 0.6f; });
    add("Radio ancienne",  [](FxParams& p) { p.hpHz = 400; p.lpHz = 3000; p.crushBits = 10; p.drive = 0.2f; p.ambience = 3; p.ambienceDb = -30; });
    add("Haut-parleur",    [](FxParams& p) { p.bassDb = 9; p.lpHz = 6000; p.drive = 0.2f; p.comp = 0.5f; });
    add("Astronaute",      [](FxParams& p) { p.hpHz = 300; p.lpHz = 3500; p.crushBits = 11; p.comp = 0.5f; p.ambience = 4; p.ambienceDb = -30; });
    add("Machine",         [](FxParams& p) { p.robotHz = 35; p.phaser = 0.5f; p.modRate = 0.8f; p.crushBits = 8; p.comp = 0.4f; });
    // --- lieux ---
    add("Cathédrale",      [](FxParams& p) { p.reverb = 0.85f; p.roomSize = 1.0f; p.lpHz = 7000; });
    add("Donjon",          [](FxParams& p) { p.reverb = 0.6f; p.roomSize = 0.8f; p.echoMs = 180; p.echoFb = 0.2f; p.echoMix = 0.18f; p.lpHz = 5000; });
    add("Sous l'eau",      [](FxParams& p) { p.lpHz = 700; p.vibrato = 0.35f; p.vibRate = 3; p.chorus = 0.5f; p.modRate = 0.4f; p.ambience = 5; p.ambienceDb = -22; });
    add("Dans la tempête", [](FxParams& p) { p.reverb = 0.2f; p.ambience = 1; p.ambienceDb = -18; });
    add("Sous la pluie",   [](FxParams& p) { p.ambience = 2; p.ambienceDb = -22; });
    // --- effets ---
    add("Avion à réaction", [](FxParams& p) { p.flanger = 0.85f; p.modRate = 0.25f; });
    add("Extraterrestre ondulant", [](FxParams& p) { p.pitch = 3; p.vibrato = 0.6f; p.vibRate = 9; p.phaser = 0.6f; p.modRate = 1.5f; });
    return v;
}
