// ManualGears.asi - manual gear shifting for cars, built on the ViceHook SDK (also loads under VISE).
//
// The game has a function that limits which gears a vehicle's gearbox may use. Setting the highest and the
// lowest allowed gear to the same number holds that gear, so the car, its sound and any gear display all
// follow the driver's choice. Nothing in the game's memory is changed.
//
// Keys and options: mods\ManualGears.ini (written with defaults on first run).
#include <windows.h>
#include <delayimp.h>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <string>
#include "natives.h"

static const uint64_t kSetGearRange = 0xAD1695F626AD9EE8ull;   // VEHICLE::_SET_VEHICLE_MAXIMUM_AND_MINIMUM_GEAR (vehicle, highest, lowest); 0 = reverse
static const uint64_t kGearCount    = 0x5480F51BCA4DD119ull;   // VEHICLE::_GET_NUM_AVAILABLE_VEHICLE_GEARS (vehicle): reverse + forward gears
static const uint64_t kSpeedVector  = 0x95BE623A0D24F67Eull;   // ENTITY::GET_ENTITY_SPEED_VECTOR (entity, relative): y = forwards, m/s

// ---- state for other mods ------------------------------------------------------------------------
// A named file mapping other mods can read (a speedometer, to show the selected gear): the game's own gear
// values are the engine sound's, which keeps "shifting" by itself while a gear is held.
struct ManualGearsState {
    uint32_t magic;      // kStateMagic once written
    uint32_t tick;       // GetTickCount() of the last update; older than a second = the mod is not running
    uint32_t manual;     // 1 while manual mode holds a gear
    int32_t  gear;       // selected gear 1.., -1 while reverse is allowed (brake held at a standstill), 0 when manual is off
    int32_t  gears;      // forward gears of the vehicle, 0 when manual is off
};
static const uint32_t kStateMagic = 0x3052474D;   // 'MGR0'
static ManualGearsState* OpenState() {
    HANDLE h = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(ManualGearsState), "Local\\LarpManualGearsState");
    return h ? (ManualGearsState*)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(ManualGearsState)) : nullptr;
}

// ---- settings ----------------------------------------------------------------------------------
static const char kVersion[] = "1.0.3-beta5";

// One action's keys and controller buttons: up to four alternatives, any of which triggers it. An alternative is
// one key or button, or up to three that must be held together (PAD_RB+PAD_X). A code below kPad is a
// virtual-key code, kPad + n is controller button n of kPadNames.
static const int kPad = 0x1000;
struct Bind { int n; int len[4]; int code[4][3]; };
static const char* const kPadNames[] = { "PAD_UP", "PAD_DOWN", "PAD_LEFT", "PAD_RIGHT", "PAD_START", "PAD_BACK", "PAD_L3", "PAD_R3",
                                         "PAD_LB", "PAD_RB", "PAD_LT", "PAD_RT", "PAD_A", "PAD_B", "PAD_X", "PAD_Y" };
// the XINPUT_GAMEPAD_* bit of each name; 0 = a trigger
static const WORD kPadBits[] = { 0x0001, 0x0002, 0x0004, 0x0008, 0x0010, 0x0020, 0x0040, 0x0080, 0x0100, 0x0200, 0, 0, 0x1000, 0x2000, 0x4000, 0x8000 };

struct Settings {
    bool enabled = true;
    bool startManual = false;      // true: manual as soon as you sit in a car
    Bind keyUp = {1, {1}, {{VK_PRIOR}}}, keyDown = {1, {1}, {{VK_NEXT}}}, keyToggle = {1, {1}, {{VK_END}}}, keyBrake = {1, {1}, {{'S'}}};
    char keyText[3][96] = {"PAGEUP", "PAGEDOWN", "END"};   // as written in the ini, for the log
    int  indicator = 1;            // 0 off, 1 text while manual is on
    float textX = 0.02f, textY = 0.03f, textSize = 0.028f;
    bool notify = true;            // a short message when manual goes on or off
    bool hideCombo = true;         // the later buttons of a combination do not reach the game (VISE only)
};
static Settings g_set;
static char g_iniPath[MAX_PATH] = {};

