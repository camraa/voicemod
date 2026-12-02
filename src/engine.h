// Camra Voice - moteur audio (WASAPI) : micro -> effets -> sortie (VB-Cable) + musique d'un programme + soundboard
#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmsystem.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <tlhelp32.h>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "dsp.h"

// ---------------------------------------------------------------------------
//  GUID / constantes absents des en-têtes MinGW
// ---------------------------------------------------------------------------
static const GUID MY_CLSID_MMDeviceEnumerator = { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } };
static const GUID MY_IID_IMMDeviceEnumerator  = { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
static const GUID MY_IID_IAudioClient         = { 0x1CB9AD4C, 0xDBFA, 0x4C32, { 0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2 } };
static const GUID MY_IID_IAudioCaptureClient  = { 0xC8ADBD64, 0xE71E, 0x48A0, { 0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17 } };
static const GUID MY_IID_IAudioRenderClient   = { 0xF294ACFC, 0x3146, 0x4483, { 0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2 } };
static const GUID MY_IID_ActivateHandler      = { 0x41D949AB, 0x9862, 0x444A, { 0x80, 0xF6, 0xC2, 0x61, 0x33, 0x4D, 0xA5, 0xEB } };
static const GUID MY_IID_IAgileObject         = { 0x94EA2B94, 0xE9CC, 0x49E0, { 0xC0, 0xFF, 0xEE, 0x64, 0xCA, 0x8F, 0x5B, 0x90 } };
static const GUID MY_IID_IMMNotificationClient = { 0x7991EEC9, 0x7E89, 0x4D85, { 0x83, 0x90, 0x6C, 0x70, 0x3C, 0xEC, 0x60, 0xC0 } };
static const GUID MY_MF_ENABLE_AUDIO_PROCESSING = { 0xFB394F3D, 0xCCF1, 0x42EE, { 0xBB, 0xB3, 0xF9, 0xB8, 0x45, 0xD5, 0x68, 0x1D } };
static const PROPERTYKEY MY_PKEY_FriendlyName = { { 0xA45C254E, 0xDF1C, 0x4EFD, { 0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0 } }, 14 };
#ifndef AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
#define AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM 0x80000000
#endif
#ifndef AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY
#define AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY 0x08000000
#endif
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

// Capture audio d'un seul programme (Windows 10 2004+ / Windows 11)
enum MY_ACT_TYPE { MY_ACT_DEFAULT = 0, MY_ACT_PROCESS_LOOPBACK = 1 };
enum MY_LOOPBACK_MODE { MY_INCLUDE_TREE = 0, MY_EXCLUDE_TREE = 1 };
struct MY_ACTIVATION_PARAMS { MY_ACT_TYPE type; DWORD targetPid; MY_LOOPBACK_MODE mode; };
// GetProcAddress typé (passe par void* : pas d'avertissement de conversion de type de fonction)
template <class F> static F Proc(HMODULE m, const char* name) {
    return m ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, name))) : nullptr;
}
typedef HRESULT(WINAPI* PFN_ActivateAsync)(LPCWSTR, REFIID, PROPVARIANT*, IActivateAudioInterfaceCompletionHandler*, IActivateAudioInterfaceAsyncOperation**);

// ---------------------------------------------------------------------------
//  Configuration
// ---------------------------------------------------------------------------
// Raccourci = code de touche (0..255) + modificateurs éventuels (Ctrl / Maj / Alt)
enum { HK_VK = 0xFF, HK_CTRL = 0x100, HK_SHIFT = 0x200, HK_ALT = 0x400, HK_MODS = HK_CTRL | HK_SHIFT | HK_ALT };
static int HkModCount(int hk) { return !!(hk & HK_CTRL) + !!(hk & HK_SHIFT) + !!(hk & HK_ALT); }
static bool IsModVk(int vk) { return vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_LMENU || vk == VK_RMENU; }
static int HkModsHeld(const bool* cur) {
    return (cur[VK_LCONTROL] || cur[VK_RCONTROL] ? HK_CTRL : 0) | (cur[VK_LSHIFT] || cur[VK_RSHIFT] ? HK_SHIFT : 0) | (cur[VK_LMENU] || cur[VK_RMENU] ? HK_ALT : 0);
}
// Valeur lue dans le fichier de réglages : bits inconnus retirés ; le clic gauche seul est refusé (il se déclencherait sans arrêt)
static int CleanHk(int hk) {
    hk &= HK_VK | HK_MODS;
    if (!(hk & HK_VK) || ((hk & HK_VK) == VK_LBUTTON && !(hk & HK_MODS))) return 0;
    return hk;
}

struct Preset {
    std::string name;
    FxParams fx;
    int hotkey = 0;
    bool operator==(const Preset&) const = default;
};
struct Sound {
    std::string name, path;
    float volDb = 0;
    int hotkey = 0;
    bool operator==(const Sound&) const = default;
};
struct VConfig {
    std::string micId, outId, monId;   // vide = automatique ; monId "none" = pas de retour
    bool voiceOn = true, hearMyself = false, micMuted = false;
    int preset = 0;
    std::vector<Preset> presets;
    std::string musicExe = "spotify.exe";
    bool musicOn = false, musicSat = false, musicFx = false, musicMuteMic = false;
    float musicDb = 0;
    std::vector<Sound> sounds;
    float soundsDb = 0;
    bool soundsMonitor = true;
    int hkVoice = 0, hkHear = 0, hkMute = 0, hkMusic = 0, hkBlast = 0, hkStop = 0;
    bool closeToTray = true, trayHintShown = false;
    int voicesVer = 0;                 // 2 = les voix ajoutées en 1.4.0 ont été proposées
    bool operator==(const VConfig&) const = default;
};

static std::mutex g_cfgMx;
static std::shared_ptr<const VConfig> g_cfg = std::make_shared<VConfig>();
static std::atomic<int> g_cfgVer{ 0 };
static std::shared_ptr<const VConfig> GetCfg() { std::lock_guard<std::mutex> l(g_cfgMx); return g_cfg; }
static void PublishCfg(const VConfig& c) {
    { std::lock_guard<std::mutex> l(g_cfgMx); g_cfg = std::make_shared<VConfig>(c); }
    g_cfgVer++;
}

