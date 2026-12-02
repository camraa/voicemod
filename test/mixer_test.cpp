#define CV_TEST
#include "../src/main.cpp"
#include <cstdio>
static int fails = 0;
static void check(const char* w, bool ok) { printf("%s %s\n", ok ? "[OK]  " : "[FAIL]", w); if (!ok) fails++; }
static float Rms(const std::vector<float>& v) { double s = 0; for (float x : v) s += x * x; return (float)sqrt(s / v.size()); }
static void FeedMic(float amp, size_t n) { std::vector<float> m(n); for (size_t i = 0; i < n; i++) m[i] = amp * sinf(2 * PI_F * 200 * i / FS); g_micRing.push(m.data(), n); }
static void FeedMusic(float amp, size_t n) { std::vector<float> m(n * 2); for (size_t i = 0; i < n; i++) m[2 * i] = m[2 * i + 1] = amp * sinf(2 * PI_F * 440 * i / FS); g_musicRing.push(m.data(), n * 2); }
static std::vector<float> Run(Mixer& mx, VConfig& c, std::vector<float>* mon = nullptr) {
    std::vector<float> o(960 * 2), m(960 * 2);
    mx.process(960, c, o.data(), m.data());
    if (mon) *mon = m;
    return o;
}
static void WriteWav(const char* path, float hz, float secs) {
    FILE* f = fopen(path, "wb"); int n = (int)(44100 * secs), data = n * 2;
    int hdr[] = { 0x46464952, 36 + data, 0x45564157, 0x20746d66, 16, 0x00010001, 44100, 88200, 0x00100002, 0x61746164, data };
    fwrite(hdr, 4, 11, f);
    for (int i = 0; i < n; i++) { short s = (short)(16000 * sin(2 * 3.14159265358979 * hz * i / 44100)); fwrite(&s, 2, 1, f); }
    fclose(f);
}
int main() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool mf = MfInit();
    VConfig c; ResetPresets(c); Mixer mx;
    // 1) voix normale = micro intact
    g_preset = 0; g_voiceOn = true; c.presets[0].fx.gate = 0;
    FeedMic(0.3f, 960); auto o = Run(mx, c);
    check("voix Normal : le micro passe", fabsf(Rms(o) - 0.212f) < 0.02f);
    // 2) micro coupé
    g_mute = true; FeedMic(0.3f, 960); o = Run(mx, c); g_mute = false;
    check("micro coupé : silence", Rms(o) < 1e-6f);
    // 3) musique off : ignorée ; on : présente
    FeedMusic(0.2f, 960); o = Run(mx, c);
    check("musique désactivée : rien n'est envoyé", Rms(o) < 1e-6f);
    g_musicOn = true; FeedMusic(0.2f, 960); o = Run(mx, c);
    check("musique activée : le son du programme part dans le micro", fabsf(Rms(o) - 0.141f) < 0.02f);
    // 4) mode saturé : un son faible devient énorme
    c.musicSat = true; FeedMusic(0.02f, 960); o = Run(mx, c);
    float pk = 0; for (float x : o) pk = std::max(pk, fabsf(x));
    check("musique en mode saturé : niveau maximal, sans dépasser", Rms(o) > 0.85f && pk <= 1.0f);
    c.musicSat = false;
    // 5) couper le micro pendant la diffusion
    c.musicMuteMic = true; FeedMic(0.3f, 960); o = Run(mx, c);
    check("« couper mon micro pendant la diffusion »", Rms(o) < 1e-6f);
    c.musicMuteMic = false; g_musicOn = false;
    // 6) BLAST
    g_blast = true; FeedMic(0.01f, 960); o = Run(mx, c); g_blast = false;
    check("BLAST : une voix faible part à fond", Rms(o) > 0.9f);
    // 7) retour casque : m'entendre
    std::vector<float> mon;
    g_hear = false; FeedMic(0.3f, 960); Run(mx, c, &mon);
    check("retour casque coupé par défaut", Rms(mon) < 1e-6f);
    g_hear = true; FeedMic(0.3f, 960); Run(mx, c, &mon); g_hear = false;
    check("« m'entendre » : ma voix dans le casque", Rms(mon) > 0.15f);
    // 8) voix grave appliquée
    g_preset = 1; c.presets[1].fx.gate = 0;
    for (int k = 0; k < 10; k++) { FeedMic(0.3f, 960); o = Run(mx, c); }
    check("voix « Grave » active : le son est transformé", Rms(o) > 0.05f);
    g_preset = 0;
    // 9) soundboard (décodage Media Foundation)
    WriteWav("test_son.wav", 660, 1.0f);
    char full[MAX_PATH]; GetFullPathNameA("test_son.wav", MAX_PATH, full, nullptr);
    if (!mf) printf("[SKIP] Media Foundation absent sur cette machine : tests de la soundboard ignorés\n");
    else {
        PlaySound_(full, 0);
        auto sd = GetSound(full);
        for (int k = 0; k < 300 && sd->state.load() == 0; k++) Sleep(10);
        printf("   décodage : état %d, %zu échantillons (attendu ~96000)\n", sd->state.load(), sd->pcm.size());
        check("son décodé et rééchantillonné en 48 kHz stéréo", sd->state.load() == 1 && sd->pcm.size() > 90000 && sd->pcm.size() < 100000);
        o = Run(mx, c, &mon);
        check("son joué dans la vocale et dans le casque", Rms(o) > 0.2f && Rms(mon) > 0.2f);
        StopSounds(); o = Run(mx, c);
        check("« tout arrêter » coupe les sons", Rms(o) < 1e-6f);
        // aperçu (« Écouter ») : casque seulement, rien dans la vocale, même si « entendre les sons » est coupé
        c.soundsMonitor = false;
        PlaySound_(full, 0, true); o = Run(mx, c, &mon);
        check("aperçu : dans le casque, rien dans la vocale", Rms(o) < 1e-6f && Rms(mon) > 0.2f);
        StopSounds(); Run(mx, c, &mon); c.soundsMonitor = true;
        // un son retiré de la liste est libéré de la mémoire ; un son gardé reste
        std::vector<Sound> keep = { { "x", full, 0, 0 } };
        PruneSounds(keep);
        check("son encore dans la liste : gardé en mémoire", CachedSoundCount() == 1);
        PruneSounds(std::vector<Sound>{});
        check("son retiré de la liste : mémoire libérée", CachedSoundCount() == 0);
    }
    { std::string missing = std::string(full) + ".absent";
      auto sd = GetSound(missing); for (int k = 0; k < 300 && sd->state.load() == 0; k++) Sleep(10);
      check("fichier introuvable : erreur affichée (pas de blocage)", sd->state.load() == 2 && !sd->err.empty()); }
    PruneSounds(std::vector<Sound>{});
    // 9 bis) raccourcis : touche seule, combinaison, la combinaison la plus précise gagne
    {
        VConfig k = c; k.presets[3].hotkey = 'G'; k.presets[4].hotkey = 'G' | HK_CTRL; k.hkBlast = 'B' | HK_SHIFT;
        bool prev[256] = {}, cur[256] = {};
        cur['G'] = true; HotkeyStep(cur, prev, k);
        check("raccourci G : voix 3", g_preset.load() == 3);
        cur['G'] = false; HotkeyStep(cur, prev, k);
        cur[VK_LCONTROL] = true; HotkeyStep(cur, prev, k); memcpy(prev, cur, sizeof prev);
        cur['G'] = true; HotkeyStep(cur, prev, k);
        check("raccourci Ctrl + G : voix 4 (et pas la voix 3 de G seul)", g_preset.load() == 4);
        memset(cur, 0, sizeof cur); memset(prev, 0, sizeof prev);
        cur[VK_LSHIFT] = true; cur['G'] = true; HotkeyStep(cur, prev, k);
        check("G avec Maj enfoncé (course en jeu) : marche quand même", g_preset.load() == 3);
        memset(cur, 0, sizeof cur); memset(prev, 0, sizeof prev);
        cur['B'] = true; HotkeyStep(cur, prev, k);
        check("BLAST Maj + B : B seul ne déclenche rien", !g_blast.load());
        cur[VK_RSHIFT] = true; HotkeyStep(cur, prev, k);
        check("BLAST Maj + B : actif tant que c'est maintenu", g_blast.load());
        memset(cur, 0, sizeof cur); HotkeyStep(cur, prev, k);
        check("BLAST relâché : arrêté", !g_blast.load());
        check("clic gauche seul refusé comme raccourci", CleanHk(VK_LBUTTON) == 0 && CleanHk(VK_LBUTTON | HK_CTRL) == (VK_LBUTTON | HK_CTRL));
        g_preset = 0;
    }
    // 9 ter) export / import des voix
    {
        wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
        std::wstring vf = std::wstring(tmp) + L"camra_voix_test.cfvoix";
        VConfig src; ResetPresets(src);
        src.presets[1].hotkey = 'G'; src.presets[1].fx.pitch = -6.5f; src.presets[1].fx.echoMs = 123;
        Preset mine; mine.name = "Ma voix spéciale"; mine.fx.robotHz = 77; mine.hotkey = VK_F6; src.presets.push_back(mine);
        check("export des voix : fichier écrit", SavePresetsFile(vf, src.presets));
        VConfig dst; ResetPresets(dst);
        size_t before = dst.presets.size();
        int n = ImportPresetsFile(dst, vf);
        bool namesOk = dst.presets.size() == before + src.presets.size() && dst.presets[before + 1].name == "Grave (2)" && dst.presets.back().name == "Ma voix spéciale";
        bool fxOk = dst.presets[before + 1].fx == src.presets[1].fx && dst.presets.back().fx == mine.fx;
        bool noHk = std::all_of(dst.presets.begin() + before, dst.presets.end(), [](const Preset& p) { return p.hotkey == 0; });
        check("import des voix : ajoutées, réglages identiques", n == (int)src.presets.size() && namesOk && fxOk);
        check("import des voix : noms en double renommés, raccourcis retirés", namesOk && noHk);
        check("import des voix : fichier introuvable refusé", ImportPresetsFile(dst, vf + L".absent") == -1);
        DeleteFileW(vf.c_str());
    }
    // 10) sauvegarde
    VConfig s = c; s.presets[2].hotkey = 'G' | HK_CTRL | HK_ALT; s.presets[2].fx.pitch = -7.5f; s.musicExe = "chrome.exe"; s.hkBlast = VK_XBUTTON2;
    s.sounds.push_back({ "Sirène", full, -3, VK_F5 }); s.monId = "none"; s.voicesVer = 2;   // nouvelles voix déjà proposées
    SaveConfig(s); VConfig r; LoadConfig(r);
    r.musicOn = s.musicOn; r.micMuted = s.micMuted;
    check("sauvegarde puis rechargement identiques", r == s);
    printf("\n%s (%d échec(s))\n", fails ? "ÉCHEC" : "TOUT EST OK", fails);
    g_quit = true; MfShutdown();
    return fails;
}