static const struct { const char* name; int vk; } kKeys[] = {
    {"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT}, {"END", VK_END}, {"HOME", VK_HOME}, {"INSERT", VK_INSERT}, {"DELETE", VK_DELETE},
    {"UP", VK_UP}, {"DOWN", VK_DOWN}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT}, {"SPACE", VK_SPACE}, {"TAB", VK_TAB}, {"ENTER", VK_RETURN},
    {"SHIFT", VK_SHIFT}, {"CTRL", VK_CONTROL}, {"ALT", VK_MENU}, {"CAPSLOCK", VK_CAPITAL}, {"BACKSPACE", VK_BACK},
    {"NUMADD", VK_ADD}, {"NUMSUBTRACT", VK_SUBTRACT}, {"NUMMULTIPLY", VK_MULTIPLY}, {"NUMDIVIDE", VK_DIVIDE}, {"NUMDECIMAL", VK_DECIMAL},
    {"COMMA", VK_OEM_COMMA}, {"PERIOD", VK_OEM_PERIOD}, {"MINUS", VK_OEM_MINUS}, {"PLUS", VK_OEM_PLUS},
    {"LBRACKET", VK_OEM_4}, {"RBRACKET", VK_OEM_6}, {"BACKSLASH", VK_OEM_5}, {"SLASH", VK_OEM_2}, {"SEMICOLON", VK_OEM_1}, {"QUOTE", VK_OEM_7},
    {"PAUSE", VK_PAUSE}, {"NONE", 0},
};
// A key name from the ini: PAGEUP, F9, NUM4, a letter or digit, a number such as 0x21, or a controller button such as PAD_RB.
// -1 when it is not understood.
static int ParseKey(const char* s) {
    char u[32] = {}; int n = 0;
    for (; *s && n < 31; s++) if (!isspace((unsigned char)*s)) u[n++] = (char)toupper((unsigned char)*s);
    if (!n) return 0;
    for (auto& k : kKeys) if (!strcmp(u, k.name)) return k.vk;
    for (int i = 0; i < 16; i++) if (!strcmp(u, kPadNames[i])) return kPad + i;
    if (n == 1 && (isalpha((unsigned char)u[0]) || isdigit((unsigned char)u[0]))) return u[0];
    if (u[0] == 'F' && isdigit((unsigned char)u[1])) { int f = atoi(u + 1); if (f >= 1 && f <= 24) return VK_F1 + f - 1; }
    if (!strncmp(u, "NUM", 3) && isdigit((unsigned char)u[3]) && !u[4]) return VK_NUMPAD0 + (u[3] - '0');
    if (u[0] == '0' && u[1] == 'X') { int v = (int)strtol(u, nullptr, 16); if (v > 0 && v < 256) return v; }
    return -1;
}
// "PAGEUP, PAD_RB+PAD_X": up to four alternatives separated by commas; a + joins keys or buttons that must be held
// together. False when a name is not understood.
static bool ParseBind(const char* s, Bind* out) {
    Bind b = {};
    char buf[160]; strncpy_s(buf, s, _TRUNCATE);
    char* next = nullptr;
    for (char* t = strtok_s(buf, ",", &next); t; t = strtok_s(nullptr, ",", &next)) {
        int codes[3], len = 0;
        char* nextPart = nullptr;
        for (char* part = strtok_s(t, "+", &nextPart); part; part = strtok_s(nullptr, "+", &nextPart)) {
            const int k = ParseKey(part);
            if (k < 0 || len >= 3) return false;
            if (k > 0) codes[len++] = k;
        }
        if (len && b.n < 4) { b.len[b.n] = len; for (int i = 0; i < len; i++) b.code[b.n][i] = codes[i]; b.n++; }
    }
    *out = b;
    return true;
}