// État en direct (modifié par l'interface et les raccourcis)
static std::atomic<bool> g_voiceOn{ true }, g_hear{ false }, g_mute{ false }, g_musicOn{ false }, g_blast{ false };
static std::atomic<int>  g_preset{ 0 };
static std::atomic<bool> g_quit{ false };
static std::atomic<float> g_lvlMic{ 0 }, g_lvlOut{ 0 }, g_lvlMusic{ 0 };

static std::mutex g_stMx;
static std::string g_stMic = "Démarrage...", g_stOut = "Démarrage...", g_stMon = "", g_stMusic = "";
static void SetStatus(std::string& s, const std::string& v) { std::lock_guard<std::mutex> l(g_stMx); s = v; }
static std::string GetStatus(const std::string& s) { std::lock_guard<std::mutex> l(g_stMx); return s; }

static void PeakMax(std::atomic<float>& a, float v) {
    float cur = a.load(std::memory_order_relaxed);
    while (v > cur && !a.compare_exchange_weak(cur, v)) {}
}

// ---------------------------------------------------------------------------
//  Utilitaires
// ---------------------------------------------------------------------------
static std::string W2U(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}
static std::wstring U2W(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}
static std::string Lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
static bool Contains(const std::string& hay, const char* needle) { return Lower(hay).find(Lower(needle)) != std::string::npos; }

// File circulaire 1 producteur / 1 consommateur
struct Ring {
    std::vector<float> b; size_t mask;
    std::atomic<size_t> w{ 0 }, r{ 0 };
    explicit Ring(size_t pow2) : b(pow2), mask(pow2 - 1) {}
    size_t size() const { return w.load(std::memory_order_acquire) - r.load(std::memory_order_acquire); }
    void push(const float* x, size_t n) {
        size_t W = w.load(std::memory_order_relaxed), R = r.load(std::memory_order_acquire);
        size_t freeN = b.size() - (W - R);
        if (n > freeN) n = freeN;
        for (size_t i = 0; i < n; i++) b[(W + i) & mask] = x[i];
        w.store(W + n, std::memory_order_release);
    }
    size_t pop(float* x, size_t n) {
        size_t R = r.load(std::memory_order_relaxed), W = w.load(std::memory_order_acquire);
        if (n > W - R) n = W - R;
        for (size_t i = 0; i < n; i++) x[i] = b[(R + i) & mask];
        r.store(R + n, std::memory_order_release);
        return n;
    }
    void skip(size_t n) {
        size_t R = r.load(std::memory_order_relaxed), W = w.load(std::memory_order_acquire);
        if (n > W - R) n = W - R;
        r.store(R + n, std::memory_order_release);
    }
};
static Ring g_micRing(1 << 15);    // mono
static Ring g_musicRing(1 << 16);  // stéréo entrelacé

// ---------------------------------------------------------------------------
//  Périphériques audio
// ---------------------------------------------------------------------------
struct DevInfo { std::string id, name; };

static std::string DevName(IMMDevice* d) {
    std::string r;
    IPropertyStore* ps = nullptr;
    if (SUCCEEDED(d->OpenPropertyStore(STGM_READ, &ps))) {
        PROPVARIANT v; PropVariantInit(&v);
        if (SUCCEEDED(ps->GetValue(MY_PKEY_FriendlyName, &v)) && v.vt == VT_LPWSTR) r = W2U(v.pwszVal);
        PropVariantClear(&v);
        ps->Release();
    }
    return r;
}
static std::string DevId(IMMDevice* d) {
    LPWSTR id = nullptr; std::string r;
    if (SUCCEEDED(d->GetId(&id))) { r = W2U(id); CoTaskMemFree(id); }
    return r;
}
static IMMDeviceEnumerator* Enumerator() {
    IMMDeviceEnumerator* e = nullptr;
    CoCreateInstance(MY_CLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL, MY_IID_IMMDeviceEnumerator, (void**)&e);
    return e;
}
static std::vector<DevInfo> ListDevices(EDataFlow flow) {
    std::vector<DevInfo> v;
    IMMDeviceEnumerator* e = Enumerator();
    if (!e) return v;
    IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(e->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &col))) {
        UINT n = 0; col->GetCount(&n);
        for (UINT i = 0; i < n; i++) {
            IMMDevice* d = nullptr;
            if (SUCCEEDED(col->Item(i, &d))) { v.push_back({ DevId(d), DevName(d) }); d->Release(); }
        }
        col->Release();
    }
    e->Release();
    return v;
}
static bool IsCableIn(const std::string& n)  { return Contains(n, "CABLE Input") || Contains(n, "CABLE In "); }
static bool IsCableOut(const std::string& n) { return Contains(n, "CABLE Output"); }

// Trouve un périphérique : id précis, sinon règle automatique
static IMMDevice* FindDevice(EDataFlow flow, const std::string& id, int autoRule, std::string* nameOut) {
    // autoRule : 0 = défaut Windows, 1 = micro par défaut sans câble virtuel, 2 = entrée VB-Cable
    IMMDeviceEnumerator* e = Enumerator();
    if (!e) return nullptr;
    IMMDevice* d = nullptr;
    if (!id.empty()) {
        e->GetDevice(U2W(id).c_str(), &d);
    } else if (autoRule == 2) {
        for (auto& di : ListDevices(eRender)) if (IsCableIn(di.name)) { e->GetDevice(U2W(di.id).c_str(), &d); break; }
    } else {
        e->GetDefaultAudioEndpoint(flow, eConsole, &d);
        if (d && autoRule == 1 && IsCableOut(DevName(d))) {
            // Windows a mis le câble virtuel comme micro par défaut : on prend ton vrai micro
            d->Release(); d = nullptr;
            for (auto& di : ListDevices(eCapture)) if (!IsCableOut(di.name)) { e->GetDevice(U2W(di.id).c_str(), &d); break; }
        }
    }
    e->Release();
    if (d && nameOut) *nameOut = DevName(d);
    return d;
}

