// Camra Voice - modificateur de voix + diffusion d'un programme dans le micro + soundboard
#include "engine.h"
#include <d3d11.h>
#include <shellapi.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <cstdio>

#ifdef CV_TEST
#define wWinMain CV_unused_wWinMain
#endif
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "macui.h"          // third_party/camra-ui (code commun)
#include "camra_update_ui.h"   // mises à jour : bouton Installer / Redémarrer

static VConfig g_edit;

// ============================================================================
//  Noms des touches
// ============================================================================
static std::string VkName(int vk) {
    switch (vk) {
    case 0: return "Aucun";
    case VK_LBUTTON: return "Clic gauche";
    case VK_RBUTTON: return "Clic droit";
    case VK_MBUTTON: return "Clic molette";
    case VK_XBUTTON1: return "Souris 4";
    case VK_XBUTTON2: return "Souris 5";
    case VK_LSHIFT: return "Maj gauche";
    case VK_RSHIFT: return "Maj droite";
    case VK_LCONTROL: return "Ctrl gauche";
    case VK_RCONTROL: return "Ctrl droite";
    case VK_LMENU: return "Alt";
    case VK_RMENU: return "Alt Gr";
    case VK_LWIN: return "Windows";
    }
    UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
    if (sc) {
        LONG lp = (LONG)((sc & 0xFF) << 16);
        if ((sc >> 8) == 0xE0) lp |= 1 << 24;
        wchar_t b[64] = {};
        if (GetKeyNameTextW(lp, b, 64) > 0) return W2U(b);
    }
    char t[24]; snprintf(t, sizeof t, "Touche 0x%02X", vk);
    return t;
}
// Nom d'un raccourci complet : « Ctrl + Maj + G »
static std::string HkName(int hk) {
    if (!(hk & HK_VK)) return VkName(0);
    std::string s;
    if (hk & HK_CTRL) s += "Ctrl + ";
    if (hk & HK_SHIFT) s += "Maj + ";
    if (hk & HK_ALT) s += "Alt + ";
    return s + VkName(hk & HK_VK);
}

// ============================================================================
//  Sauvegarde : %APPDATA%\Camra Voice\config.ini
// ============================================================================
static std::wstring ConfigPath() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH);
    std::wstring dir = (n > 0 && n < MAX_PATH) ? std::wstring(buf) : std::wstring(L".");
    dir += L"\\Camra Voice";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\config.ini";
}

static void ResetPresets(VConfig& c) {
    c.presets.clear();
    for (auto& d : DefaultPresets()) { Preset p; p.name = d.name; p.fx = d.fx; c.presets.push_back(p); }
}

// Voix fournies ajoutées depuis : proposées une seule fois aux réglages existants (rien n'est remplacé,
// une voix du même nom déjà présente est gardée telle quelle)
static void AddNewDefaultVoices(VConfig& c) {
    if (c.voicesVer >= 2) return;
    for (auto& d : DefaultPresets())
        if (std::none_of(c.presets.begin(), c.presets.end(), [&](const Preset& p) { return p.name == d.name; })) {
            Preset p; p.name = d.name; p.fx = d.fx; c.presets.push_back(p);
        }
    c.voicesVer = 2;
}

static std::string CleanLine(std::string s) { for (auto& ch : s) if (ch == '\n' || ch == '\r') ch = ' '; return s; }

// Une voix au format des réglages (aussi utilisé pour l'export / import des voix)
static void WritePreset(FILE* f, const Preset& p) {
    fprintf(f, "[preset]\nname=%s\nhotkey=%d\n", CleanLine(p.name).c_str(), p.hotkey);
#define X(n, d) fprintf(f, #n "=%g\n", p.fx.n);
    FX_FIELDS(X)
#undef X
}
static void ReadPresetKey(Preset& p, const std::string& k, const std::string& v) {
    float fv = (float)atof(v.c_str());
    if (k == "name") p.name = v; else if (k == "hotkey") p.hotkey = CleanHk(atoi(v.c_str()));
#define X(n, d) else if (k == #n) p.fx.n = fv;
    FX_FIELDS(X)
#undef X
}

// Export / import des voix : fichier .cfvoix (mêmes lignes que dans config.ini)
static bool SavePresetsFile(const std::wstring& path, const std::vector<Preset>& v) {
    std::wstring tmp = path + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return false;
    fprintf(f, "# Camra Voice - voix\n");
    for (auto& p : v) WritePreset(f, p);
    bool ok = !ferror(f);
    fclose(f);
    return ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}
// Ajoute les voix d'un fichier à c (raccourcis retirés, nom déjà pris -> « (2) ») ; nombre ajouté, -1 si illisible
static int ImportPresetsFile(VConfig& c, const std::wstring& path) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return -1;
    std::vector<Preset> in;
    char line[2048];
    while (fgets(line, sizeof line, f)) {
        size_t L = strlen(line);
        while (L && (line[L - 1] == '\n' || line[L - 1] == '\r')) line[--L] = 0;
        if (!strcmp(line, "[preset]")) { in.emplace_back(); continue; }
        char* eq = strchr(line, '=');
        if (!eq || in.empty()) continue;
        *eq = 0;
        ReadPresetKey(in.back(), line, eq + 1);
    }
    fclose(f);
    int n = 0;
    for (auto& p : in) {
        if (p.name.empty()) p.name = "Voix importée";
        std::string base = p.name;
        for (int k = 2; std::any_of(c.presets.begin(), c.presets.end(), [&](const Preset& o) { return o.name == p.name; }); k++)
            p.name = base + " (" + std::to_string(k) + ")";
        p.hotkey = 0;                       // un raccourci importé pourrait déjà servir à autre chose
        c.presets.push_back(p);
        n++;
    }
    return n;
}