static const char kDefaultIni[] =
    "; Manual Gears - settings. Edit and save; the mod reads the file again within a few seconds.\r\n"
    "; Keys:    PAGEUP PAGEDOWN END HOME INSERT DELETE UP DOWN LEFT RIGHT SPACE TAB PAUSE, F1..F24, NUM0..NUM9,\r\n"
    ";          NUMADD NUMSUBTRACT NUMMULTIPLY NUMDIVIDE, LBRACKET RBRACKET BACKSLASH SLASH COMMA PERIOD MINUS PLUS,\r\n"
    ";          a letter or digit, or a key code such as 0x21.\r\n"
    "; Buttons: PAD_A PAD_B PAD_X PAD_Y PAD_LB PAD_RB PAD_LT PAD_RT PAD_UP PAD_DOWN PAD_LEFT PAD_RIGHT\r\n"
    ";          PAD_L3 PAD_R3 PAD_START PAD_BACK. A button keeps what it already does in the game.\r\n"
    "; Several can share an action, separated by commas: key_up=PAGEUP, PAD_RB.  NONE = nothing.\r\n"
    "; Held together, joined with +: key_up=PAD_RB+PAD_X (hold RB, press X). Up to three per combination.\r\n"
    "; While the first button is held, the others do not reach the game (hide_combo below).\r\n"
    "; Extra paddles (Elite, back buttons) are not buttons of their own: map them to a key or a button\r\n"
    "; in the controller's own app and use that here.\r\n"
    "\r\n"
    "; 1 = the mod is active, 0 = it does nothing\r\n"
    "enabled=1\r\n"
    "; The mode when the game starts: auto = automatic, manual = manual as soon as you sit in a vehicle.\r\n"
    "; The on/off key then switches the mode for every vehicle, until you press it again.\r\n"
    "start=auto\r\n"
    "\r\n"
    "key_up=PAGEUP\r\n"
    "key_down=PAGEDOWN\r\n"
    "; switches between manual and automatic\r\n"
    "key_toggle=END\r\n"
    "; your brake / reverse key on the keyboard (the controller's left trigger always counts)\r\n"
    "key_brake=S\r\n"
    "\r\n"
    "; on = shows MANUAL and the gear on screen while manual is on, off = no overlay\r\n"
    "overlay=on\r\n"
    "; where the text sits, 0..1 of the game window from the top left, and its height\r\n"
    "text_x=0.02\r\n"
    "text_y=0.03\r\n"
    "text_size=0.028\r\n"
    "; 1 = a short message when manual goes on or off\r\n"
    "notify=1\r\n"
    "; 1 = in a combination such as PAD_RB+PAD_Y, Y does not also do its own thing in the game while RB is held.\r\n"
    ";     Works with VISE. The first button (RB) still does what it always does. 0 = the game sees every button.\r\n"
    "hide_combo=1\r\n";

static void Log(const char* fmt, ...) {
    char line[256] = "ManualGears: ";
    va_list a; va_start(a, fmt); vsnprintf(line + 13, sizeof line - 13, fmt, a); va_end(a);
    logLine(line);
}

static void FindIni() {
    // <root>\bin\larp.exe -> <root>\mods\ManualGears\ManualGears.ini
    char exe[MAX_PATH];
    if (!GetModuleFileNameA(nullptr, exe, sizeof exe)) return;
    char* s = strrchr(exe, '\\'); if (!s) return; *s = 0;
    s = strrchr(exe, '\\'); if (!s) return; *s = 0;
    char dir[MAX_PATH], old[MAX_PATH];
    snprintf(dir, sizeof dir, "%s\\mods", exe);
    CreateDirectoryA(dir, nullptr);
    snprintf(old, sizeof old, "%s\\ManualGears.ini", dir);         // where versions before 1.0.3 kept it
    strcat_s(dir, "\\ManualGears");
    CreateDirectoryA(dir, nullptr);
    snprintf(g_iniPath, sizeof g_iniPath, "%s\\ManualGears.ini", dir);
    if (GetFileAttributesA(g_iniPath) != INVALID_FILE_ATTRIBUTES) return;
    if (GetFileAttributesA(old) != INVALID_FILE_ATTRIBUTES) {
        if (MoveFileA(old, g_iniPath)) { Log("settings moved to mods\\ManualGears\\ManualGears.ini"); return; }
        strcpy_s(g_iniPath, old);                                  // could not move it: keep using it where it is
        return;
    }
    FILE* f = nullptr;
    if (!fopen_s(&f, g_iniPath, "wb") && f) { fwrite(kDefaultIni, 1, sizeof kDefaultIni - 1, f); fclose(f); }
}

