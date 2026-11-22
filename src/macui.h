// macui.h - habillage façon macOS 27 (Liquid Glass) pour Dear ImGui sous Windows
// Fenêtre sans cadre Windows, pastilles rouge/jaune/vert, barre latérale bord à bord,
// panneaux en verre, interrupteurs, bleu système, coins arrondis.
#pragma once
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <cmath>
#include <vector>
#include <cstring>
#include <cfloat>
#include <string>
#include "imgui.h"

namespace mac {

inline float S = 1.0f;                 // échelle DPI
inline float TitleH = 52.0f;           // hauteur de la bande de titre (avant échelle)
inline float SidebarW = 0.0f;          // largeur de la barre latérale (pixels réels), pour le fond
inline ImFont* IconFont = nullptr;     // Segoe Fluent Icons / MDL2
inline ImFont* TitleFont = nullptr;    // titre semi-gras
inline ImFont* SmallFont = nullptr;

inline ImVec4 Accent = ImVec4(0.039f, 0.518f, 1.0f, 1.0f);      // bleu système #0A84FF
inline const ImVec4 Red    = ImVec4(1.00f, 0.271f, 0.227f, 1);  // #FF453A
inline const ImVec4 Orange = ImVec4(1.00f, 0.624f, 0.039f, 1);  // #FF9F0A
inline const ImVec4 Green  = ImVec4(0.188f, 0.820f, 0.345f, 1); // #30D158
inline const ImVec4 Purple = ImVec4(0.749f, 0.353f, 0.949f, 1); // #BF5AF2
inline const ImVec4 Pink   = ImVec4(1.00f, 0.216f, 0.373f, 1);  // #FF375F
inline const ImVec4 Teal   = ImVec4(0.251f, 0.784f, 0.878f, 1); // #40C8E0
inline const ImVec4 Gray   = ImVec4(0.557f, 0.557f, 0.576f, 1); // #8E8E93
inline const ImVec4 Label2 = ImVec4(1, 1, 1, 0.55f);            // texte secondaire
inline const ImVec4 Label3 = ImVec4(1, 1, 1, 0.32f);

struct Rect { float x0, y0, x1, y1; };
inline std::vector<Rect> HitRects;     // zones cliquables dans la bande de titre (coordonnées client)

inline ImVec4 Mix(ImVec4 a, ImVec4 b, float t) { return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t); }
inline ImVec4 WithA(ImVec4 c, float a) { return ImVec4(c.x, c.y, c.z, a); }
inline ImU32 Col(ImVec4 c) { return ImGui::GetColorU32(c); }

// ---------------------------------------------------------------------------
//  Thème
// ---------------------------------------------------------------------------
inline void ApplyStyle(float scale, ImVec4 accent) {
    S = scale; Accent = accent;
    ImGuiStyle& st = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    st.WindowPadding = ImVec2(18, 16); st.FramePadding = ImVec2(12, 7); st.ItemSpacing = ImVec2(10, 9);
    st.ItemInnerSpacing = ImVec2(8, 6); st.CellPadding = ImVec2(8, 6);
    st.WindowRounding = 0; st.ChildRounding = 16; st.FrameRounding = 9; st.PopupRounding = 14;
    st.GrabRounding = 99; st.ScrollbarRounding = 99; st.TabRounding = 9;
    st.ScrollbarSize = 10; st.GrabMinSize = 16;
    st.WindowBorderSize = 0; st.ChildBorderSize = 1; st.PopupBorderSize = 1; st.FrameBorderSize = 0;
    st.SelectableTextAlign = ImVec2(0, 0.5f);
    ImVec4* c = st.Colors;
    const ImVec4 W = ImVec4(1, 1, 1, 1);
    c[ImGuiCol_Text]                 = WithA(W, 0.92f);
    c[ImGuiCol_TextDisabled]         = Label3;
    c[ImGuiCol_WindowBg]             = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ChildBg]              = WithA(W, 0.055f);
    c[ImGuiCol_PopupBg]              = ImVec4(0.115f, 0.115f, 0.135f, 0.97f);
    c[ImGuiCol_Border]               = WithA(W, 0.10f);
    c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg]              = WithA(W, 0.075f);
    c[ImGuiCol_FrameBgHovered]       = WithA(W, 0.11f);
    c[ImGuiCol_FrameBgActive]        = WithA(W, 0.15f);
    c[ImGuiCol_Button]               = WithA(W, 0.10f);
    c[ImGuiCol_ButtonHovered]        = WithA(W, 0.16f);
    c[ImGuiCol_ButtonActive]         = WithA(W, 0.22f);
    c[ImGuiCol_Header]               = WithA(accent, 0.85f);
    c[ImGuiCol_HeaderHovered]        = WithA(W, 0.08f);
    c[ImGuiCol_HeaderActive]         = WithA(accent, 0.95f);
    c[ImGuiCol_SliderGrab]           = WithA(W, 0.95f);
    c[ImGuiCol_SliderGrabActive]     = W;
    c[ImGuiCol_CheckMark]            = W;
    c[ImGuiCol_Separator]            = WithA(W, 0.09f);
    c[ImGuiCol_SeparatorHovered]     = WithA(accent, 0.6f);
    c[ImGuiCol_SeparatorActive]      = accent;
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab]        = WithA(W, 0.16f);
    c[ImGuiCol_ScrollbarGrabHovered] = WithA(W, 0.26f);
    c[ImGuiCol_ScrollbarGrabActive]  = WithA(W, 0.34f);
    c[ImGuiCol_TableHeaderBg]        = WithA(W, 0.06f);
    c[ImGuiCol_TableRowBg]           = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt]        = WithA(W, 0.03f);
    c[ImGuiCol_TableBorderLight]     = WithA(W, 0.06f);
    c[ImGuiCol_TableBorderStrong]    = WithA(W, 0.10f);
    c[ImGuiCol_ModalWindowDimBg]     = ImVec4(0, 0, 0, 0.45f);
    c[ImGuiCol_TextSelectedBg]       = WithA(accent, 0.40f);
    c[ImGuiCol_NavCursor]            = accent;
    st.ScaleAllSizes(scale);
}

