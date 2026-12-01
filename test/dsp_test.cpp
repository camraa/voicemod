#include "../src/dsp.h"
#include <cstdio>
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
    // Toutes les voix : stables, pas de NaN, pas d'explosion
    for (auto& d : DefaultPresets()) {
        FxChain c; bool ok = true; float pk = 0; FxParams p = d.fx; p.gate = 0;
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