static FILETIME g_iniTime = {};
// Reads the ini when it is new or has changed. Returns true when it was read.
static bool LoadIni() {
    if (!g_iniPath[0]) return false;
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(g_iniPath, GetFileExInfoStandard, &d)) return false;
    if (!CompareFileTime(&d.ftLastWriteTime, &g_iniTime)) return false;
    g_iniTime = d.ftLastWriteTime;
    FILE* f = nullptr;
    if (fopen_s(&f, g_iniPath, "rb") || !f) return false;
    Settings s;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char* p = line; while (isspace((unsigned char)*p)) p++;
        if (*p == ';' || *p == '#' || !*p) continue;
        char* eq = strchr(p, '='); if (!eq) continue;
        *eq = 0; char* v = eq + 1;
        for (char* e = p + strlen(p); e > p && isspace((unsigned char)e[-1]);) *--e = 0;
        while (isspace((unsigned char)*v)) v++;
        for (char* e = v + strlen(v); e > v && isspace((unsigned char)e[-1]);) *--e = 0;
        auto key = [&](Bind* out, int text) {
            if (!ParseBind(v, out)) { Log("%s: '%s' has a key or button name that is not known, keeping the default", p, v); return; }
            if (text >= 0) strncpy_s(s.keyText[text], v, _TRUNCATE);
        };
        if (!_stricmp(p, "enabled")) s.enabled = atoi(v) != 0;
        else if (!_stricmp(p, "start")) s.startManual = !_stricmp(v, "manual");
        else if (!_stricmp(p, "key_up")) key(&s.keyUp, 0);
        else if (!_stricmp(p, "key_down")) key(&s.keyDown, 1);
        else if (!_stricmp(p, "key_toggle")) key(&s.keyToggle, 2);
        else if (!_stricmp(p, "key_brake")) key(&s.keyBrake, -1);
        else if (!_stricmp(p, "overlay") || !_stricmp(p, "indicator")) s.indicator = !_stricmp(v, "off") || !strcmp(v, "0") ? 0 : 1;   // "indicator" is the older name
        else if (!_stricmp(p, "text_x")) s.textX = (float)atof(v);
        else if (!_stricmp(p, "text_y")) s.textY = (float)atof(v);
        else if (!_stricmp(p, "text_size")) s.textSize = (float)atof(v);
        else if (!_stricmp(p, "notify")) s.notify = atoi(v) != 0;
        else if (!_stricmp(p, "hide_combo")) s.hideCombo = atoi(v) != 0;
    }
    fclose(f);
    if (!(s.textSize > 0.005f && s.textSize < 0.2f)) s.textSize = 0.028f;
    g_set = s;
    Log("settings read: %s, start %s, up [%s] down [%s] toggle [%s]", s.enabled ? "on" : "off", s.startManual ? "manual" : "auto", s.keyText[0], s.keyText[1], s.keyText[2]);
    return true;
}

// ---- the overlay -----------------------------------------------------------------------------------
// A small see-through window of its own on top of the game window, redrawn only when the text changes. The
// script hook's drawText is not used: scripts run less often than the game draws, which made that text flash.
// (Needs the game in a window or borderless; nothing can sit on top of exclusive full screen.)
static volatile LONG g_ovGear = 0;        // 0 = hidden, 1.. = that gear, -1 = reverse
static volatile LONG g_ovStamp = 0;       // GetTickCount() of the script's last update: a stalled script hides the text
static const COLORREF kKey = RGB(255, 0, 255);