// ---------------------------------------------------------------------------
//  Fond « verre » : dégradé + grandes taches de couleur floutées (fond d'écran)
// ---------------------------------------------------------------------------
struct Blob { float x, y, r; ImVec4 c; };
inline void Background(ImVec4 top, ImVec4 bottom, const Blob* blobs, int n) {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImVec2 a = vp->Pos, b = ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
    float W = vp->Size.x, H = vp->Size.y, M = W > H ? W : H;
    dl->AddRectFilledMultiColor(a, b, ImGui::GetColorU32(top), ImGui::GetColorU32(top), ImGui::GetColorU32(bottom), ImGui::GetColorU32(bottom));
    float t = (float)ImGui::GetTime();
    for (int i = 0; i < n; i++) {
        const Blob& bl = blobs[i];
        float cx = a.x + W * (bl.x + 0.025f * sinf(t * 0.11f + i * 1.7f));
        float cy = a.y + H * (bl.y + 0.025f * cosf(t * 0.09f + i * 2.3f));
        float R = M * bl.r;
        const int L = 26;
        for (int k = 0; k < L; k++) {   // cercles concentriques à faible opacité = tache floue
            float f = 1.0f - (float)k / L;
            dl->AddCircleFilled(ImVec2(cx, cy), R * f, ImGui::GetColorU32(WithA(bl.c, bl.c.w * 0.055f)), 64);
        }
    }
    // voile sombre pour la lisibilité (macOS 27 : meilleur contraste)
    dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 70));
    // barre latérale bord à bord : verre plus opaque
    if (SidebarW > 0) {
        dl->AddRectFilled(a, ImVec2(a.x + SidebarW, b.y), IM_COL32(255, 255, 255, 14));
        dl->AddRectFilled(a, ImVec2(a.x + SidebarW, b.y), IM_COL32(10, 10, 14, 70));
        dl->AddLine(ImVec2(a.x + SidebarW, a.y), ImVec2(a.x + SidebarW, b.y), IM_COL32(255, 255, 255, 22), 1.0f);
    }
}

// Reflet clair en haut du dernier panneau (effet verre)
inline void GlassSheen() {
    ImVec2 p0 = ImGui::GetItemRectMin(), p1 = ImGui::GetItemRectMax();
    float r = ImGui::GetStyle().ChildRounding;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddLine(ImVec2(p0.x + r, p0.y + 0.5f), ImVec2(p1.x - r, p0.y + 0.5f), IM_COL32(255, 255, 255, 40), 1.0f);
}

// ---------------------------------------------------------------------------
//  Widgets
// ---------------------------------------------------------------------------
inline void Hit() {   // enregistre le dernier élément comme cliquable dans la bande de titre
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    HitRects.push_back({ a.x, a.y, b.x, b.y });
}

