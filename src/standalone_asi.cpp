// 网易云车载电台独立版 (NetEaseRadio.asi) — 完全脱离 Kerosene，直接基于轻量级 ViceHook 运行。
// - 内置 http://127.0.0.1:16380 中文网页控制台：网易云 App 扫码登录、持久化保存 Cookie、选歌单/每日推荐/私人 FM/搜歌；
// - 内置 Windows Media Foundation (MFPlay) 音频直连播放器：无需打开网易云桌面客户端即可车内听歌；
// - 自带游戏内独立中文菜单（按 F5 或 手柄 RB+十字键左呼出）与网易云红毛玻璃悬浮歌曲卡片。
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <shellapi.h>

#include <atomic>
#include <math.h>
#include <mutex>
#include <queue>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "natives.h"  // ViceHook SDK (main.h: scriptRegister, keyboardHandlerRegister, drawRect/drawText/drawImage)
#include "netease_api.h"
#include "radio_engine.h"
#include "web_server.h"

namespace {

constexpr int kOnDemandIndex = 140;  // 1.0.2.1 车内电台轮盘 ON DEMAND 槽位

const char* const kTriggerNames[4] = {"关闭游戏电台时", "ON DEMAND 频道", "任意载具内", "仅手动控制"};
const char* const kPlayModeNames[3] = {"列表循环", "随机播放", "单曲循环"};
const char* const kQualityNames[3] = {"标准 128k", "极高 320k", "无损 FLAC"};
const char* const kPadNames[3]     = {"关闭", "右摇杆按下 + 十字键", "A 播放暂停 / X 下一首"};
const char* const kCardNames[3]    = {"关闭", "自动（切歌/上车显示）", "常驻显示"};
const char* const kPosNames[6]     = {"右上角", "左上角", "顶部居中", "右下角", "左下角", "底部居中"};

// 手柄状态
struct Pad { unsigned short buttons; unsigned char lt, rt; short lx, ly, rx, ry; };
typedef BOOL (*GetPadFn)(Pad*);
GetPadFn g_getPad = nullptr;
constexpr unsigned short kUp = 0x0001, kDown = 0x0002, kLeft = 0x0004, kRight = 0x0008;
constexpr unsigned short kRS = 0x0080, kRB = 0x0200, kA = 0x1000, kB = 0x2000, kX = 0x4000;

HMODULE g_hModule = nullptr;
std::atomic<bool> g_exiting{false};

// 键盘事件队列（由 ViceHook 键盘回调入队，scriptMain 每帧消费）
enum KeyEvt { KE_TOGGLE_MENU, KE_UP, KE_DOWN, KE_LEFT, KE_RIGHT, KE_ENTER, KE_BACK, KE_ALT_PLAY, KE_ALT_NEXT, KE_ALT_PREV };
std::mutex g_keyMu;
std::queue<KeyEvt> g_keyQueue;

void pushKey(KeyEvt e) {
    std::lock_guard<std::mutex> lk(g_keyMu);
    if (g_keyQueue.size() < 32) g_keyQueue.push(e);
}

void onKeyboard(DWORD key, WORD /*repeats*/, BYTE /*scanCode*/, BOOL /*isExtended*/,
                BOOL isWithAlt, BOOL /*wasDownBefore*/, BOOL isUpNow) {
    if (isUpNow) return;
    if (key == VK_F5) { pushKey(KE_TOGGLE_MENU); return; }
    if (isWithAlt) {
        if (key == 'P') { pushKey(KE_ALT_PLAY); return; }
        if (key == VK_RIGHT) { pushKey(KE_ALT_NEXT); return; }
        if (key == VK_LEFT)  { pushKey(KE_ALT_PREV); return; }
    }
    if (key == VK_UP || key == VK_NUMPAD8)    pushKey(KE_UP);
    else if (key == VK_DOWN || key == VK_NUMPAD2)  pushKey(KE_DOWN);
    else if (key == VK_LEFT || key == VK_NUMPAD4)  pushKey(KE_LEFT);
    else if (key == VK_RIGHT || key == VK_NUMPAD6) pushKey(KE_RIGHT);
    else if (key == VK_RETURN || key == VK_NUMPAD5) pushKey(KE_ENTER);
    else if (key == VK_BACK || key == VK_ESCAPE || key == VK_NUMPAD0) pushKey(KE_BACK);
}

// 纹理缓存（ViceHook 不支持释放纹理，同一路径只加载一次）
struct ArtTex { char path[260]; int tex; };
ArtTex g_arts[128];
int g_artCount = 0;

float g_W = 2560, g_H = 1440;
uint64_t g_lastWinMs = 0;
uint64_t g_showUntilMs = 0;
uint64_t g_previewUntilMs = 0;

bool g_menuOpen = false;
int  g_menuSel = 0;
int  g_plSelIdx = 0;  // 菜单“切换歌单”行当前选中的歌单下标
constexpr int kMenuRowCount = 16;

bool g_inCar = false;
bool g_wanted = false;
bool g_played = false;
bool g_ride = false;
unsigned short g_prevPad = 0;
int64_t g_lastTrackId = -1;
bool g_lastPlaying = false;

void showCardMs(uint64_t ms = 6000) { g_showUntilMs = GetTickCount64() + ms; }
bool mediaHere() { return g_inCar && (g_wanted || g_ride); }

void openWebBrowser() {
    int port = radio::WebServer::instance().port();
    if (port <= 0) port = 16380;
    std::wstring url = L"http://127.0.0.1:" + std::to_wstring(port);
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    std::string msg = "网易云电台：已在浏览器打开控制台 http://127.0.0.1:" + std::to_string(port);
    showNotification(msg.c_str());
}

// ---- 游戏窗口尺寸 ----------------------------------------------------------------------------------------------------

struct FindWin { DWORD pid; long area; float w, h; };
BOOL CALLBACK enumWin(HWND h, LPARAM l) {
    auto* f = reinterpret_cast<FindWin*>(l);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != f->pid || !IsWindowVisible(h)) return TRUE;
    RECT r{};
    if (!GetClientRect(h, &r)) return TRUE;
    long a = (r.right - r.left) * (r.bottom - r.top);
    if (a > f->area) { f->area = a; f->w = float(r.right - r.left); f->h = float(r.bottom - r.top); }
    return TRUE;
}
void readWindow() {
    FindWin f{GetCurrentProcessId(), 0, 0, 0};
    EnumWindows(enumWin, reinterpret_cast<LPARAM>(&f));
    if (f.area > 0 && f.w > 100 && f.h > 100) { g_W = f.w; g_H = f.h; }
}