static BOOL CALLBACK FindGameWindow(HWND w, LPARAM out) {
    DWORD pid = 0; GetWindowThreadProcessId(w, &pid);
    char cls[64] = {}; GetClassNameA(w, cls, sizeof cls);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(w) || GetWindow(w, GW_OWNER) || !strcmp(cls, "ManualGearsOverlay")) return TRUE;
    RECT r; GetClientRect(w, &r);
    HWND* best = (HWND*)out; RECT b = {};
    if (*best) GetClientRect(*best, &b);
    if ((r.right * r.bottom) > (b.right * b.bottom)) *best = w;
    return TRUE;
}
static LRESULT CALLBACK OverlayProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcA(w, m, wp, lp);
}
static DWORD WINAPI OverlayThread(LPVOID) {
    WNDCLASSA wc = {}; wc.lpfnWndProc = OverlayProc; wc.hInstance = GetModuleHandleA(nullptr); wc.lpszClassName = "ManualGearsOverlay";
    RegisterClassA(&wc);
    HWND win = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, "", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, wc.hInstance, nullptr);
    if (!win) return 0;
    SetLayeredWindowAttributes(win, kKey, 0, LWA_COLORKEY);
    HWND game = nullptr; bool shown = false; LONG drawn = 0; RECT at = {}; int fontPx = 0; HFONT font = nullptr; DWORD lastLook = 0;
    for (;;) {
        MSG msg; while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        Sleep(50);
        DWORD now = GetTickCount();
        if (!game || !IsWindow(game) || now - lastLook > 3000) { lastLook = now; HWND g = nullptr; EnumWindows(FindGameWindow, (LPARAM)&g); game = g; }
        LONG gear = g_ovGear;
        DWORD fpid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &fpid);
        const bool want = gear != 0 && g_set.indicator && game && !IsIconic(game) && fpid == GetCurrentProcessId() && now - (DWORD)g_ovStamp < 1500;
        if (!want) { if (shown) { ShowWindow(win, SW_HIDE); shown = false; } continue; }
        RECT c; GetClientRect(game, &c); POINT o = {0, 0}; ClientToScreen(game, &o);
        int px = (int)(g_set.textSize * c.bottom + 0.5f); if (px < 10) px = 10;
        RECT r = { o.x + (LONG)(g_set.textX * c.right), o.y + (LONG)(g_set.textY * c.bottom), 0, 0 };
        r.right = r.left + px * 9; r.bottom = r.top + px + px / 3;
        if (px != fontPx) {
            if (font) DeleteObject(font);
            font = CreateFontA(-px, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, NONANTIALIASED_QUALITY, DEFAULT_PITCH, "Segoe UI");   // no smoothing: a see-through colour key leaves fringes on smoothed edges
            fontPx = px; drawn = 0;
        }
        const bool moved = memcmp(&r, &at, sizeof r) != 0;
        if (moved || !shown) { at = r; SetWindowPos(win, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW); shown = true; drawn = 0; }
        if (drawn != gear) {
            drawn = gear;
            char text[32]; if (gear < 0) strcpy_s(text, "MANUAL  R"); else snprintf(text, sizeof text, "MANUAL  %ld", gear);
            HDC dc = GetDC(win); RECT all = {0, 0, r.right - r.left, r.bottom - r.top};
            HBRUSH key = CreateSolidBrush(kKey); FillRect(dc, &all, key); DeleteObject(key);
            HGDIOBJ old = SelectObject(dc, font); SetBkMode(dc, TRANSPARENT);
            const int sh = px / 14 + 1;
            SetTextColor(dc, RGB(16, 16, 16)); TextOutA(dc, sh, sh, text, (int)strlen(text));
            SetTextColor(dc, RGB(255, 208, 64)); TextOutA(dc, 0, 0, text, (int)strlen(text));
            SelectObject(dc, old); ReleaseDC(win, dc);
        }
    }
}

// ---- input -------------------------------------------------------------------------------------
static bool GameHasFocus() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
static bool KeyDown(int vk) { return vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0; }
struct Edge { bool was = false; bool hit(bool now) { bool h = now && !was; was = now; return h; } };