static void SaveConfig(const VConfig& c) {
    std::wstring path = ConfigPath(), tmp = path + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return;
    auto clean = [](std::string s) { for (auto& ch : s) if (ch == '\n' || ch == '\r') ch = ' '; return s; };
    fprintf(f, "# Camra Voice\nversion=1\nmicId=%s\noutId=%s\nmonId=%s\nvoiceOn=%d\nhear=%d\npreset=%d\n"
               "musicExe=%s\nmusicDb=%g\nmusicSat=%d\nmusicFx=%d\nmusicMuteMic=%d\nsoundsDb=%g\nsoundsMonitor=%d\n"
               "hkVoice=%d\nhkHear=%d\nhkMute=%d\nhkMusic=%d\nhkBlast=%d\nhkStop=%d\ncloseToTray=%d\ntrayHintShown=%d\nvoicesVer=%d\n",
            clean(c.micId).c_str(), clean(c.outId).c_str(), clean(c.monId).c_str(), c.voiceOn, c.hearMyself, c.preset,
            clean(c.musicExe).c_str(), c.musicDb, c.musicSat, c.musicFx, c.musicMuteMic, c.soundsDb, c.soundsMonitor,
            c.hkVoice, c.hkHear, c.hkMute, c.hkMusic, c.hkBlast, c.hkStop, c.closeToTray, c.trayHintShown, c.voicesVer);
    for (auto& p : c.presets) WritePreset(f, p);
    for (auto& s : c.sounds)
        fprintf(f, "[sound]\nname=%s\npath=%s\nvolDb=%g\nhotkey=%d\n", clean(s.name).c_str(), clean(s.path).c_str(), s.volDb, s.hotkey);
    fclose(f);
    MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

static bool LoadConfig(VConfig& c) {
    FILE* f = _wfopen(ConfigPath().c_str(), L"rb");
    if (!f) return false;
    c.presets.clear(); c.sounds.clear();
    char line[2048]; int sect = 0; // 0 global, 1 preset, 2 son
    while (fgets(line, sizeof line, f)) {
        size_t L = strlen(line);
        while (L && (line[L - 1] == '\n' || line[L - 1] == '\r')) line[--L] = 0;
        if (!strcmp(line, "[preset]")) { c.presets.emplace_back(); sect = 1; continue; }
        if (!strcmp(line, "[sound]")) { c.sounds.emplace_back(); sect = 2; continue; }
        char* eq = strchr(line, '='); if (!eq) continue;
        *eq = 0; std::string k = line, v = eq + 1;
        float fv = (float)atof(v.c_str()); int iv = atoi(v.c_str());
        if (sect == 1) {
            ReadPresetKey(c.presets.back(), k, v);
        } else if (sect == 2) {
            Sound& s = c.sounds.back();
            if (k == "name") s.name = v; else if (k == "path") s.path = v; else if (k == "volDb") s.volDb = fv; else if (k == "hotkey") s.hotkey = CleanHk(iv);
        } else {
            if (k == "micId") c.micId = v; else if (k == "outId") c.outId = v; else if (k == "monId") c.monId = v;
            else if (k == "voiceOn") c.voiceOn = iv; else if (k == "hear") c.hearMyself = iv; else if (k == "preset") c.preset = iv;
            else if (k == "musicExe") c.musicExe = v; else if (k == "musicDb") c.musicDb = fv; else if (k == "musicSat") c.musicSat = iv;
            else if (k == "musicFx") c.musicFx = iv; else if (k == "musicMuteMic") c.musicMuteMic = iv;
            else if (k == "soundsDb") c.soundsDb = fv; else if (k == "soundsMonitor") c.soundsMonitor = iv;
            else if (k == "hkVoice") c.hkVoice = CleanHk(iv); else if (k == "hkHear") c.hkHear = CleanHk(iv); else if (k == "hkMute") c.hkMute = CleanHk(iv);
            else if (k == "hkMusic") c.hkMusic = CleanHk(iv); else if (k == "hkBlast") c.hkBlast = CleanHk(iv); else if (k == "hkStop") c.hkStop = CleanHk(iv);
            else if (k == "closeToTray") c.closeToTray = iv; else if (k == "trayHintShown") c.trayHintShown = iv;
            else if (k == "voicesVer") c.voicesVer = iv;
        }
    }
    fclose(f);
    if (c.presets.empty()) ResetPresets(c);
    AddNewDefaultVoices(c);
    if (c.preset < 0 || c.preset >= (int)c.presets.size()) c.preset = 0;
    return true;
}

#ifndef CV_TEST
// ============================================================================
//  Démarrage auto + zone de notification
// ============================================================================
#define WM_TRAY (WM_APP + 10)
static HINSTANCE g_hInst = nullptr;
static UINT g_wmTaskbarCreated = 0;
static NOTIFYICONDATAW g_nid{};
static bool g_trayAdded = false, g_trayOnShown = true, g_quitRequested = false, g_startup = false;
static const wchar_t* RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* RUN_NAME = L"Camra Voice";

static std::wstring ExePath() { wchar_t b[1024]; DWORD n = GetModuleFileNameW(nullptr, b, 1024); return std::wstring(b, n); }
static bool StartupEnabled() {
    HKEY k; if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_READ, &k) != ERROR_SUCCESS) return false;
    LONG r = RegQueryValueExW(k, RUN_NAME, nullptr, nullptr, nullptr, nullptr); RegCloseKey(k); return r == ERROR_SUCCESS;
}
static void SetStartup(bool on) {
    HKEY k; if (RegCreateKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) != ERROR_SUCCESS) return;
    if (on) { std::wstring v = L"\"" + ExePath() + L"\" --silent"; RegSetValueExW(k, RUN_NAME, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t))); }
    else RegDeleteValueW(k, RUN_NAME);
    RegCloseKey(k);
}
static HICON SmallIcon(int id) { return (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(id), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0); }
static void TraySetLook(bool on) {
    g_nid.hIcon = SmallIcon(on ? 1 : 2);
    wcsncpy(g_nid.szTip, on ? L"Camra Voice - voix modifiée" : L"Camra Voice - voix normale", 127);
    g_trayOnShown = on;
}
static void TrayAdd() {
    g_nid = NOTIFYICONDATAW{}; g_nid.cbSize = sizeof g_nid; g_nid.hWnd = g_hwnd; g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP; g_nid.uCallbackMessage = WM_TRAY;
    TraySetLook(g_voiceOn.load());
    g_trayAdded = Shell_NotifyIconW(NIM_ADD, &g_nid) != FALSE;
}
static void TrayUpdate() {
    bool on = g_voiceOn.load();
    if (!g_trayAdded || on == g_trayOnShown) return;
    g_nid.uFlags = NIF_ICON | NIF_TIP; TraySetLook(on); Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}
static void TrayBalloon(const wchar_t* t, const wchar_t* x) {
    if (!g_trayAdded) return;
    NOTIFYICONDATAW n = g_nid; n.uFlags = NIF_INFO; wcsncpy(n.szInfoTitle, t, 63); wcsncpy(n.szInfo, x, 255); n.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &n);
}
static void TrayRemove() { if (g_trayAdded) Shell_NotifyIconW(NIM_DELETE, &g_nid); g_trayAdded = false; }
static void ShowMain() { ShowWindow(g_hwnd, SW_SHOW); if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE); SetForegroundWindow(g_hwnd); }
static void ShowTrayMenu() {
    POINT pt; GetCursorPos(&pt);
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 1, L"Ouvrir Camra Voice"); SetMenuDefaultItem(m, 1, FALSE);
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (g_voiceOn.load() ? MF_CHECKED : 0), 2, L"Voix modifiée");
    AppendMenuW(m, MF_STRING | (g_hear.load() ? MF_CHECKED : 0), 3, L"M'entendre");
    AppendMenuW(m, MF_STRING | (g_mute.load() ? MF_CHECKED : 0), 4, L"Micro coupé");
    AppendMenuW(m, MF_STRING | (g_musicOn.load() ? MF_CHECKED : 0), 5, L"Diffuser la musique dans le micro");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (g_startup ? MF_CHECKED : 0), 6, L"Lancer au démarrage de Windows");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 9, L"Quitter Camra Voice");
    SetForegroundWindow(g_hwnd);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, nullptr);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    switch (cmd) {
    case 1: ShowMain(); break;
    case 2: g_voiceOn = !g_voiceOn.load(); break;
    case 3: g_hear = !g_hear.load(); break;
    case 4: g_mute = !g_mute.load(); break;
    case 5: g_musicOn = !g_musicOn.load(); break;
    case 6: SetStartup(!g_startup); g_startup = StartupEnabled(); break;
    case 9: g_quitRequested = true; DestroyWindow(g_hwnd); break;
    }
}

// ============================================================================
//  DirectX 11
// ============================================================================
static ID3D11Device* g_dev = nullptr; static ID3D11DeviceContext* g_ctx = nullptr;
static IDXGISwapChain* g_swap = nullptr; static ID3D11RenderTargetView* g_rtv = nullptr;
static UINT g_resizeW = 0, g_resizeH = 0; static bool g_occluded = false;
static void CreateRT() { ID3D11Texture2D* bb = nullptr; g_swap->GetBuffer(0, IID_PPV_ARGS(&bb)); if (bb) { g_dev->CreateRenderTargetView(bb, nullptr, &g_rtv); bb->Release(); } }
static void CleanupRT() { if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; } }
static bool CreateDevice(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC sd{}; sd.BufferCount = 2; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.BufferDesc.RefreshRate = { 60, 1 };
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL fl; const D3D_FEATURE_LEVEL fls[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, fls, 2, D3D11_SDK_VERSION, &sd, &g_swap, &g_dev, &fl, &g_ctx);
    if (hr != S_OK) hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, fls, 2, D3D11_SDK_VERSION, &sd, &g_swap, &g_dev, &fl, &g_ctx);
    if (hr != S_OK) return false;
    CreateRT(); return true;
}
static void CleanupDevice() { CleanupRT(); if (g_swap) g_swap->Release(); if (g_ctx) g_ctx->Release(); if (g_dev) g_dev->Release(); }

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return true;
    { LRESULT r; if (mac::HandleNc(hWnd, msg, wParam, lParam, &r)) return r; }
    if (g_wmTaskbarCreated && msg == g_wmTaskbarCreated) { TrayAdd(); return 0; }
    switch (msg) {
    case WM_TRAY:
        if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) ShowMain();
        else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) ShowTrayMenu();
        return 0;
    case WM_CLOSE:
        if (!g_quitRequested && g_edit.closeToTray && g_trayAdded) {
            ShowWindow(hWnd, SW_HIDE);
            if (!g_edit.trayHintShown) {
                TrayBalloon(L"Camra Voice tourne toujours", L"Ta voix reste modifiée. Clic droit sur l'icône (flèche ^ en bas à droite) pour quitter.");
                g_edit.trayHintShown = true;
            }
            return 0;
        }
        break;
    case WM_SIZE: if (wParam == SIZE_MINIMIZED) return 0; g_resizeW = LOWORD(lParam); g_resizeH = HIWORD(lParam); return 0;
    case WM_GETMINMAXINFO: { auto* mm = (MINMAXINFO*)lParam; mm->ptMinTrackSize.x = 900; mm->ptMinTrackSize.y = 620; return 0; }
    case WM_SYSCOMMAND: if ((wParam & 0xfff0) == SC_KEYMENU) return 0; break;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// ============================================================================