// Surveillance des périphériques (micro / sortie par défaut changés, branchés, débranchés)
static std::atomic<int> g_devVer{ 0 };
struct DevWatch final : public IMMNotificationClient {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** p) override {
        if (riid == IID_IUnknown || riid == MY_IID_IMMNotificationClient) { *p = this; return S_OK; }
        *p = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }   // objet statique
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { g_devVer++; return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { g_devVer++; return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { g_devVer++; return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override { g_devVer++; return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};
static DevWatch g_devWatch;
static IMMDeviceEnumerator* g_devWatchEnum = nullptr;
static void StartDeviceWatch() {
    g_devWatchEnum = Enumerator();
    if (g_devWatchEnum && FAILED(g_devWatchEnum->RegisterEndpointNotificationCallback(&g_devWatch))) { g_devWatchEnum->Release(); g_devWatchEnum = nullptr; }
}
static void StopDeviceWatch() {
    if (!g_devWatchEnum) return;
    g_devWatchEnum->UnregisterEndpointNotificationCallback(&g_devWatch);
    g_devWatchEnum->Release(); g_devWatchEnum = nullptr;
}
// Id du périphérique que la règle automatique choisirait maintenant
static std::string AutoDeviceId(EDataFlow flow, int autoRule) {
    std::string id;
    if (IMMDevice* d = FindDevice(flow, "", autoRule, nullptr)) { id = DevId(d); d->Release(); }
    return id;
}

static WAVEFORMATEX FloatFmt() {
    WAVEFORMATEX f{};
    f.wFormatTag = WAVE_FORMAT_IEEE_FLOAT; f.nChannels = 2; f.nSamplesPerSec = 48000;
    f.wBitsPerSample = 32; f.nBlockAlign = 8; f.nAvgBytesPerSec = 48000 * 8;
    return f;
}

// ---------------------------------------------------------------------------
//  Thread micro
// ---------------------------------------------------------------------------
static void MicThread() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::vector<float> mono(8192);
    while (!g_quit) {
        auto cfg = GetCfg();
        std::string want = cfg->micId, name;
        IMMDevice* dev = FindDevice(eCapture, want, 1, &name);
        IAudioClient* ac = nullptr; IAudioCaptureClient* cc = nullptr;
        WAVEFORMATEX fmt = FloatFmt();
        HRESULT hr = dev ? dev->Activate(MY_IID_IAudioClient, CLSCTX_ALL, nullptr, (void**)&ac) : E_FAIL;
        if (SUCCEEDED(hr)) hr = ac->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 200000, 0, &fmt, nullptr);
        if (SUCCEEDED(hr)) hr = ac->SetEventHandle(ev);
        if (SUCCEEDED(hr)) hr = ac->GetService(MY_IID_IAudioCaptureClient, (void**)&cc);
        if (SUCCEEDED(hr)) hr = ac->Start();
        if (FAILED(hr)) {
            SetStatus(g_stMic, dev ? "Impossible d'ouvrir le micro « " + name + " »" : "Aucun micro trouvé");
            if (cc) cc->Release();
            if (ac) ac->Release();
            if (dev) dev->Release();
            for (int i = 0; i < 20 && !g_quit; i++) Sleep(100);
            continue;
        }
        SetStatus(g_stMic, IsCableOut(name) ? "Attention : le micro choisi est le câble virtuel (« " + name + " »)" : "Micro : " + name);
        int ver = g_cfgVer.load(), dv = g_devVer.load();
        const std::string curId = DevId(dev);
        while (!g_quit) {
            WaitForSingleObject(ev, 100);
            if (g_cfgVer.load() != ver) { ver = g_cfgVer.load(); if (GetCfg()->micId != want) break; }
            // Mode automatique : suit le micro par défaut de Windows quand il change
            if (want.empty() && g_devVer.load() != dv) {
                dv = g_devVer.load();
                std::string nid = AutoDeviceId(eCapture, 1);
                if (!nid.empty() && nid != curId) break;
            }
            UINT32 pk = 0; bool err = false;
            while (true) {
                if (FAILED(cc->GetNextPacketSize(&pk))) { err = true; break; }
                if (!pk) break;
                BYTE* data; UINT32 frames; DWORD flags;
                if (FAILED(cc->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) { err = true; break; }
                if (frames > mono.size()) mono.resize(frames);
                const float* f = (const float*)data;
                float peak = 0;
                for (UINT32 i = 0; i < frames; i++) {
                    float m = (flags & AUDCLNT_BUFFERFLAGS_SILENT) ? 0.f : (f[2 * i] + f[2 * i + 1]) * 0.5f;
                    mono[i] = m; peak = std::max(peak, fabsf(m));
                }
                PeakMax(g_lvlMic, peak);
                g_micRing.push(mono.data(), frames);
                cc->ReleaseBuffer(frames);
            }
            if (err) { SetStatus(g_stMic, "Micro « " + name + " » déconnecté, nouvel essai..."); break; }
        }
        ac->Stop(); cc->Release(); ac->Release(); dev->Release();
    }
    CloseHandle(ev);
    CoUninitialize();
}

// ---------------------------------------------------------------------------
//  Thread musique : capture le son d'un seul programme (Spotify...)
// ---------------------------------------------------------------------------
struct ActHandler final : public IActivateAudioInterfaceCompletionHandler {
    LONG ref = 1; HANDLE done;
    ActHandler() { done = CreateEventW(nullptr, TRUE, FALSE, nullptr); }
    ~ActHandler() { CloseHandle(done); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** p) override {
        if (riid == IID_IUnknown || riid == MY_IID_ActivateHandler || riid == MY_IID_IAgileObject) { *p = this; AddRef(); return S_OK; }
        *p = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref); }
    ULONG STDMETHODCALLTYPE Release() override { LONG r = InterlockedDecrement(&ref); if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation*) override { SetEvent(done); return S_OK; }
};

// Processus « racine » du programme (Spotify, Chrome... ont plusieurs processus)
static DWORD FindRootPid(const std::string& exe) {
    std::vector<std::pair<DWORD, DWORD>> m; // pid, parent
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof pe;
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe))
        if (Lower(W2U(pe.szExeFile)) == exe) m.push_back({ pe.th32ProcessID, pe.th32ParentProcessID });
    CloseHandle(snap);
    for (auto& a : m) {
        bool parentIsSame = false;
        for (auto& b : m) if (b.first == a.second) parentIsSame = true;
        if (!parentIsSame) return a.first;
    }
    return m.empty() ? 0 : m[0].first;
}