// Every controller, merged. Under VISE the game reads controllers through VISE's own xinput1_4.dll, which can hide
// buttons from the game (see HideFromGame) and gives the unhidden state; otherwise the script hook's getPadState,
// and without that XInput itself.
typedef DWORD (WINAPI* XInputGetState_t)(DWORD, void*);
typedef void (WINAPI* SetSuppress_t)(WORD);
typedef WORD (WINAPI* GetSuppress_t)();
static VhPad g_pad = {};
static XInputGetState_t g_xiGet = nullptr, g_xiRaw = nullptr;
static SetSuppress_t g_setSuppress = nullptr;
static GetSuppress_t g_getSuppress = nullptr;
static void FindPadLayer() {
    static bool looked = false;
    if (looked) return;
    looked = true;
    HMODULE x = GetModuleHandleA("xinput1_4.dll"); if (!x) x = LoadLibraryA("xinput1_4.dll");
    if (!x) return;
    g_xiGet = (XInputGetState_t)GetProcAddress(x, "XInputGetState");
    g_xiRaw = (XInputGetState_t)GetProcAddress(x, "vise_xinput_get_raw_state");
    g_setSuppress = (SetSuppress_t)GetProcAddress(x, "vise_xinput_set_suppress_mask");
    g_getSuppress = (GetSuppress_t)GetProcAddress(x, "vise_xinput_get_suppress_mask");
    if (!g_xiRaw || !g_setSuppress || !g_getSuppress) { g_xiRaw = nullptr; g_setSuppress = nullptr; g_getSuppress = nullptr; }
}
static bool ReadXInput(XInputGetState_t get, VhPad* pad) {
    bool any = false;
    for (DWORD i = 0; i < 4; i++) {
        struct { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } st = {};
        if (get(i, &st) != 0) continue;
        any = true;
        pad->buttons |= st.buttons;
        if (st.lt > pad->leftTrigger) pad->leftTrigger = st.lt;
        if (st.rt > pad->rightTrigger) pad->rightTrigger = st.rt;
    }
    return any;
}
static void ReadPad() {
    FindPadLayer();
    VhPad pad = {};
    if (g_xiRaw && ReadXInput(g_xiRaw, &pad)) { g_pad = pad; return; }      // what the controller really sends, hidden buttons included
    pad = {};
    if (!getPadState(&pad) && g_xiGet) ReadXInput(g_xiGet, &pad);
    g_pad = pad;
}
static bool CodeDown(int c) {
    if (c < kPad) return KeyDown(c);
    const int n = c - kPad;
    if (n == 10) return g_pad.leftTrigger > 120;
    if (n == 11) return g_pad.rightTrigger > 120;
    return (g_pad.buttons & kPadBits[n]) != 0;
}
// How many keys and buttons the action's largest held alternative has; 0 = the action is not pressed.
static int BindDown(const Bind& b) {
    int best = 0;
    for (int i = 0; i < b.n; i++) {
        bool all = true;
        for (int k = 0; k < b.len[i]; k++) if (!CodeDown(b.code[i][k])) { all = false; break; }
        if (all && b.len[i] > best) best = b.len[i];
    }
    return best;
}
// The controller buttons to hide from the game this tick, so that the second button of a combination does not also do
// its own thing in the game (RB+Y: Y would leave the vehicle). While a first button of a combination is held, the
// combination's other buttons are hidden before they are pressed; a button the game has already seen stays visible.
// A hidden button stays hidden until it is let go, whatever else is released first. prev = what was hidden last tick.
static WORD HideMask(const Bind* const binds[], int count, WORD prev) {
    const WORD raw = g_pad.buttons;
    WORD hide = 0;
    for (int a = 0; a < count; a++) for (int i = 0; i < binds[a]->n; i++) {
        if (binds[a]->len[i] < 2) continue;
        WORD bits = 0; bool other = false;                    // other: a key or trigger of the combination is held
        for (int k = 0; k < binds[a]->len[i]; k++) {
            const int c = binds[a]->code[i][k];
            const WORD bit = c >= kPad ? kPadBits[c - kPad] : 0;
            if (bit) bits |= bit; else if (CodeDown(c)) other = true;
        }
        const WORD held = raw & bits;
        if (other) hide |= bits;
        else if (held & ~prev) hide |= bits & ~(held & ~prev);      // only while a button the game can see is held
    }
    return hide | (prev & raw);
}
// Applies it through VISE's controller layer, leaving bits other mods have hidden alone. Without that layer: nothing.
static WORD g_hidden = 0;
static void HideFromGame(WORD hide) {
    if (!g_setSuppress) { g_hidden = 0; return; }
    if (hide == g_hidden) return;
    const WORD now = g_getSuppress();
    g_setSuppress((WORD)((now & ~g_hidden) | hide));
    g_hidden = hide;
}

static bool BrakeHeld() { return BindDown(g_set.keyBrake) > 0 || g_pad.leftTrigger > 80; }

// ---- the gearbox ---------------------------------------------------------------------------------
static void SetRange(Vehicle veh, int highest, int lowest) { vh::invoke<void>(kSetGearRange, veh, highest, lowest); }