//  Interface
// ============================================================================
static float g_scale = 1.0f;
static ImFont *g_fontBig = nullptr, *g_fontSmall = nullptr;
static int g_tab = 0;
static std::vector<DevInfo> g_mics, g_outs;
static bool g_cableFound = false;
static ULONGLONG g_lastDevScan = 0;
static int* g_capPtr = nullptr; static bool g_capWait = false; static int g_capMod = 0;
static float g_dispMic = 0, g_dispOut = 0, g_dispMus = 0;

static const ImVec4 C_ACCENT = ImVec4(0.749f, 0.353f, 0.949f, 1.0f); // violet système macOS
static const ImVec4 C_GREEN  = ImVec4(0.188f, 0.820f, 0.345f, 1.0f);
static const ImVec4 C_RED    = ImVec4(1.0f, 0.271f, 0.227f, 1.0f);
static const ImVec4 C_ORANGE = ImVec4(1.0f, 0.624f, 0.039f, 1.0f);
static const ImVec4 C_MUTED  = ImVec4(1.0f, 1.0f, 1.0f, 0.55f);

static void ApplyStyle() { mac::ApplyStyle(g_scale, C_ACCENT); }
static void SectionTitle(const char* t) { mac::Section(t); }
static bool ColoredButton(const char* label, ImVec4 col, ImVec2 size = ImVec2(0, 0)) { return mac::Pill(label, col, size); }
static bool Toggle(const char* label, bool on, ImVec4 onCol, ImVec2 size) {
    return ColoredButton(label, on ? onCol : ImVec4(0, 0, 0, 0), size);
}

// Bouton de raccourci : clic, puis touche, bouton de souris ou combinaison (Ctrl / Maj / Alt + touche).
// Échap = aucun raccourci ; clic gauche seul = annuler (il ne peut pas servir de raccourci).
static void BindVk(const char* id, int& vk, float w) {
    bool cap = g_capPtr == &vk;
    std::string lab = cap ? std::string("Touche ou combinaison... (Échap = aucun)") : HkName(vk);
    lab += "##"; lab += id;
    if (cap) { float a = 0.55f + 0.25f * sinf((float)ImGui::GetTime() * 6); ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(C_ACCENT.x * a, C_ACCENT.y * a, C_ACCENT.z * a, 1)); }
    else ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_FrameBg]);
    if (ImGui::Button(lab.c_str(), ImVec2(w, 0)) && !cap) { g_capPtr = &vk; g_capWait = true; g_capturing = true; g_capMod = 0; }
    ImGui::PopStyleColor();
    if (cap && ImGui::IsItemHovered()) ImGui::SetTooltip("Clic gauche ailleurs = annuler. Ctrl + clic gauche est possible.");
}
static void PollCapture() {
    if (!g_capPtr) return;
    bool cur[256] = {}, any = false;
    for (int vk = 1; vk < 255; vk++) {
        if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) continue;
        cur[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
        any |= cur[vk];
    }
    if (g_capWait) { if (!any) g_capWait = false; return; }   // on attend que le clic sur le bouton soit relâché
    auto stop = [] { g_capPtr = nullptr; g_capturing = false; g_capMod = 0; };
    int key = 0;
    for (int vk = 1; vk < 255 && !key; vk++) if (cur[vk] && !IsModVk(vk)) key = vk;
    const int mods = HkModsHeld(cur);
    if (key) {
        if (key == VK_ESCAPE) *g_capPtr = 0;
        else if (key != VK_LBUTTON || mods) *g_capPtr = key | mods;   // clic gauche seul : annule (valeur gardée)
        stop();
        return;
    }
    // Rien que des modificateurs : soit une touche suit (combinaison), soit on relâche (modificateur seul, ex. « Alt Gr »)
    int held = 0;
    for (int vk : { VK_RMENU, VK_LMENU, VK_LSHIFT, VK_RSHIFT, VK_RCONTROL, VK_LCONTROL }) if (cur[vk]) { held = vk; break; }
    if (held) { if (!g_capMod) g_capMod = held; }
    else if (g_capMod) { *g_capPtr = g_capMod; stop(); }
}

static void Meter(const char* label, float v, float w) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = 8 * g_scale;
    ImGui::PushFont(g_fontSmall, g_fontSmall->LegacySize);
    ImGui::TextColored(C_MUTED, "%s", label);
    ImGui::PopFont();
    p = ImGui::GetCursorScreenPos();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(255, 255, 255, 26), h);
    float db = v > 1e-5f ? 20 * log10f(v) : -100;
    float t = std::min(std::max((db + 60) / 60, 0.f), 1.f);
    ImVec4 col = db > -1 ? C_RED : (db > -9 ? C_ORANGE : C_GREEN);
    if (t > 0) dl->AddRectFilled(p, ImVec2(p.x + w * t, p.y + h), ImGui::GetColorU32(col), h);
    ImGui::Dummy(ImVec2(w, h));
}

static void RefreshDevices() {
    g_mics = ListDevices(eCapture);
    g_outs = ListDevices(eRender);
    g_cableFound = false;
    for (auto& d : g_outs) if (IsCableIn(d.name)) g_cableFound = true;
    g_lastDevScan = GetTickCount64();
}

static void DeviceCombo(const char* id, std::string& sel, const std::vector<DevInfo>& list, const char* autoLabel, bool allowNone) {
    std::string cur = autoLabel;
    if (sel == "none") cur = "Aucun";
    else if (!sel.empty()) { cur = "(débranché)"; for (auto& d : list) if (d.id == sel) cur = d.name; }
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo(id, cur.c_str())) {
        if (ImGui::Selectable(autoLabel, sel.empty())) sel = "";
        if (allowNone && ImGui::Selectable("Aucun", sel == "none")) sel = "none";
        ImGui::Separator();
        for (auto& d : list) if (ImGui::Selectable((d.name + "##" + d.id).c_str(), sel == d.id)) sel = d.id;
        ImGui::EndCombo();
    }
}

// ---------- Export / import des voix ----------
static std::string g_voiceIoMsg;
static bool g_voiceIoErr = false;
static const wchar_t* VOICE_FILTER = L"Voix Camra Voice (*.cfvoix)\0*.cfvoix\0Tous les fichiers\0*.*\0";