// Bouton « pilule » (capsule). col.w == 0 -> bouton verre neutre
inline bool Pill(const char* label, ImVec4 col, ImVec2 size = ImVec2(0, 0)) {
    float h = size.y > 0 ? size.y : ImGui::GetFrameHeight();
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, h * 0.5f);
    bool neutral = col.w <= 0.001f;
    if (!neutral) {
        ImGui::PushStyleColor(ImGuiCol_Button, col);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Mix(col, ImVec4(1, 1, 1, 1), 0.12f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, Mix(col, ImVec4(0, 0, 0, 1), 0.15f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
    }
    bool r = ImGui::Button(label, size);
    if (!neutral) ImGui::PopStyleColor(4);
    ImGui::PopStyleVar();
    return r;
}

// Interrupteur façon Mac (remplace les cases à cocher). Clic sur le texte = bascule aussi.
inline bool Switch(const char* label, bool* v) {
    ImGui::PushID(label);
    ImGui::BeginGroup();
    float fh = ImGui::GetFrameHeight();
    float h = fh * 0.78f, w = h * 1.72f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton("##sw", ImVec2(w, fh));
    bool hov = ImGui::IsItemHovered();
    ImGuiID id = ImGui::GetItemID();
    const char* end = strstr(label, "##");
    size_t len = end ? (size_t)(end - label) : strlen(label);
    if (len) {
        ImGui::SameLine(0, 9 * S);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label, label + len);
        if (ImGui::IsItemClicked()) pressed = true;
        if (ImGui::IsItemHovered()) hov = true;
    }
    if (pressed) *v = !*v;
    ImGuiStorage* stg = ImGui::GetStateStorage();
    float target = *v ? 1.f : 0.f;
    float t = stg->GetFloat(id, target);
    float k = ImGui::GetIO().DeltaTime * 14.f; if (k > 1) k = 1;
    t += (target - t) * k;
    stg->SetFloat(id, t);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float y = p.y + (fh - h) * 0.5f;
    ImVec4 off = ImVec4(1, 1, 1, hov ? 0.20f : 0.15f);
    dl->AddRectFilled(ImVec2(p.x, y), ImVec2(p.x + w, y + h), Col(Mix(off, Green, t)), h * 0.5f);
    float r = h * 0.5f - 2 * S;
    float cx = p.x + h * 0.5f + t * (w - h);
    dl->AddCircleFilled(ImVec2(cx, y + h * 0.5f + 1 * S), r, IM_COL32(0, 0, 0, 60), 32);
    dl->AddCircleFilled(ImVec2(cx, y + h * 0.5f), r, Col(ImVec4(1, 1, 1, 1)), 32);
    ImGui::EndGroup();
    ImGui::PopID();
    return pressed;
}

// Petite icône (police Segoe Fluent Icons / MDL2). Ne dessine rien si le glyphe n'existe pas.
inline void Icon(ImDrawList* dl, unsigned int cp, ImVec2 center, float size, ImU32 col) {
    if (!IconFont || !IconFont->IsGlyphInFont((ImWchar)cp)) return;
    char buf[5] = {};
    if (cp < 0x80) buf[0] = (char)cp;
    else if (cp < 0x800) { buf[0] = (char)(0xC0 | (cp >> 6)); buf[1] = (char)(0x80 | (cp & 0x3F)); }
    else { buf[0] = (char)(0xE0 | (cp >> 12)); buf[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); buf[2] = (char)(0x80 | (cp & 0x3F)); }
    ImVec2 ts = IconFont->CalcTextSizeA(size, FLT_MAX, 0, buf);
    dl->AddText(IconFont, size, ImVec2(center.x - ts.x * 0.5f, center.y - ts.y * 0.5f), col, buf);
}