static IAudioClient* ActivateProcessLoopback(DWORD pid, HRESULT* hrOut) {
    static PFN_ActivateAsync fn = Proc<PFN_ActivateAsync>(LoadLibraryW(L"Mmdevapi.dll"), "ActivateAudioInterfaceAsync");
    if (!fn) { *hrOut = E_NOTIMPL; return nullptr; }
    MY_ACTIVATION_PARAMS p{ MY_ACT_PROCESS_LOOPBACK, pid, MY_INCLUDE_TREE };
    PROPVARIANT pv; PropVariantInit(&pv);
    pv.vt = VT_BLOB; pv.blob.cbSize = sizeof p; pv.blob.pBlobData = (BYTE*)&p;
    ActHandler* h = new ActHandler();
    IActivateAudioInterfaceAsyncOperation* op = nullptr;
    HRESULT hr = fn(L"VAD\\Process_Loopback", MY_IID_IAudioClient, &pv, h, &op);
    IAudioClient* ac = nullptr;
    if (SUCCEEDED(hr)) {
        WaitForSingleObject(h->done, 5000);
        HRESULT ahr = E_FAIL; IUnknown* unk = nullptr;
        hr = op->GetActivateResult(&ahr, &unk);
        if (SUCCEEDED(hr)) hr = ahr;
        if (SUCCEEDED(hr) && unk) hr = unk->QueryInterface(MY_IID_IAudioClient, (void**)&ac);
        if (unk) unk->Release();
        op->Release();
    }
    h->Release();
    *hrOut = hr;
    return ac;
}

static void MusicThread() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::vector<float> st(16384);
    while (!g_quit) {
        std::string exe = Lower(GetCfg()->musicExe);
        if (exe.empty()) { SetStatus(g_stMusic, "Aucun programme choisi"); Sleep(500); continue; }
        DWORD pid = FindRootPid(exe);
        if (!pid) { SetStatus(g_stMusic, exe + " n'est pas lancé"); for (int i = 0; i < 10 && !g_quit; i++) Sleep(100); continue; }
        HRESULT hr;
        IAudioClient* ac = ActivateProcessLoopback(pid, &hr);
        IAudioCaptureClient* cc = nullptr;
        WAVEFORMATEX fmt = FloatFmt();
        if (ac) {
            hr = ac->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM, 200000, 0, &fmt, nullptr);
            if (SUCCEEDED(hr)) hr = ac->SetEventHandle(ev);
            if (SUCCEEDED(hr)) hr = ac->GetService(MY_IID_IAudioCaptureClient, (void**)&cc);
            if (SUCCEEDED(hr)) hr = ac->Start();
        }
        if (!ac || FAILED(hr)) {
            char b[160]; snprintf(b, sizeof b, "Capture de %s impossible (erreur 0x%08lX). Il faut Windows 11 ou Windows 10 version 2004+.", exe.c_str(), (unsigned long)hr);
            SetStatus(g_stMusic, b);
            if (cc) cc->Release();
            if (ac) ac->Release();
            for (int i = 0; i < 30 && !g_quit; i++) Sleep(100);
            continue;
        }
        SetStatus(g_stMusic, "Son de " + exe + " capturé");
        HANDLE proc = OpenProcess(SYNCHRONIZE, FALSE, pid);
        while (!g_quit) {
            WaitForSingleObject(ev, 100);
            if (Lower(GetCfg()->musicExe) != exe) break;
            if (proc && WaitForSingleObject(proc, 0) == WAIT_OBJECT_0) { SetStatus(g_stMusic, exe + " a été fermé"); break; }
            UINT32 pk = 0; bool err = false;
            while (true) {
                if (FAILED(cc->GetNextPacketSize(&pk))) { err = true; break; }
                if (!pk) break;
                BYTE* data; UINT32 frames; DWORD flags;
                if (FAILED(cc->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) { err = true; break; }
                if (frames * 2 > st.size()) st.resize(frames * 2);
                float peak = 0;
                if (flags & AUDCLNT_BUFFERFLAGS_SILENT) memset(st.data(), 0, frames * 8);
                else { memcpy(st.data(), data, frames * 8); for (UINT32 i = 0; i < frames * 2; i++) peak = std::max(peak, fabsf(st[i])); }
                PeakMax(g_lvlMusic, peak);
                g_musicRing.push(st.data(), frames * 2);
                cc->ReleaseBuffer(frames);
            }
            if (err) break;
        }
        if (proc) CloseHandle(proc);
        ac->Stop(); cc->Release(); ac->Release();
    }
    CloseHandle(ev);
    CoUninitialize();
}

// ---------------------------------------------------------------------------
//  Soundboard : décodage (Media Foundation : mp3, wav, m4a, ogg...) + lecture
// ---------------------------------------------------------------------------
// Media Foundation est chargé à la demande : sur Windows N sans « Media Feature Pack »,
// l'app démarre quand même (seule la soundboard est indisponible).
static struct {
    bool ok = false;
    HRESULT(WINAPI* Startup)(ULONG, DWORD) = nullptr;
    HRESULT(WINAPI* Shutdown)() = nullptr;
    HRESULT(WINAPI* CreateAttributes)(IMFAttributes**, UINT32) = nullptr;
    HRESULT(WINAPI* CreateMediaType)(IMFMediaType**) = nullptr;
    HRESULT(WINAPI* CreateSourceReaderFromURL)(LPCWSTR, IMFAttributes*, IMFSourceReader**) = nullptr;
} g_mf;
static bool MfInit() {
    HMODULE plat = LoadLibraryW(L"mfplat.dll"), rw = LoadLibraryW(L"mfreadwrite.dll");
    g_mf.Startup = Proc<decltype(g_mf.Startup)>(plat, "MFStartup");
    g_mf.Shutdown = Proc<decltype(g_mf.Shutdown)>(plat, "MFShutdown");
    g_mf.CreateAttributes = Proc<decltype(g_mf.CreateAttributes)>(plat, "MFCreateAttributes");
    g_mf.CreateMediaType = Proc<decltype(g_mf.CreateMediaType)>(plat, "MFCreateMediaType");
    g_mf.CreateSourceReaderFromURL = Proc<decltype(g_mf.CreateSourceReaderFromURL)>(rw, "MFCreateSourceReaderFromURL");
    g_mf.ok = g_mf.Startup && g_mf.Shutdown && g_mf.CreateAttributes && g_mf.CreateMediaType && g_mf.CreateSourceReaderFromURL &&
              SUCCEEDED(g_mf.Startup(MF_VERSION, MFSTARTUP_LITE));
    return g_mf.ok;
}