static void ScriptMain() {
    Log("version %s started", kVersion);
    FindPadLayer();
    Log(g_setSuppress ? "combination buttons can be hidden from the game (VISE controller layer found)" : "combination buttons cannot be hidden from the game here (no VISE controller layer)");
    FindIni();
    LoadIni();
    bool manual = false, backing = false, reversed = false;
    // The mode the toggle sets. It stays through every vehicle until the toggle is pressed again; the game starts in
    // the ini's start mode, and changing start in the ini sets it again.
    bool mode = g_set.startManual, iniStart = g_set.startManual;
    int target = 1, gears = 0;
    Vehicle car{};                 // the vehicle manual mode is holding
    Vehicle lastVeh{};
    Edge up, down, toggle;
    DWORD lastApply = 0, lastIni = GetTickCount();
    ManualGearsState* state = OpenState();
    { HANDLE t = CreateThread(nullptr, 0, OverlayThread, nullptr, 0, nullptr); if (t) CloseHandle(t); }

    auto release = [&](bool stillThere) {
        if (manual && stillThere) SetRange(car, -1, 0);    // the whole range: -1 = top gear, 0 = reverse
        manual = false; backing = false; car = Vehicle{};
    };

    for (;;) {
        DWORD now = GetTickCount();
        if (now - lastIni > 2000) { lastIni = now; LoadIni(); }
        if (g_set.startManual != iniStart) { iniStart = g_set.startManual; mode = iniStart; }

        Ped me = PLAYER::PLAYER_PED_ID();
        Vehicle veh = me.valid() ? PED::GET_VEHICLE_PED_IS_USING(me, FALSE) : Vehicle{};
        const bool inCar = veh.valid();
        const bool focus = GameHasFocus();
        ReadPad();
        {
            const Bind* const binds[] = { &g_set.keyUp, &g_set.keyDown, &g_set.keyToggle };
            HideFromGame(g_set.enabled && g_set.hideCombo && inCar && focus ? HideMask(binds, 3, g_hidden) : 0);
        }
        // Of the three actions only the one with the most keys held counts: with up = PAD_RB+PAD_X and down = PAD_X,
        // holding both shifts up only.
        const int dUp = focus ? BindDown(g_set.keyUp) : 0, dDown = focus ? BindDown(g_set.keyDown) : 0, dToggle = focus ? BindDown(g_set.keyToggle) : 0;
        const int most = dUp > dDown ? (dUp > dToggle ? dUp : dToggle) : (dDown > dToggle ? dDown : dToggle);
        const bool kUp = up.hit(dUp > 0 && dUp == most), kDown = down.hit(dDown > 0 && dDown == most), kToggle = toggle.hit(dToggle > 0 && dToggle == most);

        if (manual && (!inCar || veh != car || !g_set.enabled)) {            // got out, changed cars, or switched off in the ini
            const bool there = car.valid() && ENTITY::DOES_ENTITY_EXIST(car);
            release(there);
            Log("manual off (%s)", !g_set.enabled ? "disabled in the ini" : inCar ? "another vehicle" : "left the vehicle");
        }

        bool wantOn = false;
        if (g_set.enabled && inCar) {
            if (veh != lastVeh && mode) wantOn = true;                       // a vehicle you just sat in, while the mode is manual
            if (kToggle) {
                mode = !manual;                                              // what the press asks for, for this and every later vehicle
                if (manual) { release(true); Log("manual off, for every vehicle until switched on again"); if (g_set.notify) showNotification("Manual gears off"); }
                else wantOn = true;
            }
        }
        lastVeh = veh;

        if (wantOn && !manual) {
            gears = vh::invoke<int>(kGearCount, veh) - 1;      // the game's count includes reverse
            if (gears >= 2 && gears <= 20) {
                // start in the gear that fits the speed: the game does not tell which gear the car is in
                const float speed = ENTITY::GET_ENTITY_SPEED(veh), top = VEHICLE::GET_VEHICLE_ESTIMATED_MAX_SPEED(veh);
                const float frac = std::isfinite(top) && top > 1.f ? speed / top : 0.f;
                target = 1 + (int)(frac * gears);
                if (target < 1) target = 1; if (target > gears) target = gears;
                manual = true; backing = false; car = veh; lastApply = 0;
                Log("manual on, %d forward gears, starting in %d", gears, target);
                if (g_set.notify) showNotification("Manual gears on");
            } else {
                Log("this vehicle has %d forward gears: manual stays off", gears);
                if (kToggle && g_set.notify) showNotification("Manual gears: not for this vehicle");
            }
        }

        if (manual) {
            bool changed = false;
            if (kUp && target < gears) { target++; changed = true; Log("gear %d (up)", target); }
            if (kDown && target > 1) { target--; changed = true; Log("gear %d (down)", target); }

            // Reverse works as without the mod: hold the brake at a standstill. The lock then opens to reverse..1st
            // until the car drives forwards again or a gear is picked.
            const Vector3 v = vh::invoke<Vector3>(kSpeedVector, veh, TRUE);
            const float fwd = std::isfinite(v.y) ? v.y : 0.f;
            const bool wasBacking = backing;
            if (!backing && fabsf(fwd) < 1.0f && BrakeHeld()) { backing = true; reversed = false; }
            if (backing && fwd < -0.5f) reversed = true;                       // the car really went backwards
            if (backing && (fwd > 1.5f || changed)) {
                backing = false;
                if (reversed) target = 1;                                      // after reversing, forwards starts in 1st, like pulling away
            }
            if (backing != wasBacking) { changed = true; Log(backing ? "reverse allowed" : "held again in gear %d", target); }

            if (changed || now - lastApply > 1000) {      // said again every second: the game forgets it when it respawns or repairs the car
                lastApply = now;
                if (backing) SetRange(veh, 1, 0); else SetRange(veh, target, target);
            }
        }
        InterlockedExchange(&g_ovGear, manual ? (backing ? -1 : target) : 0);
        InterlockedExchange(&g_ovStamp, (LONG)GetTickCount());
        if (state) {
            state->manual = manual ? 1u : 0u;
            state->gear = manual ? (backing ? -1 : target) : 0;
            state->gears = manual ? gears : 0;
            state->tick = GetTickCount();
            state->magic = kStateMagic;
        }
        WAIT(0);
    }
}