// ---- 像素坐标绘制辅助 ------------------------------------------------------------------------------------------------

float g_alpha = 1.0f;
uint32_t col(uint32_t rgb, float a = 1.0f) {
    float v = a * g_alpha * 255.0f + 0.5f;
    return (rgb << 8) | static_cast<uint32_t>(v < 1.0f ? 1.0f : (v > 255.0f ? 255.0f : v));
}
void rectPx(float x, float y, float w, float h, uint32_t c) {
    float x0 = floorf(x + 0.5f), y0 = floorf(y + 0.5f), x1 = floorf(x + w + 0.5f), y1 = floorf(y + h + 0.5f);
    if (x1 <= x0 || y1 <= y0) return;
    drawRect(x0 / g_W, y0 / g_H, (x1 - x0) / g_W, (y1 - y0) / g_H, c);
}
void imagePx(int tex, float x, float y, float w, float h, float a) {
    float x0 = floorf(x + 0.5f), y0 = floorf(y + 0.5f);
    drawImage(tex, x0 / g_W, y0 / g_H, floorf(w + 0.5f) / g_W, floorf(h + 0.5f) / g_H, a * g_alpha);
}
void roundPx(float x, float y, float w, float h, float r, uint32_t c) {
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    int rows = static_cast<int>(ceilf(r));
    for (int i = 0; i < rows; ++i) {
        float dy = r - (i + 0.5f);
        float in = r - sqrtf(r * r - dy * dy > 0 ? r * r - dy * dy : 0);
        rectPx(x + in, y + i, w - 2 * in, 1, c);
        rectPx(x + in, y + h - i - 1, w - 2 * in, 1, c);
    }
    rectPx(x, y + rows, w, h - 2 * rows, c);
}
void triPx(float x, float y, float w, float h, int dir, uint32_t c) {
    int cols = static_cast<int>(ceilf(w));
    for (int i = 0; i < cols; ++i) {
        float hh = h * (1.0f - (i + 0.5f) / w);
        float cx = dir > 0 ? x + i : x + w - i - 1;
        rectPx(cx, y + (h - hh) / 2, 1, hh, c);
    }
}
void textPx(const char* t, float x, float y, float size, uint32_t c, int align) {
    drawText(t, x / g_W, y / g_H, size / g_H, c, align);
}