// Un son en mémoire : stéréo 48 kHz en 16 bits (2x moins de mémoire qu'en float), 3 min max (~35 Mo)
static const double SOUND_MAX_SEC = 180;
struct SoundData {
    std::vector<int16_t> pcm;
    std::atomic<int> state{ 0 };   // 0 = en cours, 1 = prêt, 2 = erreur
    bool truncated = false;        // fichier plus long que 3 min : coupé
    std::string err;
};
static std::mutex g_sdMx;
static std::map<std::string, std::shared_ptr<SoundData>> g_sd;
static std::atomic<int> g_decoding{ 0 };   // décodages en cours (attendus avant MFShutdown)

static void DecodeInto(std::shared_ptr<SoundData> sd, std::string path) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    std::vector<float> raw;
    UINT32 srcRate = 48000, srcCh = 2;
    HRESULT hr = g_mf.ok ? S_OK : E_NOTIMPL;
    IMFAttributes* attr = nullptr; IMFSourceReader* rd = nullptr; IMFMediaType* mt = nullptr;
    if (SUCCEEDED(hr)) hr = g_mf.CreateAttributes(&attr, 1);
    if (SUCCEEDED(hr)) attr->SetUINT32(MY_MF_ENABLE_AUDIO_PROCESSING, TRUE);
    if (SUCCEEDED(hr)) hr = g_mf.CreateSourceReaderFromURL(U2W(path).c_str(), attr, &rd);
    if (SUCCEEDED(hr)) {
        rd->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
        rd->SetStreamSelection((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);
        hr = g_mf.CreateMediaType(&mt);
    }
    if (SUCCEEDED(hr)) {
        mt->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        mt->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
        mt->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
        mt->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000);
        mt->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 32);
        mt->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 8);
        mt->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 384000);
        hr = rd->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, mt);
        if (FAILED(hr)) {
            // Pas de rééchantillonneur dispo : on décode au format d'origine et on convertit nous-mêmes
            mt->DeleteAllItems();
            mt->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            mt->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
            hr = rd->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, mt);
        }
    }
    if (SUCCEEDED(hr)) {
        IMFMediaType* cur = nullptr;
        if (SUCCEEDED(rd->GetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, &cur))) {
            cur->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &srcRate);
            cur->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &srcCh);
            cur->Release();
        }
        if (!srcRate) srcRate = 48000;
        if (!srcCh) srcCh = 2;
    }
    const size_t maxRaw = (size_t)(SOUND_MAX_SEC * srcRate) * srcCh;
    while (SUCCEEDED(hr) && !g_quit) {
        DWORD fl = 0; IMFSample* s = nullptr;
        hr = rd->ReadSample((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &fl, nullptr, &s);
        if (FAILED(hr) || (fl & MF_SOURCE_READERF_ENDOFSTREAM)) { if (s) s->Release(); break; }
        if (!s) continue;
        IMFMediaBuffer* b = nullptr;
        if (SUCCEEDED(s->ConvertToContiguousBuffer(&b))) {
            BYTE* p; DWORD len;
            if (SUCCEEDED(b->Lock(&p, nullptr, &len))) {
                const float* f = (const float*)p;
                raw.insert(raw.end(), f, f + len / 4);
                b->Unlock();
            }
            b->Release();
        }
        s->Release();
        if (raw.size() >= maxRaw) { raw.resize(maxRaw); sd->truncated = true; break; }
    }
    if (mt) mt->Release();
    if (rd) rd->Release();
    if (attr) attr->Release();

    // conversion -> stéréo 48 kHz 16 bits (interpolation linéaire si besoin)
    if (!raw.empty()) {
        size_t inFrames = raw.size() / srcCh;
        bool same = srcRate == 48000 && srcCh == 2;
        size_t outFrames = same ? inFrames : (size_t)((double)inFrames * 48000.0 / srcRate);
        sd->pcm.resize(outFrames * 2);
        auto q = [](float v) { v = Clamp1(v) * 32767.f; return (int16_t)lrintf(v); };
        for (size_t i = 0; i < outFrames; i++) {
            if (same) { sd->pcm[2 * i] = q(raw[2 * i]); sd->pcm[2 * i + 1] = q(raw[2 * i + 1]); continue; }
            double pos = (double)i * srcRate / 48000.0;
            size_t a = std::min((size_t)pos, inFrames - 1); double fr = pos - (double)a;
            size_t b = std::min(a + 1, inFrames - 1);
            for (int ch = 0; ch < 2; ch++) {
                UINT32 sc = srcCh == 1 ? 0 : std::min<UINT32>((UINT32)ch, srcCh - 1);
                float va = raw[a * srcCh + sc], vb = raw[b * srcCh + sc];
                sd->pcm[2 * i + ch] = q((float)(va + (vb - va) * fr));
            }
        }
    }
    if (sd->pcm.empty()) {
        sd->err = !g_mf.ok ? "Media Foundation absent (Windows N : installe le « Media Feature Pack » de Microsoft)" : "Fichier illisible";
        sd->state = 2;
    } else sd->state = 1;
    CoUninitialize();
    g_decoding--;
}

static std::shared_ptr<SoundData> GetSound(const std::string& path) {
    std::lock_guard<std::mutex> l(g_sdMx);
    auto it = g_sd.find(path);
    if (it != g_sd.end()) return it->second;
    auto sd = std::make_shared<SoundData>();
    g_sd[path] = sd;
    g_decoding++;
    std::thread(DecodeInto, sd, path).detach();
    return sd;
}
// Libère les sons qui ne sont plus dans la liste (un son en cours de lecture finit quand même)
template <class SoundList> static void PruneSounds(const SoundList& keep) {
    std::lock_guard<std::mutex> l(g_sdMx);
    for (auto it = g_sd.begin(); it != g_sd.end();) {
        bool used = false;
        for (auto& s : keep) if (s.path == it->first) { used = true; break; }
        it = used ? std::next(it) : g_sd.erase(it);
    }
}
static size_t CachedSoundCount() { std::lock_guard<std::mutex> l(g_sdMx); return g_sd.size(); }
// À la fermeture : attend la fin des décodages (ils s'arrêtent dès que g_quit est vrai), puis arrête Media Foundation
static void MfShutdown() {
    for (int i = 0; i < 500 && g_decoding.load() > 0; i++) Sleep(10);
    if (g_mf.ok && g_decoding.load() == 0) g_mf.Shutdown();
    g_mf.ok = false;
}