// ViceHook.dll is bound late (see build.cmd), so the mod also loads on a script hook that offers only part of
// ViceHook's functions, such as VISE's stand-in. A function the hook lacks becomes one that returns 0.
static uint64_t MissingFunction() { return 0; }
static FARPROC WINAPI OnBindFailure(unsigned notify, PDelayLoadInfo) {
    return notify == dliFailGetProc ? (FARPROC)MissingFunction : nullptr;
}
extern "C" const PfnDliHook __pfnDliFailureHook2 = OnBindFailure;

static bool g_registered = false;
static HANDLE g_once = nullptr;   // the file may sit where ViceHook looks and where VISE looks: only one copy runs

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        HMODULE hook = GetModuleHandleA("ViceHook.dll");
        static const char* need[] = {"scriptRegister", "scriptWait", "nativeInit", "nativePush64", "nativeCall"};
        const char* missing = hook ? nullptr : "ViceHook.dll";
        for (int i = 0; hook && i < 5; i++) if (!GetProcAddress(hook, need[i])) { missing = need[i]; break; }
        if (missing) {
            char line[160]; snprintf(line, sizeof line, "ManualGears: the script hook has no %s, the mod stays off\n", missing);
            OutputDebugStringA(line);
            if (hook && GetProcAddress(hook, "logLine")) logLine(line);
            return TRUE;
        }
        g_once = CreateMutexA(nullptr, FALSE, "Local\\LarpManualGearsScript");
        if (g_once && GetLastError() == ERROR_ALREADY_EXISTS) {
            CloseHandle(g_once); g_once = nullptr;
            if (GetProcAddress(hook, "logLine")) logLine("ManualGears: another copy is already running, this one stays off");
            return TRUE;
        }
        scriptRegister(module, ScriptMain);
        g_registered = true;
    } else if (reason == DLL_PROCESS_DETACH) {
        if (g_registered) scriptUnregister(module);
        if (g_once) CloseHandle(g_once);
    }
    return TRUE;
}
