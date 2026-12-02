#include "../src/dsp.h"
#include <cstdio>
#include <random>
static int fails = 0;
static void check(const char* w, bool ok) { printf("%s %s\n", ok ? "[OK]  " : "[FAIL]", w); if (!ok) fails++; }
// fréquence dominante par passages à zéro
static float Freq(const std::vector<float>& v, size_t from) {
    float best = 0, bf = 0;
    for (float f = 50; f < 1000; f += 1) {
        double re = 0, im = 0;
        for (size_t i = from; i < v.size(); i++) { double a = 2 * M_PI * f * i / FS; re += v[i] * cos(a); im += v[i] * sin(a); }
        float m = (float)(re * re + im * im);
        if (m > best) { best = m; bf = f; }
    }
    return bf;
}
static std::vector<float> RunSine(FxParams p, float hz, float amp, int secs = 1) {
    FxChain c; std::vector<float> o;
    for (int i = 0; i < 48000 * secs; i++) o.push_back(c.run(amp * sinf(2 * PI_F * hz * i / FS), p));
    return o;
}
static float Rms(const std::vector<float>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; i++) s += v[i] * v[i]; return (float)sqrt(s / (b - a)); }
int main() {
    FxParams n; n.gate = 0;
    auto o = RunSine(n, 220, 0.5f);
    check("Normal : le son passe sans modification", fabsf(Rms(o, 1000, 48000) - 0.3535f) < 0.01f);
    for (float st : { -12.f, -5.f, 5.f, 12.f }) {
        FxParams p; p.gate = 0; p.pitch = st;
        auto v = RunSine(p, 220, 0.5f);
        float want = 220 * powf(2, st / 12), got = Freq(v, 4800);
        char b[96]; snprintf(b, sizeof b, "Hauteur %+.0f demi-tons : %.0f Hz mesurés (attendu %.0f Hz)", st, got, want);
        check(b, fabsf(got - want) / want < 0.04f);
    }
    // Activer / couper la hauteur en direct : pas de clic (saut entre deux échantillons comme un sinus normal)
    for (int dir = 0; dir < 2; dir++) {
        FxChain c; FxParams p; p.gate = 0; float prev = 0, jump = 0;
        for (int i = 0; i < 48000; i++) {
            p.pitch = ((i < 24000) == (dir == 0)) ? 5.f : 0.f;
            float y = c.run(0.5f * sinf(2 * PI_F * 220 * i / FS), p);
            if (i > 23900 && i < 27000) jump = std::max(jump, fabsf(y - prev));
            prev = y;
        }
        char b[96]; snprintf(b, sizeof b, "Hauteur %s : pas de clic (saut max %.3f)", dir ? "activée en direct" : "coupée en direct", jump);
        check(b, jump < 0.03f);
    }
    { FxParams p; p.gate = 1; p.gateDb = -40; auto q = RunSine(p, 220, 0.001f); auto l = RunSine(p, 220, 0.3f);
      check("Suppression du bruit : souffle faible coupé, voix gardée", Rms(q, 24000, 48000) < 0.0001f && Rms(l, 24000, 48000) > 0.15f); }
    { FxParams p; p.gate = 0; p.echoMs = 250; p.echoFb = 0; p.echoMix = 0.5f; FxChain c; std::vector<float> v;
      for (int i = 0; i < 48000; i++) v.push_back(c.run(i == 100 ? 1.f : 0.f, p));
      check("Écho : répétition 250 ms plus tard à mi-volume", fabsf(v[100 + 12000] - 0.5f) < 0.01f); }
    { FxParams p; p.gate = 0; p.drive = 1; auto v = RunSine(p, 220, 0.05f);
      float pk = 0; for (size_t i = 4800; i < v.size(); i++) pk = std::max(pk, fabsf(v[i]));
      check("Saturation à fond : une voix faible devient pleine puissance (sans dépasser)", Rms(v, 4800, 48000) > 0.8f && pk <= 1.0001f); }
    { FxParams p; p.gate = 0; p.lpHz = 1000; auto lo = RunSine(p, 200, 0.5f), hi = RunSine(p, 6000, 0.5f);
      check("Coupe-aigus : 6 kHz atténué, 200 Hz gardé", Rms(hi, 4800, 48000) < 0.05f && Rms(lo, 4800, 48000) > 0.3f); }
    // Réduction de bruit IA (RNNoise) : bruit de ventilateur (rose) + voix synthétique qui parle 1 s sur 2
    {
        FxParams p; p.gate = 0; p.denoise = 1;
        FxChain c; std::mt19937 rng(1); std::normal_distribution<float> nd(0, 1);
        float p0 = 0, p1 = 0;
        double nIn = 0, nOut = 0, vIn = 0, vOut = 0;
        const int delay = 480;                                   // retard de RNNoise (10 ms)
        std::vector<float> in, flag;
        for (int k = 0; k < 48000 * 8; k++) {
            float t = k / 48000.f, v = 0;
            bool talk = fmodf(t, 1.0f) < 0.5f;
            if (talk) for (int h = 1; h < 30; h++) v += sinf(2 * PI_F * (120 + 30 * sinf(t * 3)) * h * t) / h;
            float w = nd(rng); p0 = 0.99f * p0 + 0.1f * w; p1 = 0.9f * p1 + 0.3f * w;
            float x = 0.05f * v + 0.02f * (p0 + p1);
            in.push_back(x); flag.push_back(talk ? 1.f : 0.f);
            float y = c.run(x, p);
            if (k >= 48000 + delay) {                            // après 1 s d'adaptation
                int j = k - delay;
                bool edge = fmodf(j / 48000.f, 0.5f) < 0.05f;    // on ignore les transitions voix / silence
                if (edge) continue;
                if (flag[j] > 0) { vIn += in[j] * in[j]; vOut += y * y; } else { nIn += in[j] * in[j]; nOut += y * y; }
            }
        }
        double nDb = 10 * log10(nOut / nIn), vDb = 10 * log10(vOut / vIn);
        char b[120]; snprintf(b, sizeof b, "Réduction de bruit : ventilateur seul %.1f dB (attendu < -8)", nDb);
        check(b, nDb < -8);
        snprintf(b, sizeof b, "Réduction de bruit : voix gardée %.1f dB (attendu > -6)", vDb);
        check(b, vDb > -6);
    }
    for (int dir = 0; dir < 2; dir++) {                          // activer / couper en direct : pas de clic
        FxChain c; FxParams p; p.gate = 0; float prev = 0, jump = 0;
        for (int i = 0; i < 48000; i++) {
            p.denoise = ((i < 24000) == (dir == 0)) ? 1.f : 0.f;
            float y = c.run(0.3f * sinf(2 * PI_F * 220 * i / FS), p);
            if (i > 23900 && i < 27000) jump = std::max(jump, fabsf(y - prev));
            prev = y;
        }
        char b[96]; snprintf(b, sizeof b, "Réduction de bruit %s : pas de clic (saut max %.3f)", dir ? "activée en direct" : "coupée en direct", jump);
        check(b, jump < 0.05f);
    }

    // ---------- Nouveaux effets ----------
    auto Mag = [](const std::vector<float>& v, size_t from, float f) {
        double re = 0, im = 0;
        for (size_t i = from; i < v.size(); i++) { double a = 2 * M_PI * f * i / FS; re += v[i] * cos(a); im += v[i] * sin(a); }
        return (float)(sqrt(re * re + im * im) / (v.size() - from));
    };
    auto Finite = [](const std::vector<float>& v) { for (float y : v) if (!std::isfinite(y)) return false; return true; };
    { FxParams p; p.gate = 0; p.formantOn = 1; p.formant = 5; auto v = RunSine(p, 220, 0.5f);
      float got = Freq(v, 4800); char b[120]; snprintf(b, sizeof b, "Timbre seul (+5) : la note reste à 220 Hz (%.0f Hz mesurés)", got);
      check(b, fabsf(got - 220) < 6 && Rms(v, 4800, 48000) > 0.1f); }
    { FxParams p; p.gate = 0; p.pitch = 5; p.formantOn = 1; p.formant = 0; auto v = RunSine(p, 220, 0.5f);
      float want = 220 * powf(2, 5 / 12.f), got = Freq(v, 4800);
      char b[120]; snprintf(b, sizeof b, "Hauteur +5 avec timbre gardé : %.0f Hz (attendu %.0f Hz)", got, want);
      check(b, fabsf(got - want) / want < 0.04f); }
    { FxParams p; p.gate = 0; p.autotune = 1; auto v = RunSine(p, 452, 0.4f, 2);
      float got = Freq(v, 48000); char b[120]; snprintf(b, sizeof b, "Autotune : 452 Hz corrigé vers La 440 Hz (%.0f Hz mesurés)", got);
      check(b, fabsf(got - 440) < 6); }
    { FxParams p; p.gate = 0; p.autotune = 1; p.tuneKey = 0; p.tuneScale = 1; auto v = RunSine(p, 285, 0.4f, 2);
      float got = Freq(v, 48000); char b[120]; snprintf(b, sizeof b, "Autotune en Do majeur : 285 Hz vers Ré 293,7 Hz (%.0f Hz mesurés)", got);
      check(b, fabsf(got - 293.7f) < 6); }
    { FxParams p; p.gate = 0; p.harmony = 1; p.harmonyType = 0; auto v = RunSine(p, 220, 0.4f);
      float third = Mag(v, 9600, 220 * powf(2, 4 / 12.f)), fifth = Mag(v, 9600, 220 * powf(2, 7 / 12.f)), off = Mag(v, 9600, 250);
      check("Harmonies (accord majeur) : tierce et quinte présentes", third > 5 * off && fifth > 5 * off && Finite(v)); }
    { FxParams p; p.gate = 0; p.vocoder = 1; p.vocoderHz = 110; FxChain c; std::vector<float> v;
      for (int i = 0; i < 48000 * 2; i++) {
          float t = i / FS, x = 0;
          if (i < 48000) for (int h = 1; h < 12; h++) x += 0.2f * sinf(2 * PI_F * 150 * h * t) / h;
          v.push_back(c.run(x, p));
      }
      float talk = Rms(v, 12000, 48000), after = Rms(v, 48000 + 24000, 96000);
      char b[120]; snprintf(b, sizeof b, "Vocodeur : son pendant la voix (%.3f), silence après (%.4f)", talk, after);
      check(b, Finite(v) && talk > 0.05f && talk < 2 && after < 0.01f); }
    { FxParams p; p.gate = 0; p.bassDb = 12; auto lo = RunSine(p, 80, 0.1f); FxParams q; q.gate = 0; q.trebleDb = 12; auto lo2 = RunSine(q, 80, 0.1f);
      float g1 = Rms(lo, 4800, 48000) / 0.0707f, g2 = Rms(lo2, 4800, 48000) / 0.0707f;
      char b[120]; snprintf(b, sizeof b, "Égaliseur : graves +12 dB = x%.1f à 80 Hz, aigus +12 dB = x%.2f à 80 Hz", g1, g2);
      check(b, g1 > 3.0f && g1 < 4.5f && fabsf(g2 - 1) < 0.15f); }
    { FxParams p; p.gate = 0; p.tremolo = 1; p.tremRate = 4; auto v = RunSine(p, 300, 0.5f);
      float lo = 9, hi = 0; for (int w = 0; w < 40; w++) { float r = Rms(v, 4800 + w * 960, 4800 + (w + 1) * 960); lo = std::min(lo, r); hi = std::max(hi, r); }
      check("Tremolo : le volume pulse", lo < 0.3f * hi); }
    { FxParams p; p.gate = 0; p.comp = 1; auto loud = RunSine(p, 300, 0.5f), soft = RunSine(p, 300, 0.05f);
      float ratio = Rms(loud, 24000, 48000) / Rms(soft, 24000, 48000);
      char b[120]; snprintf(b, sizeof b, "Compresseur : écart fort / faible ramené de x10 à x%.1f", ratio);
      check(b, ratio < 5); }
    for (int k = 0; k < 6; k++) {               // chorus, flanger, phaser, vibrato, chuchotement, autotune lent
        FxParams p; p.gate = 0;
        const char* name[6] = { "Chorus", "Flanger", "Phaser", "Vibrato", "Chuchotement", "Autotune 30 %" };
        if (k == 0) p.chorus = 1; if (k == 1) p.flanger = 1; if (k == 2) p.phaser = 1;
        if (k == 3) p.vibrato = 1; if (k == 4) { p.whisper = 1; p.formantOn = 1; } if (k == 5) p.autotune = 0.3f;
        auto v = RunSine(p, 220, 0.4f, 2); float r = Rms(v, 9600, 96000);
        char b[120]; snprintf(b, sizeof b, "%s : stable (niveau %.2f)", name[k], r);
        check(b, Finite(v) && r > 0.02f && r < 1.2f);
    }
    for (int t = 1; t <= 5; t++) {              // ambiances : un fond même sans voix, à volume raisonnable
        FxParams p; p.gate = 0; p.ambience = (float)t; p.ambienceDb = 0;
        FxChain c; std::vector<float> v; for (int i = 0; i < 48000 * 3; i++) v.push_back(c.run(0.f, p));
        float r = Rms(v, 0, v.size());
        char b[120]; snprintf(b, sizeof b, "Ambiance %d : fond sonore sans voix (niveau %.3f)", t, r);
        check(b, Finite(v) && r > 0.003f && r < 0.6f);
        FxChain m; m.allowAmbience = false; float s = 0; for (int i = 0; i < 4800; i++) s += fabsf(m.run(0.f, p));
        if (t == 1) check("Ambiance absente du flux musique", s == 0);
    }

    // Toutes les voix : stables, pas de NaN, pas d'explosion
    for (auto& d : DefaultPresets()) {
        FxChain c; bool ok = true; float pk = 0; FxParams p = d.fx; p.gate = 0; p.denoise = 1;   // avec la réduction de bruit
        for (int i = 0; i < 48000 * 3; i++) {
            float x = 0.4f * sinf(2 * PI_F * 180 * i / FS) + 0.2f * sinf(2 * PI_F * 1300 * i / FS);
            float y = c.run(x, p);
            if (!std::isfinite(y)) ok = false;
            pk = std::max(pk, fabsf(y));
        }
        char b[96]; snprintf(b, sizeof b, "Voix « %s » stable (crête %.2f)", d.name, pk);
        check(b, ok && pk < 4.f && pk > 0.05f);
    }
    printf("\n%s (%d échec(s))\n", fails ? "ÉCHEC" : "TOUT EST OK", fails);
    return fails;
}