struct PlayCmd { std::shared_ptr<SoundData> sd; float gain; bool stopAll; bool monitorOnly; };
static std::mutex g_playMx;
static std::vector<PlayCmd> g_playQ;
// monitorOnly : aperçu, joué seulement dans ton casque (rien n'est envoyé au jeu)
static void PlaySound_(const std::string& path, float volDb, bool monitorOnly = false) {
    auto sd = GetSound(path);
    std::lock_guard<std::mutex> l(g_playMx);
    g_playQ.push_back({ sd, DbToLin(volDb), false, monitorOnly });
}
static void StopSounds() { std::lock_guard<std::mutex> l(g_playMx); g_playQ.push_back({ nullptr, 0, true, false }); }
static std::atomic<int> g_playingCount{ 0 };

// ---------------------------------------------------------------------------
//  Mélangeur : produit le son envoyé au jeu (VB-Cable) + le retour casque
// ---------------------------------------------------------------------------
struct Voice { std::shared_ptr<SoundData> sd; size_t pos; float gain; bool monitorOnly; };

struct Mixer {
    FxChain voiceFx, musicFx;
    Mixer() { musicFx.allowAmbience = false; }   // l'ambiance (vent, pluie...) va seulement sur la voix
    std::vector<Voice> voices;
    std::vector<float> mic, mus, snd, preview;

    // Calcule n trames stéréo : out (vers le jeu) et mon (retour casque)
    void process(size_t n, const VConfig& cfg, float* out, float* mon) {
        mic.assign(n, 0.f); mus.assign(n * 2, 0.f); snd.assign(n * 2, 0.f); preview.assign(n * 2, 0.f);
        // micro (avec rattrapage de dérive d'horloge)
        size_t av = g_micRing.size();
        if (av > n + 2880) g_micRing.skip(av - n - 960);
        g_micRing.pop(mic.data(), n);
        // musique
        size_t avm = g_musicRing.size() / 2;
        if (avm > n + 4800) g_musicRing.skip((avm - n - 1440) * 2);
        g_musicRing.pop(mus.data(), n * 2);
        // sons
        {
            std::lock_guard<std::mutex> l(g_playMx);
            for (auto& c : g_playQ) {
                if (c.stopAll) { voices.clear(); continue; }
                voices.erase(std::remove_if(voices.begin(), voices.end(), [&](const Voice& v) { return v.sd == c.sd; }), voices.end());
                voices.push_back({ c.sd, 0, c.gain, c.monitorOnly });
            }
            g_playQ.clear();
        }
        float sg = DbToLin(cfg.soundsDb);
        for (auto& v : voices) {
            if (v.sd->state.load() != 1) continue; // pas encore décodé : il démarrera dès qu'il est prêt
            const auto& p = v.sd->pcm;
            const float g = v.gain * sg * (1.0f / 32767.f);
            auto& dst = v.monitorOnly ? preview : snd;   // aperçu : casque seulement
            for (size_t i = 0; i < n && v.pos + 1 < p.size(); i++, v.pos += 2) {
                dst[2 * i] += p[v.pos] * g;
                dst[2 * i + 1] += p[v.pos + 1] * g;
            }
        }
        voices.erase(std::remove_if(voices.begin(), voices.end(), [](const Voice& v) { return v.sd->state.load() == 2 || (v.sd->state.load() == 1 && v.pos + 1 >= v.sd->pcm.size()); }), voices.end());
        g_playingCount = (int)voices.size();

        int pi = g_preset.load();
        FxParams fx = (pi >= 0 && pi < (int)cfg.presets.size()) ? cfg.presets[pi].fx : FxParams{};
        FxParams fxMusic = fx;
        fxMusic.denoise = 0;                     // la réduction de bruit couperait la musique
        bool voiceOn = g_voiceOn.load(), musicOn = g_musicOn.load(), blast = g_blast.load(), hear = g_hear.load();
        bool micOff = g_mute.load() || (musicOn && cfg.musicMuteMic);
        float mg = DbToLin(cfg.musicDb);
        float peak = 0;
        for (size_t i = 0; i < n; i++) {
            float m = mic[i];
            float v = micOff ? 0.f : (voiceOn ? voiceFx.run(m, fx) : m);
            float L = 0, R = 0;
            if (musicOn) {
                L = mus[2 * i] * mg; R = mus[2 * i + 1] * mg;
                if (cfg.musicFx && voiceOn) { float x = musicFx.run((L + R) * 0.5f, fxMusic); L = R = x; }
                if (cfg.musicSat) { L = Clamp1(tanhf(L * 150.f) * 1.3f); R = Clamp1(tanhf(R * 150.f) * 1.3f); }
            }
            float oL = v + L + snd[2 * i], oR = v + R + snd[2 * i + 1];
            if (blast) { oL = tanhf(oL * 300.f) * 1.3f; oR = tanhf(oR * 300.f) * 1.3f; }
            oL = Clamp1(oL); oR = Clamp1(oR);
            out[2 * i] = oL; out[2 * i + 1] = oR;
            peak = std::max(peak, std::max(fabsf(oL), fabsf(oR)));
            if (mon) {
                float hv = hear ? v : 0.f;
                mon[2 * i] = Clamp1(hv + (cfg.soundsMonitor ? snd[2 * i] : 0.f) + preview[2 * i]);
                mon[2 * i + 1] = Clamp1(hv + (cfg.soundsMonitor ? snd[2 * i + 1] : 0.f) + preview[2 * i + 1]);
            }
        }
        PeakMax(g_lvlOut, peak);
    }
};