static void ExportVoicesDialog() {
    wchar_t file[MAX_PATH] = L"Mes voix.cfvoix";
    OPENFILENAMEW of{}; of.lStructSize = sizeof of; of.hwndOwner = g_hwnd;
    of.lpstrFilter = VOICE_FILTER; of.lpstrFile = file; of.nMaxFile = MAX_PATH; of.lpstrDefExt = L"cfvoix";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetSaveFileNameW(&of)) return;
    g_voiceIoErr = !SavePresetsFile(file, g_edit.presets);
    g_voiceIoMsg = g_voiceIoErr ? "Impossible d'écrire ce fichier." : std::to_string(g_edit.presets.size()) + " voix exportée(s).";
}
static void ImportVoicesDialog() {
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW of{}; of.lStructSize = sizeof of; of.hwndOwner = g_hwnd;
    of.lpstrFilter = VOICE_FILTER; of.lpstrFile = file; of.nMaxFile = MAX_PATH;
    of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetOpenFileNameW(&of)) return;
    size_t before = g_edit.presets.size();
    int n = ImportPresetsFile(g_edit, file);
    g_voiceIoErr = n <= 0;
    g_voiceIoMsg = n < 0 ? "Fichier illisible." : n == 0 ? "Aucune voix dans ce fichier." : std::to_string(n) + " voix ajoutée(s) (sans raccourci).";
    if (n > 0) g_preset = (int)before;
}