// Élément de barre latérale façon Réglages macOS : carré coloré + icône + libellé
inline bool SidebarItem(const char* label, unsigned int icon, ImVec4 tint, bool selected, const char* badge = nullptr) {
    ImGui::PushID(label);
    float h = 34 * S;
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    bool pressed = ImGui::InvisibleButton("##it", ImVec2(w, h));
    bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (selected) dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), Col(WithA(Accent, 0.88f)), 8 * S);
    else if (hov) dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(255, 255, 255, 18), 8 * S);
    float is = 22 * S;
    ImVec2 ip = ImVec2(p.x + 8 * S, p.y + (h - is) * 0.5f);
    dl->AddRectFilled(ip, ImVec2(ip.x + is, ip.y + is), Col(tint), 6 * S);
    dl->AddRectFilledMultiColor(ip, ImVec2(ip.x + is, ip.y + is * 0.5f), IM_COL32(255, 255, 255, 40), IM_COL32(255, 255, 255, 40), IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 0));
    Icon(dl, icon, ImVec2(ip.x + is * 0.5f, ip.y + is * 0.5f), 14 * S, IM_COL32(255, 255, 255, 255));
    float ty = p.y + (h - ImGui::GetFontSize()) * 0.5f;
    dl->AddText(ImVec2(ip.x + is + 10 * S, ty), Col(ImVec4(1, 1, 1, 0.95f)), label);
    if (badge && *badge) {
        ImVec2 bs = ImGui::CalcTextSize(badge);
        float bx = p.x + w - bs.x - 18 * S;
        dl->AddRectFilled(ImVec2(bx - 7 * S, ty - 1 * S), ImVec2(bx + bs.x + 7 * S, ty + bs.y + 1 * S), IM_COL32(255, 255, 255, selected ? 60 : 30), 99);
        dl->AddText(ImVec2(bx, ty), Col(ImVec4(1, 1, 1, 0.9f)), badge);
    }
    ImGui::PopID();
    return pressed;
}

// Titre de section façon macOS (petit, gris, au-dessus d'un groupe)
inline void Section(const char* t) {
    if (SmallFont) ImGui::PushFont(SmallFont, SmallFont->LegacySize);
    ImGui::TextColored(Label2, "%s", t);
    if (SmallFont) ImGui::PopFont();
}

// ---------------------------------------------------------------------------
//  Pastilles rouge / jaune / vert
// ---------------------------------------------------------------------------
inline void TrafficLights(HWND hwnd, ImVec2 pos) {
    float r = 6.5f * S, gap = 20 * S;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImVec2 old = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(pos.x - r - 2 * S, pos.y - r - 2 * S));
    ImGui::InvisibleButton("##lights", ImVec2(gap * 2 + r * 2 + 4 * S, r * 2 + 4 * S));
    Hit();
    bool groupHov = ImGui::IsItemHovered();
    bool active = GetForegroundWindow() == hwnd;
    const ImVec4 cols[3] = { ImVec4(1.0f, 0.373f, 0.341f, 1), ImVec4(0.996f, 0.737f, 0.180f, 1), ImVec4(0.157f, 0.784f, 0.251f, 1) };
    ImVec2 m = ImGui::GetIO().MousePos;
    int clicked = -1;
    for (int i = 0; i < 3; i++) {
        ImVec2 c = ImVec2(pos.x + gap * i, pos.y);
        bool on = active || groupHov;
        dl->AddCircleFilled(c, r, on ? Col(cols[i]) : IM_COL32(255, 255, 255, 46), 24);
        dl->AddCircle(c, r, IM_COL32(0, 0, 0, 40), 24, 1.0f);
        float dx = m.x - c.x, dy = m.y - c.y;
        if (groupHov) {
            ImU32 g = IM_COL32(0, 0, 0, 150); float s = r * 0.45f, th = 1.2f * S;
            if (i == 0) { dl->AddLine(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), g, th); dl->AddLine(ImVec2(c.x - s, c.y + s), ImVec2(c.x + s, c.y - s), g, th); }
            if (i == 1) dl->AddLine(ImVec2(c.x - s * 1.2f, c.y), ImVec2(c.x + s * 1.2f, c.y), g, th);
            if (i == 2) { dl->AddLine(ImVec2(c.x - s * 1.2f, c.y), ImVec2(c.x + s * 1.2f, c.y), g, th); dl->AddLine(ImVec2(c.x, c.y - s * 1.2f), ImVec2(c.x, c.y + s * 1.2f), g, th); }
            if (dx * dx + dy * dy <= (r + 3 * S) * (r + 3 * S) && ImGui::IsMouseReleased(0)) clicked = i;
        }
    }
    ImGui::SetCursorScreenPos(old);
    if (clicked == 0) PostMessageW(hwnd, WM_CLOSE, 0, 0);
    if (clicked == 1) ShowWindow(hwnd, SW_MINIMIZE);
    if (clicked == 2) ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
}