struct RenderStream {
    IMMDevice* dev = nullptr; IAudioClient* ac = nullptr; IAudioRenderClient* rc = nullptr;
    UINT32 frames = 0; std::string want, name, devId; bool ok = false;
    bool open(EDataFlow, const std::string& id, int rule, HANDLE ev) {
        close();
        want = id;
        dev = FindDevice(eRender, id, rule, &name);
        if (!dev) return false;
        devId = DevId(dev);
        WAVEFORMATEX fmt = FloatFmt();
        HRESULT hr = dev->Activate(MY_IID_IAudioClient, CLSCTX_ALL, nullptr, (void**)&ac);
        DWORD fl = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY | (ev ? AUDCLNT_STREAMFLAGS_EVENTCALLBACK : 0);
        if (SUCCEEDED(hr)) hr = ac->Initialize(AUDCLNT_SHAREMODE_SHARED, fl, ev ? 200000 : 1000000, 0, &fmt, nullptr);
        if (SUCCEEDED(hr) && ev) hr = ac->SetEventHandle(ev);
        if (SUCCEEDED(hr)) hr = ac->GetBufferSize(&frames);
        if (SUCCEEDED(hr)) hr = ac->GetService(MY_IID_IAudioRenderClient, (void**)&rc);
        if (SUCCEEDED(hr)) hr = ac->Start();
        ok = SUCCEEDED(hr);
        if (!ok) { std::string n = name; close(); name = n; }
        return ok;
    }
    void close() {
        if (ac) ac->Stop();
        if (rc) rc->Release();
        if (ac) ac->Release();
        if (dev) dev->Release();
        rc = nullptr; ac = nullptr; dev = nullptr; ok = false; frames = 0; devId.clear();
    }
    bool write(const float* data, UINT32 n) {
        BYTE* p;
        if (FAILED(rc->GetBuffer(n, &p))) return false;
        memcpy(p, data, n * 8);
        return SUCCEEDED(rc->ReleaseBuffer(n, 0));
    }
};

static void MixerThread() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    timeBeginPeriod(1);
    // Priorité « audio pro » (évite les craquements)
    typedef HANDLE(WINAPI * AvSet)(LPCWSTR, LPDWORD);
    if (HMODULE av = LoadLibraryW(L"avrt.dll")) {
        auto f = Proc<AvSet>(av, "AvSetMmThreadCharacteristicsW");
        DWORD idx = 0; if (f) f(L"Pro Audio", &idx);
    }
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    Mixer mx;
    RenderStream out, mon;
    std::vector<float> ob, mb;
    ULONGLONG lastOut = 0, lastMon = 0;
    LARGE_INTEGER qf, t0; QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&t0);
    double timerFrac = 0;
    auto cfg = GetCfg(); int ver = g_cfgVer.load(), monDv = g_devVer.load();

    while (!g_quit) {
        if (g_cfgVer.load() != ver) { ver = g_cfgVer.load(); cfg = GetCfg(); }
        ULONGLONG now = GetTickCount64();
        // Sortie vers le jeu
        if (out.ok && out.want != cfg->outId) out.close();
        if (!out.ok && now - lastOut > 2000) {
            lastOut = now;
            if (out.open(eRender, cfg->outId, 2, ev)) SetStatus(g_stOut, "Envoyé vers : " + out.name);
            else SetStatus(g_stOut, cfg->outId.empty() ? "VB-Cable introuvable : installe-le (onglet Audio)" : "Sortie « " + out.name + " » impossible à ouvrir");
            QueryPerformanceCounter(&t0);
        }
        // Retour casque
        bool monWanted = cfg->monId != "none";
        if (mon.ok && (!monWanted || mon.want != cfg->monId)) { mon.close(); SetStatus(g_stMon, ""); }
        // Mode automatique : suit la sortie par défaut de Windows (casque branché, changement dans Windows...)
        if (g_devVer.load() != monDv) {
            monDv = g_devVer.load();
            if (mon.ok && cfg->monId.empty() && AutoDeviceId(eRender, 0) != mon.devId) { mon.close(); lastMon = 0; }
        }
        if (monWanted && !mon.ok && now - lastMon > 2000) {
            lastMon = now;
            if (mon.open(eRender, cfg->monId, 0, nullptr)) {
                if (IsCableIn(mon.name)) { mon.close(); SetStatus(g_stMon, "Le retour casque ne peut pas être le câble virtuel"); }
                else SetStatus(g_stMon, "Retour casque : " + mon.name);
            } else SetStatus(g_stMon, "Retour casque indisponible");
        }

        UINT32 n = 0;
        if (out.ok) {
            WaitForSingleObject(ev, 50);
            UINT32 pad = 0;
            if (FAILED(out.ac->GetCurrentPadding(&pad))) { out.close(); SetStatus(g_stOut, "Sortie déconnectée, nouvel essai..."); continue; }
            n = out.frames > pad ? out.frames - pad : 0;
        } else {
            // Pas de sortie : on tourne quand même (pour le retour casque et les vumètres)
            LARGE_INTEGER due; due.QuadPart = -100000; // 10 ms
            SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
            WaitForSingleObject(timer, 50);
            LARGE_INTEGER t1; QueryPerformanceCounter(&t1);
            timerFrac += (double)(t1.QuadPart - t0.QuadPart) * 48000.0 / qf.QuadPart; t0 = t1;
            n = (UINT32)std::min(timerFrac, 4800.0); timerFrac -= n;
        }
        if (!n) continue;
        if (n > 4800) n = 4800;
        ob.resize(n * 2); mb.resize(n * 2);
        mx.process(n, *cfg, ob.data(), mon.ok ? mb.data() : nullptr);
        if (out.ok && !out.write(ob.data(), n)) { out.close(); continue; }
        if (mon.ok) {
            UINT32 pad = 0;
            if (FAILED(mon.ac->GetCurrentPadding(&pad))) { mon.close(); continue; }
            // on garde le retour casque court (latence faible) : on jette si le tampon est déjà bien rempli
            if (pad < 4800) { UINT32 w = std::min(n, mon.frames - pad); if (w) mon.write(mb.data(), w); }
        }
    }
    out.close(); mon.close();
    CloseHandle(ev); CloseHandle(timer);
    timeEndPeriod(1);
    CoUninitialize();
}

// ---------------------------------------------------------------------------
//  Raccourcis globaux (marchent en jeu)
// ---------------------------------------------------------------------------
static std::atomic<bool> g_capturing{ false };
static HWND g_hwnd = nullptr;