// ---------- Onglet VOIX ----------
static void TabVoice() {
    const float S_ = g_scale;
    float full = ImGui::GetContentRegionAvail().x;
    SectionTitle("CHOISIS UNE VOIX");
    int cols = std::max(2, (int)(full / (175 * S_)));
    float cw = (full - (cols - 1) * 8 * S_) / cols, ch = 58 * S_;
    int cur = g_preset.load();
    for (int i = 0; i <= (int)g_edit.presets.size(); i++) {
        if (i % cols) ImGui::SameLine();
        ImGui::PushID(i);
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (i == (int)g_edit.presets.size()) {
            if (ImGui::Button("+  Nouvelle voix", ImVec2(cw, ch))) {
                Preset np = g_edit.presets.empty() ? Preset{} : g_edit.presets[cur];
                np.name = "Ma voix " + std::to_string(g_edit.presets.size() + 1); np.hotkey = 0;
                g_edit.presets.push_back(np); g_preset = (int)g_edit.presets.size() - 1;
            }
            ImGui::PopID(); break;
        }
        bool sel = i == cur;
        ImGui::PushStyleColor(ImGuiCol_Button, sel ? ImVec4(0.62f, 0.36f, 1.0f, 0.30f) : ImGui::GetStyle().Colors[ImGuiCol_FrameBg]);
        if (ImGui::Button("##p", ImVec2(cw, ch))) { g_preset = i; g_voiceOn = true; }
        ImGui::PopStyleColor();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (sel) dl->AddRect(p, ImVec2(p.x + cw, p.y + ch), ImGui::GetColorU32(C_ACCENT), 6 * S_, 0, 1.5f * S_);
        dl->PushClipRect(p, ImVec2(p.x + cw - 6 * S_, p.y + ch), true);
        dl->AddText(ImVec2(p.x + 12 * S_, p.y + 9 * S_), ImGui::GetColorU32(ImGuiCol_Text), g_edit.presets[i].name.c_str());
        if (g_edit.presets[i].hotkey)
            dl->AddText(g_fontSmall, g_fontSmall->LegacySize * S_, ImVec2(p.x + 12 * S_, p.y + 33 * S_), ImGui::GetColorU32(C_MUTED), ("Raccourci : " + HkName(g_edit.presets[i].hotkey)).c_str());
        dl->PopClipRect();
        ImGui::PopID();
    }
    if (ImGui::SmallButton("Exporter mes voix...")) ExportVoicesDialog();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Fichier .cfvoix : copie de secours, autre PC, ou à partager avec tes potes");
    ImGui::SameLine();
    if (ImGui::SmallButton("Importer des voix...")) ImportVoicesDialog();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Ajoute les voix du fichier à ta liste (rien n'est remplacé)");
    if (!g_voiceIoMsg.empty()) { ImGui::SameLine(); ImGui::TextColored(g_voiceIoErr ? C_RED : C_GREEN, "%s", g_voiceIoMsg.c_str()); }
    cur = g_preset.load();
    if (cur < 0 || cur >= (int)g_edit.presets.size()) return;
    Preset& pr = g_edit.presets[cur];
    FxParams& f = pr.fx;
    ImGui::Dummy(ImVec2(0, 4 * S_));
    ImGui::Separator();
    SectionTitle("RÉGLER CETTE VOIX");
    char nb[64]; snprintf(nb, sizeof nb, "%s", pr.name.c_str());
    ImGui::SetNextItemWidth(full * 0.35f);
    if (ImGui::InputText("##pname", nb, sizeof nb)) pr.name = nb;
    ImGui::SameLine(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(C_MUTED, "Raccourci :"); ImGui::SameLine();
    BindVk("phk", pr.hotkey, 200 * S_);
    ImGui::SameLine();
    if (ImGui::Button("Réinitialiser")) { for (auto& d : DefaultPresets()) if (pr.name == d.name) f = d.fx; }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Remet les réglages d'origine (voix fournies uniquement)");
    ImGui::SameLine();
    ImGui::BeginDisabled(g_edit.presets.size() <= 1);
    if (ImGui::Button("Supprimer")) { g_edit.presets.erase(g_edit.presets.begin() + cur); g_preset = std::max(0, cur - 1); ImGui::EndDisabled(); return; }
    ImGui::EndDisabled();

    float half = (full - 16 * S_) / 2;
    auto slider = [&](const char* lab, float* v, float a, float b, const char* fmt, const char* tip = nullptr) {
        ImGui::SetNextItemWidth(half * 0.62f);
        ImGui::SliderFloat(lab, v, a, b, fmt);
        if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
    };
    ImGui::BeginChild("##c1", ImVec2(half, 0), ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoBackground);
    slider("Hauteur", &f.pitch, -12, 12, "%+.1f demi-tons", "Négatif = plus grave, positif = plus aigu");
    slider("Volume", &f.volumeDb, -20, 20, "%+.0f dB");
    float drivePct = f.drive * 100; ImGui::SetNextItemWidth(half * 0.62f);
    if (ImGui::SliderFloat("Saturation", &drivePct, 0, 100, "%.0f %%")) f.drive = drivePct / 100;
    slider("Robot", &f.robotHz, 0, 500, f.robotHz < 0.5f ? "off" : "%.0f Hz", "Modulation métallique. 0 = désactivé");
    slider("Bitcrusher", &f.crushBits, 0, 16, f.crushBits < 1 ? "off" : "%.0f bits", "Son numérique dégradé. 0 = désactivé");
    slider("Dégradation", &f.crushDown, 1, 20, "x%.0f", "Baisse la qualité (sous-échantillonnage)");
    bool gate = f.gate > 0.5f;
    bool dn = f.denoise > 0.5f;
    if (mac::Switch("Réduction de bruit IA (ventilo, clavier, souffle)", &dn)) f.denoise = dn ? 1.f : 0.f;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("RNNoise : enlève les bruits de fond en gardant ta voix. 10 ms de retard en plus.");
    if (mac::Switch("Supprimer le bruit de fond", &gate)) f.gate = gate ? 1.f : 0.f;
    ImGui::BeginDisabled(!gate); slider("Seuil", &f.gateDb, -80, -20, "%.0f dB", "Plus haut = coupe plus de bruit (et les chuchotements)"); ImGui::EndDisabled();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##c2", ImVec2(half, 0), ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoBackground);
    slider("Coupe-graves", &f.hpHz, 0, 2000, f.hpHz < 1 ? "off" : "%.0f Hz");
    slider("Coupe-aigus", &f.lpHz, 0, 8000, f.lpHz < 1 ? "off" : "%.0f Hz");
    slider("Écho", &f.echoMs, 0, 1000, f.echoMs < 1 ? "off" : "%.0f ms");
    ImGui::BeginDisabled(f.echoMs < 1);
    slider("Répétitions", &f.echoFb, 0, 0.9f, "%.2f");
    slider("Niveau écho", &f.echoMix, 0, 1, "%.2f");
    ImGui::EndDisabled();
    slider("Réverbération", &f.reverb, 0, 1, f.reverb < 0.001f ? "off" : "%.2f");
    ImGui::BeginDisabled(f.reverb < 0.001f); slider("Taille de la pièce", &f.roomSize, 0, 1, "%.2f"); ImGui::EndDisabled();
    ImGui::EndChild();

    // Réglages en pourcentage (0..1 stocké) et listes déroulantes (nombre stocké en float)
    auto pct = [&](const char* lab, float* v, const char* tip = nullptr) {
        float x = *v * 100; ImGui::SetNextItemWidth(half * 0.62f);
        if (ImGui::SliderFloat(lab, &x, 0, 100, x < 0.5f ? "off" : "%.0f %%")) *v = x / 100;
        if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
    };
    auto combo = [&](const char* lab, float* v, const char* items) {
        int i = (int)(*v + 0.5f); ImGui::SetNextItemWidth(half * 0.62f);
        if (ImGui::Combo(lab, &i, items)) *v = (float)i;
    };
    ImGui::Dummy(ImVec2(0, 6 * S_));
    ImGui::BeginChild("##c3", ImVec2(half, 0), ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoBackground);
    SectionTitle("PERSONNAGE");
    bool fo = f.formantOn > 0.5f;
    if (mac::Switch("Garder un timbre naturel", &fo)) f.formantOn = fo ? 1.f : 0.f;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Change la hauteur sans effet « hélium » : bébé, enfant, voix d'homme ou de femme");
    ImGui::BeginDisabled(!fo);
    slider("Timbre", &f.formant, -12, 12, "%+.1f", "Taille de la gorge : négatif = colosse, positif = enfant / bébé");
    ImGui::EndDisabled();
    bool wh = f.whisper > 0.5f;
    if (mac::Switch("Chuchotement", &wh)) f.whisper = wh ? 1.f : 0.f;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Ta voix devient un souffle (fantôme, secret)");
    pct("Vibrato", &f.vibrato, "La voix tremble en hauteur (vieillard, extraterrestre, sous l'eau)");
    ImGui::BeginDisabled(f.vibrato < 0.005f); slider("Vitesse vibrato", &f.vibRate, 0.5f, 12, "%.1f Hz"); ImGui::EndDisabled();
    SectionTitle("MUSIQUE");
    pct("Autotune", &f.autotune, "Corrige ta voix sur les notes justes. 100 % = effet robotique des chanteurs");
    ImGui::BeginDisabled(f.autotune < 0.005f);
    combo("Tonalité", &f.tuneKey, "Do\0Do#\0Ré\0Ré#\0Mi\0Fa\0Fa#\0Sol\0Sol#\0La\0La#\0Si\0");
    combo("Gamme", &f.tuneScale, "Toutes les notes\0Majeure\0Mineure\0");
    ImGui::EndDisabled();
    pct("Harmonies", &f.harmony, "Ajoute 2 voix qui chantent avec toi");
    ImGui::BeginDisabled(f.harmony < 0.005f);
    combo("Accord", &f.harmonyType, "Accord majeur\0Accord mineur\0Octaves (grave + aiguë)\0Quinte + octave grave\0");
    ImGui::EndDisabled();
    pct("Vocodeur", &f.vocoder, "Ta voix pilote un synthé (voix de robot musicale)");
    ImGui::BeginDisabled(f.vocoder < 0.005f); slider("Note du vocodeur", &f.vocoderHz, 50, 400, "%.0f Hz"); ImGui::EndDisabled();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##c4", ImVec2(half, 0), ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoBackground);
    SectionTitle("ÉGALISEUR");
    slider("Graves", &f.bassDb, -15, 15, "%+.0f dB");
    slider("Médiums", &f.midDb, -15, 15, "%+.0f dB");
    slider("Aigus", &f.trebleDb, -15, 15, "%+.0f dB");
    pct("Compresseur", &f.comp, "Voix plus égale et plus présente (radio, streamer)");
    SectionTitle("MODULATION");
    pct("Chorus", &f.chorus, "Voix doublée, plus large");
    pct("Flanger", &f.flanger, "Souffle d'avion à réaction");
    pct("Phaser", &f.phaser, "Son qui tourbillonne");
    ImGui::BeginDisabled(f.chorus < 0.005f && f.flanger < 0.005f && f.phaser < 0.005f);
    slider("Vitesse", &f.modRate, 0.05f, 5, "%.2f Hz"); ImGui::EndDisabled();
    pct("Tremolo", &f.tremolo, "Le volume pulse");
    ImGui::BeginDisabled(f.tremolo < 0.005f); slider("Vitesse tremolo", &f.tremRate, 0.5f, 15, "%.1f Hz"); ImGui::EndDisabled();
    SectionTitle("AMBIANCE");
    combo("Fond sonore", &f.ambience, "Aucun\0Vent\0Pluie\0Grésillement radio\0Vaisseau spatial\0Bulles sous l'eau\0");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Bruit de fond fabriqué par l'app (aucun fichier son), entendu même quand tu ne parles pas");
    ImGui::BeginDisabled(f.ambience < 0.5f); slider("Volume du fond", &f.ambienceDb, -40, 0, "%.0f dB"); ImGui::EndDisabled();
    ImGui::EndChild();
}

// ---------- Onglet MUSIQUE ----------
struct AppItem { std::string exe, title; };
static std::vector<AppItem> g_apps;
static BOOL CALLBACK EnumApp(HWND h, LPARAM lp) {
    auto* v = (std::vector<AppItem>*)lp;
    if (!IsWindowVisible(h) || GetWindow(h, GW_OWNER) || (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return TRUE;
    BOOL cloaked = FALSE; DwmGetWindowAttribute(h, 14, &cloaked, sizeof cloaked); if (cloaked) return TRUE;
    wchar_t t[200]; if (GetWindowTextW(h, t, 200) <= 0) return TRUE;
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid); if (pid == GetCurrentProcessId()) return TRUE;
    std::string exe;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{}; pe.dwSize = sizeof pe;
        for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) if (pe.th32ProcessID == pid) { exe = Lower(W2U(pe.szExeFile)); break; }
        CloseHandle(snap);
    }
    if (exe.empty() || exe == "explorer.exe" || exe == "applicationframehost.exe" || exe == "textinputhost.exe") return TRUE;
    for (auto& a : *v) if (a.exe == exe) return TRUE;
    v->push_back({ exe, W2U(t) });
    return TRUE;
}
static void ScanApps() { g_apps.clear(); EnumWindows(EnumApp, (LPARAM)&g_apps); }

static void TabMusic() {
    const float S_ = g_scale;
    float full = ImGui::GetContentRegionAvail().x;
    bool on = g_musicOn.load();
    std::string lab = on ? "DIFFUSION DANS LE MICRO : ON" : "DIFFUSION DANS LE MICRO : OFF";
    if (g_edit.hkMusic) lab += "   (" + HkName(g_edit.hkMusic) + ")";
    if (Toggle(lab.c_str(), on, ImVec4(0.75f, 0.25f, 0.55f, 1), ImVec2(full, 54 * S_))) g_musicOn = !on;
    ImGui::TextColored(C_MUTED, "Le son du programme choisi part dans ton micro : tes potes l'entendent dans la vocale. Toi, tu l'entends normalement.");
    ImGui::Dummy(ImVec2(0, 4 * S_));

    SectionTitle("PROGRAMME DIFFUSÉ");
    ImGui::SetNextItemWidth(full * 0.6f);
    if (ImGui::BeginCombo("##app", g_edit.musicExe.empty() ? "(aucun)" : g_edit.musicExe.c_str())) {
        if (ImGui::IsWindowAppearing()) ScanApps();
        bool hasSpotify = false; for (auto& a : g_apps) if (a.exe == "spotify.exe") hasSpotify = true;
        if (!hasSpotify && ImGui::Selectable("spotify.exe   (Spotify)", g_edit.musicExe == "spotify.exe")) g_edit.musicExe = "spotify.exe";
        for (auto& a : g_apps) {
            std::string l = a.exe + "   " + a.title;
            if (l.size() > 90) l = l.substr(0, 90) + "...";
            if (ImGui::Selectable((l + "##" + a.exe).c_str(), g_edit.musicExe == a.exe)) g_edit.musicExe = a.exe;
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    static char manual[96] = "";
    ImGui::SetNextItemWidth(full * 0.25f);
    if (ImGui::InputTextWithHint("##man", "autre .exe", manual, sizeof manual, ImGuiInputTextFlags_EnterReturnsTrue) && manual[0]) {
        std::string e = Lower(manual); if (e.size() < 4 || e.substr(e.size() - 4) != ".exe") e += ".exe";
        g_edit.musicExe = e; manual[0] = 0;
    }
    std::string st = GetStatus(g_stMusic);
    ImGui::TextColored(st.find("capturé") != std::string::npos ? C_GREEN : C_ORANGE, "%s", st.c_str());
    Meter("Niveau du son capturé", g_dispMus, full * 0.6f);
    ImGui::Dummy(ImVec2(0, 4 * S_));

    SectionTitle("SON");
    ImGui::SetNextItemWidth(full * 0.5f);
    ImGui::SliderFloat("Volume dans le micro", &g_edit.musicDb, -24, 24, "%+.0f dB");
    mac::Switch("Mode saturé : son énorme, très fort et saturé", &g_edit.musicSat);
    mac::Switch("Appliquer aussi l'effet de voix à la musique", &g_edit.musicFx);
    mac::Switch("Couper mon micro pendant la diffusion", &g_edit.musicMuteMic);
    ImGui::Dummy(ImVec2(0, 6 * S_));
    SectionTitle("ASTUCE");
    ImGui::TextWrapped("Dans l'onglet Raccourcis, mets une touche sur « Diffuser la musique » pour l'activer en pleine partie, "
                       "et une touche « BLAST » : tant que tu la maintiens, tout ce qui part dans le micro (voix, musique, sons) est saturé au maximum.");
}

// ---------- Onglet SOUNDBOARD ----------
static void AddSoundsDialog() {
    std::vector<wchar_t> buf(32768, 0);
    OPENFILENAMEW of{}; of.lStructSize = sizeof of; of.hwndOwner = g_hwnd;
    of.lpstrFilter = L"Sons (mp3, wav, m4a, ogg, flac, wma)\0*.mp3;*.wav;*.m4a;*.aac;*.ogg;*.flac;*.wma;*.mp4\0Tous les fichiers\0*.*\0";
    of.lpstrFile = buf.data(); of.nMaxFile = (DWORD)buf.size();
    of.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&of)) return;
    std::wstring dir = buf.data();
    const wchar_t* p = buf.data() + dir.size() + 1;
    std::vector<std::wstring> files;
    if (!*p) files.push_back(dir);
    else for (; *p; p += wcslen(p) + 1) files.push_back(dir + L"\\" + p);
    for (auto& w : files) {
        Sound s; s.path = W2U(w.c_str());
        size_t a = s.path.find_last_of("\\/"), b = s.path.find_last_of('.');
        s.name = s.path.substr(a + 1, (b != std::string::npos && b > a) ? b - a - 1 : std::string::npos);
        g_edit.sounds.push_back(s);
        GetSound(s.path);
    }
}

static void TabSounds() {
    const float S_ = g_scale;
    float full = ImGui::GetContentRegionAvail().x;
    if (ColoredButton("+  Ajouter des sons...", C_ACCENT, ImVec2(220 * S_, 38 * S_))) AddSoundsDialog();
    ImGui::SameLine();
    if (ImGui::Button("Tout arrêter", ImVec2(140 * S_, 38 * S_))) StopSounds();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(160 * S_);
    ImGui::SliderFloat("Volume général", &g_edit.soundsDb, -24, 24, "%+.0f dB");
    mac::Switch("Entendre les sons dans mon casque", &g_edit.soundsMonitor);
    ImGui::Separator();
    if (g_edit.sounds.empty()) { ImGui::TextColored(C_MUTED, "Aucun son. Ajoute des mp3 / wav : ils partiront dans la vocale, avec un raccourci si tu veux."); return; }
    int del = -1;
    if (ImGui::BeginTable("##snd", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 70 * S_);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 80 * S_);
        ImGui::TableSetupColumn("Nom", ImGuiTableColumnFlags_WidthStretch, 3);
        ImGui::TableSetupColumn("Volume", ImGuiTableColumnFlags_WidthStretch, 2);
        ImGui::TableSetupColumn("Raccourci", ImGuiTableColumnFlags_WidthStretch, 2);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 40 * S_);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (int i = 0; i < (int)g_edit.sounds.size(); i++) {
            Sound& s = g_edit.sounds[i];
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            auto sd = GetSound(s.path);
            int stt = sd->state.load();
            ImGui::BeginDisabled(stt == 2);
            if (ColoredButton(stt == 0 ? "..." : "Jouer", C_ACCENT, ImVec2(-1, 0))) PlaySound_(s.path, s.volDb);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Dans la vocale (et ton casque si l'option est cochée)");
            ImGui::TableNextColumn();
            if (ImGui::Button("Écouter", ImVec2(-1, 0))) PlaySound_(s.path, s.volDb, true);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Aperçu dans ton casque seulement : personne ne l'entend dans la vocale");
            ImGui::EndDisabled();
            ImGui::TableNextColumn();
            char nb[128]; snprintf(nb, sizeof nb, "%s", s.name.c_str());
            ImGui::SetNextItemWidth(-1);
            if (ImGui::InputText("##n", nb, sizeof nb)) s.name = nb;
            if (stt == 2 && ImGui::IsItemHovered()) ImGui::SetTooltip("%s : %s", sd->err.c_str(), s.path.c_str());
            else if (stt == 1 && sd->truncated && ImGui::IsItemHovered()) ImGui::SetTooltip("%s\nPlus de 3 min : seules les 3 premières minutes sont jouées.", s.path.c_str());
            else if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", s.path.c_str());
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            ImGui::SliderFloat("##v", &s.volDb, -24, 24, "%+.0f dB");
            ImGui::TableNextColumn();
            BindVk("hk", s.hotkey, -1);
            ImGui::TableNextColumn();
            if (ImGui::Button("X", ImVec2(-1, 0))) del = i;
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (del >= 0) g_edit.sounds.erase(g_edit.sounds.begin() + del);
    (void)full;
}

// ---------- Onglet AUDIO ----------
static void TabAudio() {
    const float S_ = g_scale;
    float full = ImGui::GetContentRegionAvail().x;
    if (GetTickCount64() - g_lastDevScan > 3000) RefreshDevices();

    ImGui::BeginChild("##cable", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    if (g_cableFound) {
        ImGui::TextColored(C_GREEN, "VB-Cable est installé.");
        ImGui::TextWrapped("Dans Fortnite : Réglages > Audio > Chat vocal > Périphérique d'entrée = « CABLE Output (VB-Audio Virtual Cable) ». "
                           "Pareil dans Discord : Paramètres > Voix et vidéo > Périphérique d'entrée.");
    } else {
        ImGui::TextColored(C_ORANGE, "VB-Cable n'est pas installé : sans lui, le jeu ne peut pas recevoir ta voix modifiée.");
        ImGui::TextWrapped("C'est un câble audio virtuel gratuit (c'est ce que fait Voicemod en interne). "
                           "Télécharge-le, décompresse, clic droit sur VBCABLE_Setup_x64.exe > Exécuter en tant qu'administrateur > Install Driver, puis redémarre le PC.");
        if (ColoredButton("Télécharger VB-Cable (gratuit)", C_ACCENT, ImVec2(280 * S_, 36 * S_)))
            ShellExecuteW(nullptr, L"open", L"https://vb-audio.com/Cable/", nullptr, nullptr, SW_SHOWNORMAL);
    }
    ImGui::EndChild();
    ImGui::Dummy(ImVec2(0, 4 * S_));

    SectionTitle("MON VRAI MICRO");
    DeviceCombo("##mic", g_edit.micId, g_mics, "Automatique (micro par défaut de Windows)", false);
    ImGui::TextColored(C_MUTED, "%s", GetStatus(g_stMic).c_str());
    SectionTitle("SORTIE VERS LE JEU / DISCORD");
    DeviceCombo("##out", g_edit.outId, g_outs, "Automatique (CABLE Input)", false);
    { std::string s = GetStatus(g_stOut); ImGui::TextColored(s.rfind("Envoyé", 0) == 0 ? C_GREEN : C_ORANGE, "%s", s.c_str()); }
    SectionTitle("RETOUR DANS MON CASQUE (pour m'entendre et entendre les sons)");
    DeviceCombo("##mon", g_edit.monId, g_outs, "Automatique (sortie par défaut de Windows)", true);
    ImGui::TextColored(C_MUTED, "%s", GetStatus(g_stMon).c_str());
    if (ImGui::Button("Actualiser la liste")) RefreshDevices();
    ImGui::SameLine();
    if (ImGui::Button("Ouvrir les réglages son de Windows")) ShellExecuteW(nullptr, L"open", L"control.exe", L"mmsys.cpl", nullptr, SW_SHOWNORMAL);
    ImGui::Dummy(ImVec2(0, 4 * S_));

    SectionTitle("DÉMARRAGE");
    bool st = g_startup;
    if (mac::Switch("Lancer Camra Voice au démarrage de Windows (en silence, dans la zone de notification)", &st)) { SetStartup(st); g_startup = StartupEnabled(); }
    mac::Switch("La croix rouge réduit dans la zone de notification (au lieu de quitter)", &g_edit.closeToTray);
    (void)full;
}

// ---------- Onglet RACCOURCIS ----------
static void TabKeys() {
    const float S_ = g_scale;
    auto row = [&](const char* lab, const char* id, int& vk, const char* help) {
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s", lab);
        ImGui::SameLine(250 * S_);
        BindVk(id, vk, 200 * S_);
        ImGui::SameLine();
        ImGui::TextColored(C_MUTED, "%s", help);
    };
    SectionTitle("RACCOURCIS GLOBAUX (marchent aussi en jeu)");
    row("Voix modifiée on/off", "k1", g_edit.hkVoice, "");
    row("M'entendre on/off", "k2", g_edit.hkHear, "");
    row("Couper / rétablir le micro", "k3", g_edit.hkMute, "");
    row("Diffuser la musique on/off", "k4", g_edit.hkMusic, "programme choisi dans l'onglet Musique");
    row("BLAST (maintenir)", "k5", g_edit.hkBlast, "tout saturé à fond tant que tu restes appuyé");
    row("Arrêter tous les sons", "k6", g_edit.hkStop, "");
    ImGui::Dummy(ImVec2(0, 6 * S_));
    ImGui::TextColored(C_MUTED, "Chaque voix (onglet Voix) et chaque son (onglet Soundboard) peut aussi avoir son propre raccourci.\n"
                                "Combinaisons possibles : maintiens Ctrl, Maj ou Alt puis appuie sur la touche (ex. Ctrl + G).\n"
                                "Évite les touches que tu utilises en jeu. Si le jeu tourne en administrateur, lance Camra Voice en administrateur aussi.");
}

static void DrawUI() {
    const float S_ = g_scale;
    ImGuiViewport* vp = ImGui::GetMainViewport();
    const float sideW = 236 * S_, titleH = mac::TitleH * S_;
    mac::HitRects.clear();
    mac::SidebarW = sideW;
    static const mac::Blob blobs[4] = {
        { 0.12f, 0.18f, 0.45f, ImVec4(0.75f, 0.35f, 0.95f, 0.9f) },
        { 0.88f, 0.15f, 0.40f, ImVec4(1.00f, 0.22f, 0.37f, 0.6f) },
        { 0.70f, 0.95f, 0.50f, ImVec4(0.04f, 0.52f, 1.00f, 0.7f) },
        { 0.10f, 0.92f, 0.35f, ImVec4(0.35f, 0.34f, 0.84f, 0.6f) },
    };
    mac::Background(ImVec4(0.07f, 0.06f, 0.10f, 1), ImVec4(0.10f, 0.07f, 0.13f, 1), blobs, 4);

    ImGui::SetNextWindowPos(vp->WorkPos); ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();
    mac::TrafficLights(g_hwnd, ImVec2(vp->Pos.x + 22 * S_, vp->Pos.y + 26 * S_));

    // ---------- Barre latérale bord à bord ----------
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12 * S_, 0));
    ImGui::BeginChild("##nav", ImVec2(sideW, 0), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar();
    ImGui::Dummy(ImVec2(0, titleH));
    struct Nav { const char* name; unsigned int icon; ImVec4 tint; };
    const Nav tabs[] = {
        { "Voix", 0xE720, mac::Purple },
        { "Musique dans le micro", 0xE8D6, mac::Pink },
        { "Soundboard", 0xE768, mac::Orange },
        { "Audio & Fortnite", 0xE767, mac::Accent.x > 0.5f ? ImVec4(0.039f, 0.518f, 1.0f, 1) : mac::Accent },
        { "Raccourcis", 0xE765, mac::Gray },
    };
    for (int i = 0; i < 5; i++) {
        const char* badge = nullptr;
        char nb[16];
        if (i == 1 && g_musicOn.load()) badge = "ON";
        if (i == 2 && g_playingCount.load()) { snprintf(nb, sizeof nb, "%d", g_playingCount.load()); badge = nb; }
        if (i == 3 && !g_cableFound) badge = "!";
        if (mac::SidebarItem(tabs[i].name, tabs[i].icon, tabs[i].tint, g_tab == i, badge)) g_tab = i;
        ImGui::Dummy(ImVec2(0, 1 * S_));
    }
    // bas de la barre latérale : vumètres + état
    float mw = ImGui::GetContentRegionAvail().x;
    bool update = camra::Updates().Available();
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - (update ? 192 : 150) * S_);
    if (update) {   // nouvelle version publiée : Installer -> Téléchargement -> Redémarrer
        camra::UpdateButton(mw, 30 * S_, C_ACCENT, "Camra-Voice.exe", "Camra-Voice-Setup.exe",
                            [] { g_quitRequested = true; DestroyWindow(g_hwnd); });
        ImGui::Dummy(ImVec2(0, 4 * S_));
    }
    Meter("Mon micro", g_dispMic, mw);
    Meter("Envoyé au jeu", g_dispOut, mw);
    ImGui::Dummy(ImVec2(0, 2 * S_));
    ImGui::PushFont(g_fontSmall, g_fontSmall->LegacySize);
    ImGui::TextColored(C_MUTED, "Voix : %s", (g_preset.load() < (int)g_edit.presets.size()) ? g_edit.presets[g_preset.load()].name.c_str() : "-");
    if (g_blast.load()) ImGui::TextColored(C_RED, "BLAST en cours");
    else if (!g_cableFound) ImGui::TextColored(C_ORANGE, "VB-Cable manquant");
    else if (g_musicOn.load()) ImGui::TextColored(mac::Pink, "Musique diffusée");
    else ImGui::TextColored(C_GREEN, "Prêt");
    ImGui::PopFont();
    ImGui::EndChild();
    ImGui::SameLine(0, 0);

    // ---------- Contenu : barre d'outils unifiée + page ----------
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22 * S_, 0));
    ImGui::BeginChild("##content", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar();
    {
        float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
        float rowY = (titleH - ImGui::GetFrameHeight()) * 0.5f;
        ImGui::SetCursorPosY(rowY - 3 * S_);
        ImGui::PushFont(g_fontBig, g_fontBig->LegacySize);
        ImGui::TextUnformatted(tabs[g_tab].name);
        ImGui::PopFont();
        bool von = g_voiceOn.load(), hear = g_hear.load(), micOn = !g_mute.load();
        float sw = ImGui::GetFrameHeight() * 0.78f * 1.72f + 9 * S_;
        float total = sw * 3 + ImGui::CalcTextSize("Voix modifiée").x + ImGui::CalcTextSize("M'entendre").x + ImGui::CalcTextSize("Micro").x + 2 * 22 * S_;
        ImGui::SameLine(right - total);
        ImGui::SetCursorPosY(rowY);
        if (mac::Switch("Voix modifiée", &von)) g_voiceOn = von;
        mac::Hit();
        ImGui::SameLine(0, 22 * S_); ImGui::SetCursorPosY(rowY);
        if (mac::Switch("M'entendre", &hear)) g_hear = hear;
        mac::Hit();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Entendre ta voix modifiée dans ton casque");
        ImGui::SameLine(0, 22 * S_); ImGui::SetCursorPosY(rowY);
        if (mac::Switch("Micro", &micOn)) g_mute = !micOn;
        mac::Hit();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Désactivé = micro coupé (la musique et les sons passent toujours)");
        ImGui::SetCursorPosY(titleH);
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20 * S_, 18 * S_));
    ImGui::BeginChild("##page", ImVec2(0, -16 * S_), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    switch (g_tab) { case 0: TabVoice(); break; case 1: TabMusic(); break; case 2: TabSounds(); break; case 3: TabAudio(); break; case 4: TabKeys(); break; }
    ImGui::EndChild();
    mac::GlassSheen();
    ImGui::EndChild(); // ##content
    ImGui::End();
}