int utf8Decode(const char* s, uint32_t& cp) {
    unsigned char c0 = static_cast<unsigned char>(s[0]);
    if (c0 < 0x80) { cp = c0; return 1; }
    if ((c0 & 0xE0) == 0xC0 && s[1]) { cp = ((c0 & 0x1Fu) << 6) | (static_cast<unsigned char>(s[1]) & 0x3Fu); return 2; }
    if ((c0 & 0xF0) == 0xE0 && s[1] && s[2]) {
        cp = ((c0 & 0x0Fu) << 12) | ((static_cast<unsigned char>(s[1]) & 0x3Fu) << 6) | (static_cast<unsigned char>(s[2]) & 0x3Fu);
        return 3;
    }
    if ((c0 & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) {
        cp = ((c0 & 0x07u) << 18) | ((static_cast<unsigned char>(s[1]) & 0x3Fu) << 12) |
             ((static_cast<unsigned char>(s[2]) & 0x3Fu) << 6) | (static_cast<unsigned char>(s[3]) & 0x3Fu);
        return 4;
    }
    cp = c0;
    return 1;
}

bool isWideGlyph(uint32_t cp) {
    return (cp >= 0x1100 && cp <= 0x115F) || (cp >= 0x2E80 && cp <= 0xA4CF) ||
           (cp >= 0xAC00 && cp <= 0xD7A3) || (cp >= 0xF900 && cp <= 0xFAFF) ||
           (cp >= 0xFE10 && cp <= 0xFE6F) || (cp >= 0xFF00 && cp <= 0xFF60) ||
           (cp >= 0xFFE0 && cp <= 0xFFE6) || (cp >= 0x20000 && cp <= 0x3FFFF) ||
           (cp >= 0x3000 && cp <= 0x303F);
}

void clipWidth(char* dst, size_t cap, const char* src, int maxCols) {
    if (!cap) return;
    if (!src || !src[0]) { dst[0] = '\0'; return; }
    size_t i = 0, cutByte = 0;
    int cols = 0;
    int budget = maxCols > 3 ? maxCols - 3 : maxCols;
    bool overflow = false;
    while (src[i]) {
        uint32_t cp = 0;
        int step = utf8Decode(src + i, cp);
        int w = isWideGlyph(cp) ? 2 : 1;
        if (cols + w > maxCols) { overflow = true; break; }
        cols += w;
        i += static_cast<size_t>(step);
        if (cols <= budget) cutByte = i;
    }
    if (!overflow && i < cap) { memcpy(dst, src, i); dst[i] = '\0'; return; }
    size_t keep = overflow ? cutByte : i;
    if (keep + 4 > cap) {
        keep = cap > 4 ? cap - 4 : 0;
        while (keep > 0 && (static_cast<unsigned char>(src[keep]) & 0xC0) == 0x80) --keep;
    }
    memcpy(dst, src, keep);
    if (cap >= 4) memcpy(dst + keep, "...", 4);
    else dst[keep] = '\0';
}

void fmtTime(char* out, size_t cap, int64_t ms) {
    if (ms < 0) ms = 0;
    int64_t s = ms / 1000;
    if (s >= 3600) snprintf(out, cap, "%lld:%02lld:%02lld", (long long)(s / 3600), (long long)((s / 60) % 60), (long long)(s % 60));
    else snprintf(out, cap, "%lld:%02lld", (long long)(s / 60), (long long)(s % 60));
}

int artTexture(const std::string& path) {
    if (path.empty()) return -1;
    for (int i = 0; i < g_artCount; ++i)
        if (strcmp(g_arts[i].path, path.c_str()) == 0) return g_arts[i].tex;
    if (g_artCount >= 128) return -1;
    ArtTex& a = g_arts[g_artCount++];
    snprintf(a.path, sizeof a.path, "%s", path.c_str());
    a.tex = createTexture(path.c_str());
    return a.tex;
}

// ---- 网易云红毛玻璃悬浮歌曲卡片 --------------------------------------------------------------------------------------

void drawCard(const radio::Snapshot& snap) {
    const uint64_t now = GetTickCount64();
    const bool preview = now < g_previewUntilMs;
    if (!preview) {
        if (!snap.config.enabled || snap.config.cardMode == radio::CARD_OFF || !mediaHere()) return;
        if (snap.config.cardMode == radio::CARD_AUTO && now >= g_showUntilMs) return;
    }

    g_alpha = 1.0f;
    if (!preview && snap.config.cardMode == radio::CARD_AUTO && g_showUntilMs > now && (g_showUntilMs - now) < 400) {
        g_alpha = static_cast<float>(g_showUntilMs - now) / 400.0f;
    }

    const float s = (g_H / 1080.0f) * (snap.config.cardSize / 100.0f);
    const float W = 380 * s, H = 112 * s, margin = 28 * s;
    float x = 0, y = 0;
    switch (snap.config.cardPos) {
        case 0: x = g_W - margin - W; y = margin; break;
        case 1: x = margin;           y = margin; break;
        case 2: x = (g_W - W) / 2;    y = margin; break;
        case 3: x = g_W - margin - W; y = g_H - margin - H; break;
        case 4: x = margin;           y = g_H - margin - H; break;
        default: x = (g_W - W) / 2;   y = g_H - margin - H; break;
    }
    x += g_W * snap.config.cardNudgeX / 100.0f;
    y += g_H * snap.config.cardNudgeY / 100.0f;
    auto X = [&](float px) { return x + px * s; };
    auto Y = [&](float px) { return y + px * s; };

    const bool hasTrack = snap.hasTrack;
    const int bg = hasTrack ? artTexture(snap.bgPath) : -1;
    if (bg >= 0) {
        imagePx(bg, x, y, W, H, 1.0f);
    } else {
        roundPx(x, y, W, H, 8 * s, col(0x1C1315, 0.96f));
        rectPx(x + 8 * s, y, W - 16 * s, 2.5f * s, col(0xEC4141, 0.90f));
    }

    const int tex = hasTrack ? artTexture(snap.artPath) : -1;
    if (tex >= 0) {
        imagePx(tex, X(12), Y(12), 88 * s, 88 * s, 1.0f);
    } else {
        roundPx(X(12), Y(12), 88 * s, 88 * s, 6 * s, col(0xEC4141, 0.16f));
        roundPx(X(36), Y(36), 40 * s, 40 * s, 20 * s, col(0xEC4141, 0.80f));
        roundPx(X(49), Y(49), 14 * s, 14 * s, 7 * s, col(0x1C1315, 0.95f));
    }

    const float tx = X(112), tw = 256;
    char title[260], artist[160];
    const char* rawTitle = hasTrack ? snap.currentTrack.title.c_str() : "网易云车载电台";
    std::string fallbackSub = snap.loading ? "正在缓冲音频..." :
                              (snap.account.loggedIn ? ("已登录：" + snap.account.nickname) : "按 F5 打开网页扫码登录");
    const char* rawSub = hasTrack ? (snap.loading ? "正在缓冲..." : snap.currentTrack.artist.c_str()) : fallbackSub.c_str();
    clipWidth(title, sizeof title, rawTitle, static_cast<int>(tw / (16.0f * 0.56f)));
    clipWidth(artist, sizeof artist, rawSub, static_cast<int>(tw / (13.5f * 0.54f)));
    textPx(title, tx, Y(14), 16 * s, col(0xFFFFFF), 0);
    textPx(artist, tx, Y(37), 13.5f * s, col(0xFFFFFF, 0.74f), 0);

    const float cx = X(112 + tw / 2), cy = Y(70);
    static int icons[4] = {-2, -2, -2, -2};
    auto& eng = radio::RadioEngine::instance();
    if (icons[0] == -2 && eng.iconPath(0)[0]) {
        for (int i = 0; i < 4; ++i) icons[i] = createTexture(eng.iconPath(i));
    }
    const int btn = icons[snap.playing ? 1 : 0];
    if (btn >= 0 && icons[2] >= 0 && icons[3] >= 0) {
        imagePx(icons[2], cx - 51 * s, cy - 7 * s, 14 * s, 14 * s, 0.84f);
        imagePx(icons[3], cx + 37 * s, cy - 7 * s, 14 * s, 14 * s, 0.84f);
        imagePx(btn, cx - 16 * s, cy - 16 * s, 32 * s, 32 * s, 1.0f);
    } else {
        uint32_t grey = col(0xFFFFFF, 0.84f);
        rectPx(cx - 50 * s, cy - 6 * s, 2.5f * s, 12 * s, grey);
        triPx(cx - 47 * s, cy - 6 * s, 9 * s, 12 * s, -1, grey);
        triPx(cx + 38 * s, cy - 6 * s, 9 * s, 12 * s, 1, grey);
        rectPx(cx + 47.5f * s, cy - 6 * s, 2.5f * s, 12 * s, grey);
        roundPx(cx - 16 * s, cy - 16 * s, 32 * s, 32 * s, 16 * s, col(0xEC4141));
        if (snap.playing) {
            rectPx(cx - 5 * s, cy - 6 * s, 3.5f * s, 12 * s, col(0xFFFFFF));
            rectPx(cx + 1.5f * s, cy - 6 * s, 3.5f * s, 12 * s, col(0xFFFFFF));
        } else {
            triPx(cx - 3.5f * s, cy - 6.5f * s, 10 * s, 13 * s, 1, col(0xFFFFFF));
        }
    }

    const float by = Y(97), bx0 = X(146), bx1 = X(334);
    float frac = 0;
    if (hasTrack && snap.durMs > 0) {
        int64_t pos = snap.posMs;
        if (pos > snap.durMs) pos = snap.durMs;
        frac = static_cast<float>(pos) / static_cast<float>(snap.durMs);
        char a[16], b[16];
        fmtTime(a, sizeof a, pos);
        fmtTime(b, sizeof b, snap.durMs);
        textPx(a, X(140), Y(91), 11 * s, col(0xFFFFFF, 0.70f), 2);
        textPx(b, X(340), Y(91), 11 * s, col(0xFFFFFF, 0.70f), 0);
    }
    roundPx(bx0, by, bx1 - bx0, 4 * s, 2 * s, col(0xFFFFFF, 0.25f));
    if (frac > 0) roundPx(bx0, by, (bx1 - bx0) * frac, 4 * s, 2 * s, col(0xEC4141));
}

// ---- 独立游戏内中文菜单 (F5 / RB+十字键左，完全脱离 Kerosene) --------------------------------------------------------

void drawStandaloneMenu(const radio::Snapshot& snap, const std::vector<radio::Playlist>& pls) {
    if (!g_menuOpen) return;
    g_alpha = 1.0f;

    const float s = g_H / 1080.0f;
    const float W = 430 * s;
    const float x = 36 * s;
    const float y0 = 36 * s;
    const float hdrH = 66 * s;
    const float rowH = 31 * s;
    const float footH = 64 * s;
    const float totalH = hdrH + kMenuRowCount * rowH + footH;

    // 面板背景
    roundPx(x, y0, W, totalH, 10 * s, col(0x141218, 0.94f));
    // 网易云红顶栏
    roundPx(x, y0, W, hdrH, 10 * s, col(0xC21822, 0.96f));
    rectPx(x, y0 + hdrH - 10 * s, W, 10 * s, col(0xC21822, 0.96f));

    textPx("网易云车载电台", x + 16 * s, y0 + 12 * s, 21 * s, col(0xFFFFFF), 0);
    std::string accLine = snap.account.loggedIn
        ? ("已登录：" + snap.account.nickname + (snap.account.vipType > 0 ? " [VIP]" : ""))
        : "未登录 · 回车打开网页扫码登录";
    char accBuf[128];
    clipWidth(accBuf, sizeof accBuf, accLine.c_str(), 38);
    textPx(accBuf, x + 16 * s, y0 + 40 * s, 13 * s, col(0xFFE6E6, 0.92f), 0);
    textPx("F5 关闭", x + W - 14 * s, y0 + 16 * s, 12.5f * s, col(0xFFFFFF, 0.80f), 2);

    if (g_plSelIdx >= static_cast<int>(pls.size())) g_plSelIdx = 0;
    std::string selPlName = pls.empty() ? "正在加载..." : pls[static_cast<size_t>(g_plSelIdx)].name;

    const char* labels[kMenuRowCount] = {
        "打开网页扫码登录 / 选歌控制台",
        "启用车载电台联动",
        "车内自动播放触发方式",
        "切换歌单（←→选择，回车加载）",
        "播放 / 暂停",
        "下一首",
        "上一首",
        "播放模式",
        "电台音量",
        "音频音质",
        "下车 / 切台自动暂停",
        "手柄车内快捷键",
        "歌曲悬浮卡片显示",
        "卡片停靠位置",
        "卡片缩放比例",
        "预览歌曲卡片（8 秒）",
    };

    char vals[kMenuRowCount][96];
    snprintf(vals[0], sizeof vals[0], "127.0.0.1:%d >", snap.activeWebPort);
    snprintf(vals[1], sizeof vals[1], "%s", snap.config.enabled ? "开启" : "关闭");
    snprintf(vals[2], sizeof vals[2], "< %s >", kTriggerNames[snap.config.triggerMode]);
    {
        char plClip[72];
        clipWidth(plClip, sizeof plClip, selPlName.c_str(), 18);
        snprintf(vals[3], sizeof vals[3], "< %s >", plClip);
    }
    snprintf(vals[4], sizeof vals[4], "%s", snap.loading ? "缓冲中..." : (snap.playing ? "正在播放" : "已暂停"));
    snprintf(vals[5], sizeof vals[5], "Alt + →");
    snprintf(vals[6], sizeof vals[6], "Alt + ←");
    snprintf(vals[7], sizeof vals[7], "< %s >", kPlayModeNames[snap.config.playMode]);
    snprintf(vals[8], sizeof vals[8], "< %d%% >", snap.config.volume);
    snprintf(vals[9], sizeof vals[9], "< %s >", kQualityNames[snap.config.quality]);
    snprintf(vals[10], sizeof vals[10], "%s", snap.config.pauseOnExit ? "开启" : "关闭");
    snprintf(vals[11], sizeof vals[11], "< %s >", kPadNames[snap.config.padMode]);
    snprintf(vals[12], sizeof vals[12], "< %s >", kCardNames[snap.config.cardMode]);
    snprintf(vals[13], sizeof vals[13], "< %s >", kPosNames[snap.config.cardPos]);
    snprintf(vals[14], sizeof vals[14], "< %d%% >", snap.config.cardSize);
    snprintf(vals[15], sizeof vals[15], "点击预览");

    for (int i = 0; i < kMenuRowCount; ++i) {
        const float ry = y0 + hdrH + i * rowH;
        const bool sel = (i == g_menuSel);
        if (sel) {
            rectPx(x + 4 * s, ry + 1 * s, W - 8 * s, rowH - 2 * s, col(0xEC4141, 0.30f));
            rectPx(x + 4 * s, ry + 1 * s, 3.5f * s, rowH - 2 * s, col(0xEC4141, 1.0f));
        }
        uint32_t lc = sel ? col(0xFFFFFF, 1.0f) : col(0xDCD8E4, 0.90f);
        uint32_t vc = sel ? col(0xFF9C9C, 1.0f) : col(0x9E98AC, 0.92f);
        textPx(labels[i], x + 16 * s, ry + 7 * s, 14 * s, lc, 0);
        textPx(vals[i], x + W - 14 * s, ry + 7 * s, 13.5f * s, vc, 2);
    }

    // 底部实时状态栏
    const float fy = y0 + hdrH + kMenuRowCount * rowH;
    rectPx(x + 10 * s, fy, W - 20 * s, 1 * s, col(0xFFFFFF, 0.14f));
    std::string nowLine = snap.hasTrack
        ? ("曲目：" + snap.currentTrack.artist + " - " + snap.currentTrack.title)
        : ("状态：" + snap.statusHint);
    char nowClip[160];
    clipWidth(nowClip, sizeof nowClip, nowLine.c_str(), 44);
    textPx(nowClip, x + 14 * s, fy + 10 * s, 13 * s, col(0xFFFFFF, 0.88f), 0);

    char subLine[160];
    snprintf(subLine, sizeof subLine, "电台：%s   |   ↑↓选择  ←→调整  回车确认", snap.gameRadioText.c_str());
    textPx(subLine, x + 14 * s, fy + 34 * s, 12 * s, col(0xA6A0B5, 0.85f), 0);
}

void handleMenuAction(int sel, int dir, const std::vector<radio::Playlist>& pls) {
    // dir: 0=Enter, -1=Left, +1=Right
    auto& eng = radio::RadioEngine::instance();
    radio::Config cfg = eng.getConfig();
    bool cfgChanged = false;

    switch (sel) {
        case 0:
            if (dir == 0) openWebBrowser();
            break;
        case 1:
            cfg.enabled = !cfg.enabled;
            cfgChanged = true;
            break;
        case 2:
            cfg.triggerMode = (cfg.triggerMode + (dir == 0 ? 1 : dir) + 4) % 4;
            cfgChanged = true;
            break;
        case 3:
            if (!pls.empty()) {
                if (dir != 0) {
                    g_plSelIdx = (g_plSelIdx + dir + static_cast<int>(pls.size())) % static_cast<int>(pls.size());
                } else {
                    const auto& p = pls[static_cast<size_t>(g_plSelIdx)];
                    eng.loadPlaylistAsync(p.id, true);
                    showNotification(("网易云电台：正在加载歌单「" + p.name + "」").c_str());
                    showCardMs(7000);
                }
            }
            break;
        case 4:
            if (dir == 0) { eng.togglePlayPause(); if (g_inCar) g_ride = true; showCardMs(); }
            break;
        case 5:
            if (dir == 0) { eng.next(false); showCardMs(); }
            break;
        case 6:
            if (dir == 0) { eng.prev(); showCardMs(); }
            break;
        case 7:
            cfg.playMode = (cfg.playMode + (dir == 0 ? 1 : dir) + 3) % 3;
            cfgChanged = true;
            break;
        case 8: {
            int step = (dir == 0) ? 5 : (dir * 5);
            cfg.volume = cfg.volume + step;
            if (cfg.volume < 0) cfg.volume = 0;
            if (cfg.volume > 100) cfg.volume = 100;
            cfgChanged = true;
            break;
        }
        case 9:
            cfg.quality = (cfg.quality + (dir == 0 ? 1 : dir) + 3) % 3;
            cfgChanged = true;
            break;
        case 10:
            cfg.pauseOnExit = !cfg.pauseOnExit;
            cfgChanged = true;
            break;
        case 11:
            cfg.padMode = (cfg.padMode + (dir == 0 ? 1 : dir) + 3) % 3;
            cfgChanged = true;
            break;
        case 12:
            cfg.cardMode = (cfg.cardMode + (dir == 0 ? 1 : dir) + 3) % 3;
            cfgChanged = true;
            break;
        case 13:
            cfg.cardPos = (cfg.cardPos + (dir == 0 ? 1 : dir) + 6) % 6;
            cfgChanged = true;
            g_previewUntilMs = GetTickCount64() + 8000;
            break;
        case 14: {
            int step = (dir == 0) ? 10 : (dir * 10);
            cfg.cardSize += step;
            if (cfg.cardSize < 50) cfg.cardSize = 50;
            if (cfg.cardSize > 200) cfg.cardSize = 200;
            cfgChanged = true;
            g_previewUntilMs = GetTickCount64() + 8000;
            break;
        }
        case 15:
            if (dir == 0) g_previewUntilMs = GetTickCount64() + 8000;
            break;
    }
    if (cfgChanged) eng.updateConfig(cfg);
}

bool safeNow() {
    if (!PLAYER::PLAYER_PED_ID().valid()) return false;
    if (DLC::GET_IS_LOADING_SCREEN_ACTIVE()) return false;
    if (!CAM::IS_SCREEN_FADED_IN()) return false;
    return true;
}

std::string resolveDataDir() {
    wchar_t modPath[MAX_PATH]{};
    // ViceHook shadow-copies .asi plugins into %TEMP%\ViceHook\<pid>-N\, whereas ViceHook.dll itself
    // always stays loaded directly from the real Larp\mods\ directory on H:.
    HMODULE anchor = GetModuleHandleW(L"ViceHook.dll");
    if (!anchor) anchor = g_hModule;
    if (anchor && GetModuleFileNameW(anchor, modPath, MAX_PATH) > 0) {
        std::wstring p(modPath);
        size_t sl = p.find_last_of(L"\\/");
        if (sl != std::wstring::npos) {
            return radio::utf8FromWide(p.substr(0, sl + 1) + L"NetEaseRadio\\");
        }
    }
    return "NetEaseRadio\\";
}

void scriptMain() {
    auto& eng = radio::RadioEngine::instance();
    eng.setToastCallback([](const char* utf8) { showNotification(utf8); });
    eng.start(resolveDataDir(), true);
    int port = radio::WebServer::instance().start(eng.getConfig().webPort);

    if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) {
        g_getPad = reinterpret_cast<GetPadFn>(GetProcAddress(vh, "getPadState"));
    }

    char initMsg[160];
    snprintf(initMsg, sizeof initMsg, "网易云车载电台已加载（按 F5 打开菜单，网页控制台 http://127.0.0.1:%d）", port);
    logLine(initMsg);

    uint64_t lastPollMs = 0;
    while (!g_exiting.load()) {
        const uint64_t now = GetTickCount64();
        if (now - g_lastWinMs > 2000) {
            g_lastWinMs = now;
            readWindow();
        }

        const radio::Snapshot snap = eng.getSnapshot();
        const std::vector<radio::Playlist> pls = eng.getPlaylists();

        // 1. 消费键盘队列
        while (true) {
            KeyEvt ev{};
            {
                std::lock_guard<std::mutex> lk(g_keyMu);
                if (g_keyQueue.empty()) break;
                ev = g_keyQueue.front();
                g_keyQueue.pop();
            }
            if (ev == KE_TOGGLE_MENU) {
                g_menuOpen = !g_menuOpen;
            } else if (ev == KE_ALT_PLAY) {
                eng.togglePlayPause();
                if (g_inCar) g_ride = true;
                showCardMs();
            } else if (ev == KE_ALT_NEXT) {
                eng.next(false);
                showCardMs();
            } else if (ev == KE_ALT_PREV) {
                eng.prev();
                showCardMs();
            } else if (g_menuOpen) {
                if (ev == KE_UP)    g_menuSel = (g_menuSel - 1 + kMenuRowCount) % kMenuRowCount;
                if (ev == KE_DOWN)  g_menuSel = (g_menuSel + 1) % kMenuRowCount;
                if (ev == KE_LEFT)  handleMenuAction(g_menuSel, -1, pls);
                if (ev == KE_RIGHT) handleMenuAction(g_menuSel, +1, pls);
                if (ev == KE_ENTER) handleMenuAction(g_menuSel, 0, pls);
                if (ev == KE_BACK)  g_menuOpen = false;
            }
        }

        // 2. 处理手柄输入（RB+左开菜单；菜单开启时导航；车内 R3+十字键切歌）
        if (g_getPad) {
            Pad p{};
            if (g_getPad(&p)) {
                unsigned short cur = p.buttons, pressed = cur & ~g_prevPad;
                g_prevPad = cur;
                if ((cur & kRB) && (pressed & kLeft)) {
                    g_menuOpen = !g_menuOpen;
                } else if (g_menuOpen) {
                    if (pressed & kUp)    g_menuSel = (g_menuSel - 1 + kMenuRowCount) % kMenuRowCount;
                    if (pressed & kDown)  g_menuSel = (g_menuSel + 1) % kMenuRowCount;
                    if (pressed & kLeft)  handleMenuAction(g_menuSel, -1, pls);
                    if (pressed & kRight) handleMenuAction(g_menuSel, +1, pls);
                    if (pressed & kA)     handleMenuAction(g_menuSel, 0, pls);
                    if (pressed & kB)     g_menuOpen = false;
                } else if (snap.config.enabled && g_inCar && snap.config.padMode != radio::PAD_OFF) {
                    if (snap.config.padMode == radio::PAD_RS_DPAD) {
                        if (cur & kRS) {
                            blockGameInput(VH_BLOCK_PAD_NAV);
                            if (pressed & kUp)    { eng.togglePlayPause(); g_played = true; g_ride = true; showCardMs(); }
                            if (pressed & kRight) { eng.next(false); showCardMs(); }
                            if (pressed & kLeft)  { eng.prev(); showCardMs(); }
                        }
                    } else if (snap.config.padMode == radio::PAD_AX && mediaHere()) {
                        if (pressed & kA) { eng.togglePlayPause(); g_played = true; g_ride = true; showCardMs(); }
                        if (pressed & kX) { eng.next(false); showCardMs(); }
                    }
                }
            } else {
                g_prevPad = 0;
            }
        }

        if (g_menuOpen) {
            blockGameInput(VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV);
        }

        // 3. 切歌/播放状态变化时自动弹出卡片
        int64_t curTid = snap.hasTrack ? snap.currentTrack.id : -1;
        if (curTid != g_lastTrackId || snap.playing != g_lastPlaying) {
            g_lastTrackId = curTid;
            g_lastPlaying = snap.playing;
            if (mediaHere()) showCardMs();
        }

        // 4. 每 250ms 检查载具与游戏电台状态
        if (now - lastPollMs >= 250) {
            lastPollMs = now;
            if (safeNow()) {
                bool inCar = PED::IS_PED_IN_ANY_VEHICLE(PLAYER::PLAYER_PED_ID(), FALSE, FALSE, FALSE) != FALSE;
                bool wasInCar = g_inCar;
                g_inCar = inCar;

                int ridx = -1;
                bool rOff = false, rOnDemand = false;
                std::string radioTxt = "步行中";
                if (inCar) {
                    ridx = AUDIO::GET_PLAYER_RADIO_STATION_INDEX();
                    rOff = (ridx < 0 || ridx > 254);
                    rOnDemand = (ridx == kOnDemandIndex);
                    if (rOnDemand) radioTxt = "ON DEMAND 频道";
                    else if (rOff) radioTxt = "车内电台已关闭";
                    else radioTxt = "游戏电台 #" + std::to_string(ridx);
                }
                eng.setGameState(inCar, radioTxt);

                if (wasInCar && !inCar && g_ride && !g_wanted) {
                    if (snap.config.enabled && snap.config.pauseOnExit && snap.playing) eng.pause();
                    g_ride = false;
                }

                if (!snap.config.enabled) {
                    g_wanted = false;
                    g_played = false;
                } else {
                    bool want = false;
                    if (inCar) {
                        if (snap.config.triggerMode == radio::TRIG_RADIO_OFF) want = rOff;
                        else if (snap.config.triggerMode == radio::TRIG_ON_DEMAND) want = rOnDemand;
                        else if (snap.config.triggerMode == radio::TRIG_ANY_VEHICLE) want = true;
                    }
                    if (want && !g_wanted) {
                        g_played = false;
                        showCardMs(8000);
                    }
                    if (want) {
                        if (!g_played) {
                            g_played = true;
                            g_ride = true;
                            if (!snap.playing) eng.play();
                        }
                    } else if (g_wanted) {
                        if (snap.config.pauseOnExit && snap.playing) eng.pause();
                        g_ride = false;
                    }
                    g_wanted = want;
                }
            }
        }

        // 5. 绘制歌曲卡片与独立菜单
        drawCard(snap);
        drawStandaloneMenu(snap, pls);

        scriptWait(0);
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID /*lpReserved*/) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        g_hModule = hModule;
        g_exiting.store(false);
        scriptRegister(hModule, scriptMain);
        keyboardHandlerRegister(onKeyboard);
    } else if (reason == DLL_PROCESS_DETACH) {
        g_exiting.store(true);
        keyboardHandlerUnregister(onKeyboard);
        scriptUnregister(hModule);
        radio::WebServer::instance().stop();
        radio::RadioEngine::instance().stop();
    }
    return TRUE;
}