// Un pas de la détection des raccourcis : cur / prev = état des touches maintenant / au pas précédent.
// Un raccourci « Ctrl + G » demande Ctrl ; un raccourci « G » marche aussi avec Maj ou Ctrl enfoncés (on court
// en jeu avec Maj), sauf si un autre raccourci plus précis (« Ctrl + G ») correspond : seul celui-là part.
// Retourne vrai si l'état affiché a changé.
static bool HotkeyStep(const bool* cur, const bool* prev, const VConfig& cfg) {
    const int mods = HkModsHeld(cur);
    auto held = [&](int hk) { int vk = hk & HK_VK; return vk > 0 && cur[vk] && (mods & hk & HK_MODS) == (hk & HK_MODS); };
    int best[256]; for (int& b : best) b = -1;   // nb de modificateurs du raccourci le plus précis, par touche
    auto consider = [&](int hk) { if (held(hk)) best[hk & HK_VK] = std::max(best[hk & HK_VK], HkModCount(hk)); };
    for (int hk : { cfg.hkVoice, cfg.hkHear, cfg.hkMute, cfg.hkMusic, cfg.hkStop, cfg.hkBlast }) consider(hk);
    for (auto& p : cfg.presets) consider(p.hotkey);
    for (auto& s : cfg.sounds) consider(s.hotkey);
    auto active = [&](int hk) { return held(hk) && HkModCount(hk) == best[hk & HK_VK]; };
    auto pressed = [&](int hk) { return active(hk) && !prev[hk & HK_VK]; };
    bool changed = false;
    if (pressed(cfg.hkVoice)) { g_voiceOn = !g_voiceOn.load(); changed = true; }
    if (pressed(cfg.hkHear))  { g_hear = !g_hear.load(); changed = true; }
    if (pressed(cfg.hkMute))  { g_mute = !g_mute.load(); changed = true; }
    if (pressed(cfg.hkMusic)) { g_musicOn = !g_musicOn.load(); changed = true; }
    if (pressed(cfg.hkStop))  StopSounds();
    bool b = active(cfg.hkBlast);
    if (b != g_blast.load()) { g_blast = b; changed = true; }
    for (size_t i = 0; i < cfg.presets.size(); i++)
        if (pressed(cfg.presets[i].hotkey)) { g_preset = (int)i; g_voiceOn = true; changed = true; }
    for (auto& s : cfg.sounds)
        if (pressed(s.hotkey)) PlaySound_(s.path, s.volDb);
    return changed;
}

static void HotkeyThread() {
    bool prev[256] = {};
    while (!g_quit) {
        Sleep(5);
        bool cur[256] = {};
        for (int vk = 1; vk < 256; vk++) cur[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
        if (g_capturing.load()) { memcpy(prev, cur, sizeof prev); g_blast = false; continue; }
        bool changed = HotkeyStep(cur, prev, *GetCfg());
        memcpy(prev, cur, sizeof prev);
        if (changed && g_hwnd) PostMessageW(g_hwnd, WM_NULL, 0, 0);
    }
}

// ---------------------------------------------------------------------------
//  Périphériques par défaut de Windows : sauvegarde / restauration
//  (l'installation de VB-Cable les remplace par le câble virtuel ; l'installateur les remet)
//  IPolicyConfig : interface non documentée mais stable depuis Windows 7 (utilisée par EarTrumpet, SoundSwitch...)
// ---------------------------------------------------------------------------
struct MY_IPolicyConfig : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(PCWSTR, WAVEFORMATEX**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(PCWSTR, INT, WAVEFORMATEX**) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(PCWSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR, WAVEFORMATEX*, WAVEFORMATEX*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(PCWSTR, INT, PINT64, PINT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(PCWSTR, PINT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR, ERole) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(PCWSTR, INT) = 0;
};
static const GUID MY_CLSID_PolicyConfigClient = { 0x870AF99C, 0x171D, 0x4F9E, { 0xAF, 0x0D, 0xE6, 0x3D, 0xF4, 0x0C, 0x2B, 0xC9 } };
static const GUID MY_IID_IPolicyConfig        = { 0xF8679F50, 0x850A, 0x41CF, { 0x9C, 0x72, 0x43, 0x0F, 0x29, 0x02, 0x90, 0xC8 } };

static const struct { const char* key; EDataFlow flow; ERole role; } kDefaultSlots[4] = {
    { "render_console", eRender, eConsole }, { "render_comm", eRender, eCommunications },
    { "capture_console", eCapture, eConsole }, { "capture_comm", eCapture, eCommunications },
};

static int SaveAudioDefaults(const std::wstring& file) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IMMDeviceEnumerator* e = Enumerator();
    if (!e) return 1;
    std::string out;
    for (auto& sl : kDefaultSlots) {
        IMMDevice* d = nullptr;
        std::string id;
        if (SUCCEEDED(e->GetDefaultAudioEndpoint(sl.flow, sl.role, &d)) && d) { id = DevId(d); d->Release(); }
        out += std::string(sl.key) + "=" + id + "\n";
    }
    e->Release();
    FILE* f = _wfopen(file.c_str(), L"wb");
    if (!f) return 2;
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
    return 0;
}

static int RestoreAudioDefaults(const std::wstring& file) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    FILE* f = _wfopen(file.c_str(), L"rb");
    if (!f) return 2;
    char line[1024];
    std::map<std::string, std::string> saved;
    while (fgets(line, sizeof line, f)) {
        std::string l = line;
        while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        size_t eq = l.find('=');
        if (eq != std::string::npos) saved[l.substr(0, eq)] = l.substr(eq + 1);
    }
    fclose(f);
    IMMDeviceEnumerator* e = Enumerator();
    MY_IPolicyConfig* pc = nullptr;
    CoCreateInstance(MY_CLSID_PolicyConfigClient, nullptr, CLSCTX_ALL, MY_IID_IPolicyConfig, (void**)&pc);
    if (!e || !pc) { if (e) e->Release(); return 3; }
    int restored = 0;
    for (auto& sl : kDefaultSlots) {
        auto it = saved.find(sl.key);
        if (it == saved.end() || it->second.empty()) continue;
        std::wstring wid = U2W(it->second);
        IMMDevice* d = nullptr;
        DWORD state = 0;
        if (FAILED(e->GetDevice(wid.c_str(), &d)) || !d) continue;        // périphérique débranché entre-temps
        d->GetState(&state); d->Release();
        if (state != DEVICE_STATE_ACTIVE) continue;
        if (SUCCEEDED(pc->SetDefaultEndpoint(wid.c_str(), sl.role))) restored++;
    }
    pc->Release(); e->Release();
    return restored > 0 ? 0 : 4;
}