// ============================================================================
//  main
// ============================================================================
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    g_hInst = hInst;
    const bool silent = wcsstr(GetCommandLineW(), L"--silent") != nullptr;
    {   // Appels de l'installateur : sauvegarde / restauration des périphériques audio par défaut
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argv && argc >= 3 && !wcscmp(argv[1], L"--save-audio-defaults")) return SaveAudioDefaults(argv[2]);
        if (argv && argc >= 3 && !wcscmp(argv[1], L"--restore-audio-defaults")) return RestoreAudioDefaults(argv[2]);
    }
    HANDLE mtx = CreateMutexW(nullptr, TRUE, L"CamraVoice_SingleInstance_Mutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(L"CamraVoiceWnd", nullptr);
        if (other && !silent) { ShowWindow(other, SW_SHOW); ShowWindow(other, SW_RESTORE); SetForegroundWindow(other); }
        return 0;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    MfInit();             // soundboard (absent sur Windows N sans Media Feature Pack : l'app marche quand même)
    StartDeviceWatch();   // suit les changements de micro / sortie par défaut

    if (!LoadConfig(g_edit)) ResetPresets(g_edit);
    g_voiceOn = g_edit.voiceOn; g_hear = g_edit.hearMyself; g_preset = g_edit.preset;
    PublishCfg(g_edit);
    for (auto& s : g_edit.sounds) GetSound(s.path);
    g_startup = StartupEnabled();
    if (g_startup) SetStartup(true);
    RefreshDevices();

    std::thread tMic(MicThread), tMusic(MusicThread), tMix(MixerThread), tKeys(HotkeyThread);

    ImGui_ImplWin32_EnableDpiAwareness();
    g_scale = std::max(1.0f, ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY)));
    WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, WndProc, 0, 0, hInst, LoadIconW(hInst, MAKEINTRESOURCEW(1)), LoadCursorW(nullptr, IDC_ARROW),
                       nullptr, nullptr, L"CamraVoiceWnd", LoadIconW(hInst, MAKEINTRESOURCEW(1)) };
    RegisterClassExW(&wc);
    int W = (int)(1180 * g_scale), H = (int)(780 * g_scale);
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    W = std::min(W, (int)(wa.right - wa.left)); H = std::min(H, (int)(wa.bottom - wa.top));
    g_hwnd = CreateWindowW(wc.lpszClassName, L"Camra Voice", WS_OVERLAPPEDWINDOW, wa.left + ((wa.right - wa.left) - W) / 2,
                           wa.top + ((wa.bottom - wa.top) - H) / 2, W, H, nullptr, nullptr, hInst, nullptr);
    mac::SetupWindow(g_hwnd); // fenêtre sans cadre Windows, coins arrondis, ombre
    if (!CreateDevice(g_hwnd)) { MessageBoxW(nullptr, L"Impossible d'initialiser DirectX 11.", L"Camra Voice", MB_ICONERROR); return 1; }
    g_wmTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    TrayAdd();
    if (!silent || !g_trayAdded) { ShowWindow(g_hwnd, SW_SHOWDEFAULT); UpdateWindow(g_hwnd); }
    camra::Updates().Start("camraa/voicemod");   // nouvelle version ? (après 15 s, puis toutes les 6 h)

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ApplyStyle();
    ImGui::GetStyle().FontScaleDpi = g_scale;
    ImFont* regular = mac::LoadFonts(16.0f, &g_fontSmall, &g_fontBig);
    ImGui::GetStyle().FontSizeBase = regular->LegacySize;
    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_dev, g_ctx);

    VConfig published = g_edit;
    bool dirty = false; ULONGLONG lastChange = 0;
    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); if (msg.message == WM_QUIT) done = true; }
        if (done) break;

        g_edit.voiceOn = g_voiceOn.load(); g_edit.hearMyself = g_hear.load(); g_edit.preset = g_preset.load();
        g_edit.micMuted = g_mute.load(); g_edit.musicOn = g_musicOn.load();
        if (!(g_edit == published)) {
            if (!(g_edit.sounds == published.sounds)) PruneSounds(g_edit.sounds);   // libère la mémoire des sons retirés
            published = g_edit; PublishCfg(published);
            dirty = true; lastChange = GetTickCount64();
        }
        if (dirty && GetTickCount64() - lastChange > 700) { SaveConfig(published); dirty = false; }
        TrayUpdate();
        PollCapture();

        float m = g_lvlMic.exchange(0), o = g_lvlOut.exchange(0), mu = g_lvlMusic.exchange(0);
        g_dispMic = std::max(m, g_dispMic * 0.85f); g_dispOut = std::max(o, g_dispOut * 0.85f); g_dispMus = std::max(mu, g_dispMus * 0.85f);

        if (!IsWindowVisible(g_hwnd) || IsIconic(g_hwnd) || (g_occluded && g_swap->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED)) {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
            continue;
        }
        g_occluded = false;
        if (g_resizeW && g_resizeH) { CleanupRT(); g_swap->ResizeBuffers(0, g_resizeW, g_resizeH, DXGI_FORMAT_UNKNOWN, 0); g_resizeW = g_resizeH = 0; CreateRT(); }
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
        DrawUI();
        ImGui::Render();
        const float clear[4] = { 0.067f, 0.063f, 0.086f, 1.0f };
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_ctx->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_occluded = g_swap->Present(1, 0) == DXGI_STATUS_OCCLUDED;
        if (GetForegroundWindow() != g_hwnd) MsgWaitForMultipleObjects(0, nullptr, FALSE, 40, QS_ALLINPUT);
    }

    g_edit.voiceOn = g_voiceOn.load(); g_edit.hearMyself = g_hear.load(); g_edit.preset = g_preset.load();
    SaveConfig(g_edit);
    TrayRemove();
    camra::Updates().Stop();
    g_quit = true;
    tMic.join(); tMusic.join(); tMix.join(); tKeys.join();
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    CleanupDevice();
    StopDeviceWatch();
    MfShutdown();         // attend d'abord la fin des décodages de sons en cours
    if (mtx) CloseHandle(mtx);
    camra::Updates().FinishAtExit();   // mise à jour prête : relance la nouvelle version
    return 0;
}
#endif