// ---------------------------------------------------------------------------
//  Fenêtre sans cadre Windows (bords redimensionnables, ombre et coins arrondis gardés)
// ---------------------------------------------------------------------------
inline void SetupWindow(HWND h) {
    BOOL dark = TRUE;
    if (DwmSetWindowAttribute(h, 20, &dark, sizeof dark) != S_OK) DwmSetWindowAttribute(h, 19, &dark, sizeof dark);
    int corner = 2; // DWMWCP_ROUND (Windows 11)
    DwmSetWindowAttribute(h, 33, &corner, sizeof corner);
    MARGINS m = { 0, 0, 1, 0 };
    DwmExtendFrameIntoClientArea(h, &m);
    SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

inline bool HandleNc(HWND h, UINT msg, WPARAM wp, LPARAM lp, LRESULT* out) {
    if (msg == WM_NCCALCSIZE && wp) {
        if (IsZoomed(h)) {
            auto* p = (NCCALCSIZE_PARAMS*)lp;
            int fx = GetSystemMetrics(SM_CXFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
            int fy = GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
            p->rgrc[0].left += fx; p->rgrc[0].right -= fx; p->rgrc[0].top += fy; p->rgrc[0].bottom -= fy;
        }
        *out = 0;
        return true;
    }
    if (msg == WM_NCACTIVATE) { *out = DefWindowProcW(h, msg, wp, -1); return true; }
    if (msg == WM_NCHITTEST) {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(h, &pt);
        RECT rc; GetClientRect(h, &rc);
        if (!IsZoomed(h)) {
            int b = (int)(6 * S);
            bool L = pt.x < b, R = pt.x >= rc.right - b, T = pt.y < b, B = pt.y >= rc.bottom - b;
            if (T && L) { *out = HTTOPLEFT; return true; }
            if (T && R) { *out = HTTOPRIGHT; return true; }
            if (B && L) { *out = HTBOTTOMLEFT; return true; }
            if (B && R) { *out = HTBOTTOMRIGHT; return true; }
            if (L) { *out = HTLEFT; return true; }
            if (R) { *out = HTRIGHT; return true; }
            if (T) { *out = HTTOP; return true; }
            if (B) { *out = HTBOTTOM; return true; }
        }
        if (pt.y < TitleH * S) {
            for (auto& r : HitRects)
                if (pt.x >= r.x0 && pt.x < r.x1 && pt.y >= r.y0 && pt.y < r.y1) { *out = HTCLIENT; return true; }
            *out = HTCAPTION;
            return true;
        }
        *out = HTCLIENT;
        return true;
    }
    return false;
}

// Charge les polices façon Mac : Segoe UI Variable (la plus proche de SF Pro), semi-gras, icônes
inline ImFont* LoadFonts(float base, ImFont** small, ImFont** title) {
    ImGuiIO& io = ImGui::GetIO();
    wchar_t wd[MAX_PATH]; GetWindowsDirectoryW(wd, MAX_PATH);
    char d[MAX_PATH * 2]; WideCharToMultiByte(CP_UTF8, 0, wd, -1, d, sizeof d, nullptr, nullptr);
    std::string dir = std::string(d) + "\\Fonts\\";
    auto ex = [](const std::string& p) { return GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES; };
    std::string reg = ex(dir + "SegUIVar.ttf") ? dir + "SegUIVar.ttf" : (ex(dir + "segoeui.ttf") ? dir + "segoeui.ttf" : "");
    std::string semi = ex(dir + "seguisb.ttf") ? dir + "seguisb.ttf" : (ex(dir + "segoeuib.ttf") ? dir + "segoeuib.ttf" : reg);
    std::string sym = ex(dir + "seguisym.ttf") ? dir + "seguisym.ttf" : "";
    std::string ico = ex(dir + "SegoeIcons.ttf") ? dir + "SegoeIcons.ttf" : (ex(dir + "segmdl2.ttf") ? dir + "segmdl2.ttf" : "");
    ImFont* regular = nullptr;
    if (!reg.empty()) {
        regular = io.Fonts->AddFontFromFileTTF(reg.c_str(), base);
        if (regular && !sym.empty()) { ImFontConfig mc; mc.MergeMode = true; io.Fonts->AddFontFromFileTTF(sym.c_str(), base, &mc); }
    }
    if (!regular) regular = io.Fonts->AddFontDefault();
    ImFont* sm = !reg.empty() ? io.Fonts->AddFontFromFileTTF(reg.c_str(), base - 3) : nullptr;
    ImFont* tt = !semi.empty() ? io.Fonts->AddFontFromFileTTF(semi.c_str(), base + 4) : nullptr;
    IconFont = !ico.empty() ? io.Fonts->AddFontFromFileTTF(ico.c_str(), 16) : nullptr;
    *small = sm ? sm : regular;
    *title = tt ? tt : regular;
    SmallFont = *small; TitleFont = *title;
    io.FontDefault = regular;
    return regular;
}

} // namespace mac
