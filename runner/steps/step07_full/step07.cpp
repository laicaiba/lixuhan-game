// ============================================================================
//  STEP 07 · 完整版（把所有零件焊在一起）
// ----------------------------------------------------------------------------
//  在这一步之前，游戏已经能跑能跳能撞了，但还缺三样"游戏感"：
//
//    1) 奖励反馈 —— 金币、得分飘字、吃币的粒子
//    2) 打击反馈 —— 撞击爆炸粒子、屏幕震动、低频噪音音效
//    3) 流程闭环 —— 标题页 -> 游戏中 -> 暂停 -> 结算 -> 再来一局
//
//  这一步还补上了两块工程性的东西：
//    · 音效：不读任何素材文件，运行时用数学函数合成 WAV 数据（方波 + 噪声），
//            再用 PlaySound(SND_MEMORY | SND_ASYNC) 异步播放，零资源依赖
//    · 存档：把最高分写进 exe 同目录的 highscore.txt
//
//  ---------------------------------------------------------------------------
//  整个程序按"板块"可以切成下面 7 块，文件夹里的每一步都能单独编译运行：
//
//    A. 常量与随机数        W / H / GROUND_Y / 物理参数 / frand()
//    B. GDI 绘制工具        Lerp / GetBrush / FillRectC / FillRound / DrawTextC
//    C. 音效合成            MakeWav / PlaySnd
//    D. 场景层              天空(预渲染) / 城市(视差) / 辉光 / 地面(滚动)
//    E. 实体层              玩家 / 障碍 / 金币 / 粒子
//    F. 逻辑层              输入 / 物理 / 生成 / 碰撞 / 状态机
//    G. 外壳                窗口 / 消息循环 / 双缓冲 / 主循环
//  ---------------------------------------------------------------------------
//
//  编译（VS 开发者命令行）：
//    cl /utf-8 /EHsc /O2 step07.cpp /link /SUBSYSTEM:WINDOWS ^
//       user32.lib gdi32.lib winmm.lib /OUT:Step07.exe
//
//  操作：空格 / ↑ / W  —  跳跃（空中再按一次 = 二段跳）
//        S / ↓         —  下蹲（躲无人机），空中按可加速下落
//        ESC / P       —  暂停
// ============================================================================
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include <vector>
#include <string>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <algorithm>
#include <unordered_map>

#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

// ---------------------------------------------------------------- 常量 ----
static const int   W         = 960;
static const int   H         = 540;
static const int   GROUND_Y  = 448;

static const float PW        = 34.0f;   // 玩家宽
static const float PH        = 52.0f;   // 站立高
static const float PH_DUCK   = 30.0f;   // 蹲下高
static const float PX        = 150.0f;  // 玩家固定横坐标
static const float GRAVITY   = 2650.0f;
static const float JUMP_V    = -900.0f;
static const float JUMP2_V   = -790.0f;
static const float CITY_SPAN = 1600.0f;

// ---------------------------------------------------------------- 工具 ----
static unsigned int g_seed = 0x9E3779B9u;
static float frand()
{
    g_seed ^= g_seed << 13; g_seed ^= g_seed >> 17; g_seed ^= g_seed << 5;
    return (g_seed & 0xFFFFFFu) / 16777216.0f;
}

static COLORREF Lerp(COLORREF a, COLORREF b, float t)
{
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    int ar = GetRValue(a), ag = GetGValue(a), ab = GetBValue(a);
    int br = GetRValue(b), bg = GetGValue(b), bb = GetBValue(b);
    return RGB((int)(ar + (br - ar) * t),
               (int)(ag + (bg - ag) * t),
               (int)(ab + (bb - ab) * t));
}

static HBRUSH GetBrush(COLORREF c)
{
    static std::unordered_map<COLORREF, HBRUSH> cache;
    auto it = cache.find(c);
    if (it != cache.end()) return it->second;
    HBRUSH b = CreateSolidBrush(c);
    cache[c] = b;
    return b;
}

static HPEN GetPen(COLORREF c)
{
    static std::unordered_map<COLORREF, HPEN> cache;
    auto it = cache.find(c);
    if (it != cache.end()) return it->second;
    HPEN p = CreatePen(PS_SOLID, 1, c);
    cache[c] = p;
    return p;
}

static void FillRectC(HDC dc, int x, int y, int w, int h, COLORREF c)
{
    if (w <= 0 || h <= 0) return;
    RECT r = { x, y, x + w, y + h };
    FillRect(dc, &r, GetBrush(c));
}

static void FillRound(HDC dc, int x, int y, int w, int h, int rad, COLORREF c)
{
    if (w <= 0 || h <= 0) return;
    HGDIOBJ ob = SelectObject(dc, GetBrush(c));
    HGDIOBJ op = SelectObject(dc, GetPen(c));
    RoundRect(dc, x, y, x + w, y + h, rad, rad);
    SelectObject(dc, ob);
    SelectObject(dc, op);
}

static void FillCircle(HDC dc, int x, int y, int w, int h, COLORREF c)
{
    if (w <= 0 || h <= 0) return;
    HGDIOBJ ob = SelectObject(dc, GetBrush(c));
    HGDIOBJ op = SelectObject(dc, GetPen(c));
    Ellipse(dc, x, y, x + w, y + h);
    SelectObject(dc, ob);
    SelectObject(dc, op);
}

static void DrawTextC(HDC dc, const wchar_t* s, int cx, int y, HFONT f, COLORREF c)
{
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    SIZE sz; GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
    TextOutW(dc, cx - sz.cx / 2, y, s, (int)wcslen(s));
    SelectObject(dc, of);
}

static void DrawTextL(HDC dc, const wchar_t* s, int x, int y, HFONT f, COLORREF c)
{
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    TextOutW(dc, x, y, s, (int)wcslen(s));
    SelectObject(dc, of);
}

// ---------------------------------------------------------------- 音效 ----
struct Sound { std::vector<char> data; };

static std::vector<char> MakeWav(float f0, float f1, float dur, float vol, int shape)
{
    const int SR = 22050;
    int n = (int)(SR * dur);
    if (n < 16) n = 16;
    std::vector<short> pcm(n);

    double phase = 0.0;
    for (int i = 0; i < n; ++i) {
        float t = (float)i / (float)n;
        float f = f0 + (f1 - f0) * t;
        phase += 2.0 * 3.14159265358979 * f / SR;
        float env = (1.0f - t) * (1.0f - t);
        float s;
        if (shape == 0)      s = (float)sin(phase);
        else if (shape == 1) s = (fmodf((float)phase, 6.2831853f) < 3.14159265f) ? 1.0f : -1.0f;
        else                 s = (float)(sin(phase) * 0.6 + ((g_seed >> 8) & 0xFF) / 255.0f * 0.4 - 0.2);
        pcm[i] = (short)(s * env * vol * 30000.0f);
    }

    int dataSize = n * 2;
    std::vector<char> wav(44 + dataSize, 0);
    unsigned char* p = (unsigned char*)wav.data();

    auto w32 = [&](int off, unsigned int v) { memcpy(p + off, &v, 4); };
    auto w16 = [&](int off, unsigned short v) { memcpy(p + off, &v, 2); };

    memcpy(p + 0, "RIFF", 4);
    w32(4, (unsigned int)(36 + dataSize));
    memcpy(p + 8, "WAVEfmt ", 8);
    w32(16, 16);
    w16(20, 1);                       // PCM
    w16(22, 1);                       // mono
    w32(24, SR);
    w32(28, SR * 2);
    w16(32, 2);
    w16(34, 16);
    memcpy(p + 36, "data", 4);
    w32(40, (unsigned int)dataSize);
    memcpy(p + 44, pcm.data(), dataSize);
    return wav;
}

static Sound g_sndJump, g_sndJump2, g_sndCoin, g_sndHit, g_sndStart;

static void PlaySnd(const Sound& s)
{
    if (!s.data.empty())
        PlaySoundA(s.data.data(), NULL, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

// ---------------------------------------------------------------- 状态 ----
enum GameMode { M_MENU = 0, M_PLAY = 1, M_PAUSE = 2, M_OVER = 3 };

struct Building { float x, w, h; };

struct Obstacle { int type; float x, y, w, h; };

struct Coin { float x, y; float spin; };

struct Particle {
    float x, y, vx, vy;
    float life, maxLife, size;
    COLORREF col;
    int grav;
};

struct GameState {
    int   mode = M_MENU;
    float camX = 0.0f;
    float speed = 340.0f;
    float time = 0.0f;
    float score = 0.0f;
    int   coins = 0;
    int   best = 0;
    float py = (float)GROUND_Y;
    float pyv = 0.0f;
    int   jumps = 0;
    bool  onGround = true;
    bool  duck = false;
    float anim = 0.0f;
    float shake = 0.0f;
    float overTime = 0.0f;
    float spawnX = 0.0f;

    std::vector<Obstacle> obs;
    std::vector<Coin>     cns;
    std::vector<Particle> ps;
};

static GameState g_game;
static std::vector<Building> g_buildings;

static bool g_keyDown[256];
static bool g_keyHit[256];

// ---------------------------------------------------------------- GDI ----
static HWND     g_hwnd = NULL;
static HDC      g_memDC = NULL;
static HBITMAP  g_memBmp = NULL;
static unsigned char* g_bits = NULL;
static HDC      g_bgDC = NULL;
static HBITMAP  g_bgBmp = NULL;

static HFONT g_fTitle = NULL, g_fHuge = NULL, g_fSub = NULL,
             g_fUI = NULL, g_fSmall = NULL, g_fScore = NULL;

static HFONT MakeFont(int size, int weight, const wchar_t* face)
{
    return CreateFontW(size, 0, 0, 0, weight, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}

// --------------------------------------------------------------- 场景 ----
static void InitCity()
{
    g_buildings.clear();
    float x = -40.0f;
    while (x < CITY_SPAN) {
        Building b;
        b.w = 44.0f + frand() * 76.0f;
        b.h = 60.0f + frand() * 165.0f;
        b.x = x;
        g_buildings.push_back(b);
        x += b.w + 4.0f + frand() * 26.0f;
    }
}

static void BuildBackground()
{
    HDC dc = g_bgDC;

    // 天空渐变
    for (int y = 0; y < GROUND_Y; ++y) {
        float t = (float)y / (float)GROUND_Y;
        COLORREF c;
        if (t < 0.62f) c = Lerp(RGB(6, 8, 26), RGB(34, 19, 62), t / 0.62f);
        else           c = Lerp(RGB(34, 19, 62), RGB(92, 26, 76), (t - 0.62f) / 0.38f);
        FillRectC(dc, 0, y, W, 1, c);
    }
    FillRectC(dc, 0, GROUND_Y, W, H - GROUND_Y, RGB(8, 6, 18));

    // 星星
    for (int i = 0; i < 260; ++i) {
        int x = (int)(frand() * W);
        int y = (int)(frand() * (GROUND_Y - 150));
        float b = frand();
        int s = (b > 0.93f) ? 2 : 1;
        COLORREF c;
        if (b > 0.85f)      c = RGB(255, 255, 255);
        else if (b > 0.45f) c = RGB(168, 178, 240);
        else                c = RGB(78, 88, 140);
        FillRectC(dc, x, y, s, s, c);
    }

    // 月亮 + 光晕
    int mx = 792, my = 112, mr = 46;
    for (int r = mr + 84; r >= mr; r -= 2) {
        float a = 1.0f - (float)(r - mr) / 84.0f;
        a = a * a * 0.30f;
        COLORREF c = Lerp(RGB(46, 26, 70), RGB(255, 238, 196), a);
        FillCircle(dc, mx - r, my - r, r * 2, r * 2, c);
    }
    FillCircle(dc, mx - mr, my - mr, mr * 2, mr * 2, RGB(255, 243, 209));
    FillCircle(dc, mx - 14, my - 12, 18, 18, RGB(238, 224, 190));
    FillCircle(dc, mx + 6,  my + 10, 13, 13, RGB(240, 226, 192));
    FillCircle(dc, mx + 2,  my - 20, 9,  9,  RGB(244, 232, 198));
}

// --------------------------------------------------------------- 绘制 ----
static void DrawCity(HDC dc)
{
    float off = fmodf(g_game.camX * 0.30f, CITY_SPAN);

    for (int pass = 0; pass < 2; ++pass) {
        for (size_t i = 0; i < g_buildings.size(); ++i) {
            const Building& b = g_buildings[i];
            int bx = (int)(b.x - off + pass * CITY_SPAN);
            int bw = (int)b.w;
            if (bx > W || bx + bw < 0) continue;
            int by = GROUND_Y - (int)b.h;

            FillRectC(dc, bx, by, bw, (int)b.h, RGB(12, 8, 28));
            FillRectC(dc, bx, by, bw, 2, RGB(48, 28, 78));

            for (int wy = by + 10; wy < GROUND_Y - 14; wy += 20) {
                for (int wx = bx + 8; wx < bx + bw - 8; wx += 16) {
                    unsigned hh = (unsigned)(wx * 73856093u ^ wy * 19349663u ^ (unsigned)(size_t)i * 83492791u);
                    if ((hh & 15u) == 0u)      FillRectC(dc, wx, wy, 4, 6, RGB(226, 168, 96));
                    else if ((hh & 31u) == 1u) FillRectC(dc, wx, wy, 4, 6, RGB(62, 128, 158));
                }
            }
        }
    }
}

static void DrawAtmosphere(HDC dc)
{
    // 地平线辉光
    COLORREF base = RGB(92, 26, 76);
    for (int i = 0; i < 44; ++i) {
        float t = 1.0f - (float)i / 44.0f;
        COLORREF c = Lerp(base, RGB(90, 235, 255), t * t * 0.34f);
        FillRectC(dc, 0, GROUND_Y - 44 + i, W, 1, c);
    }
}

static void DrawGround(HDC dc)
{
    FillRectC(dc, 0, GROUND_Y, W, H - GROUND_Y, RGB(9, 6, 20));
    FillRectC(dc, 0, GROUND_Y, W, 3, RGB(84, 246, 255));
    FillRectC(dc, 0, GROUND_Y + 3, W, 2, RGB(26, 116, 140));
    FillRectC(dc, 0, GROUND_Y + 5, W, 1, RGB(14, 60, 78));

    float gs = 74.0f;
    float off = fmodf(g_game.camX, gs);
    for (float x = -off; x < W; x += gs) {
        int xi = (int)x;
        FillRectC(dc, xi, GROUND_Y + 6, 2, 12, RGB(30, 150, 190));
        FillRectC(dc, xi, GROUND_Y + 18, 2, H - GROUND_Y - 18, RGB(24, 18, 46));
    }
    for (int y = GROUND_Y + 40; y < H; y += 26) {
        FillRectC(dc, 0, y, W, 1, RGB(22, 16, 40));
    }
}

static void DrawCoins(HDC dc)
{
    for (size_t i = 0; i < g_game.cns.size(); ++i) {
        const Coin& c = g_game.cns[i];
        int cx = (int)(c.x - g_game.camX);
        if (cx < -30 || cx > W + 30) continue;
        int cy = (int)c.y;

        float sw = fabsf(cosf(c.spin));          // 旋转的宽度收缩
        int   rw = (int)(11.0f * sw) + 2;

        FillCircle(dc, cx - rw - 3, cy - 14, (rw + 3) * 2, 28, RGB(70, 52, 16));
        FillCircle(dc, cx - rw, cy - 11, rw * 2, 22, RGB(255, 206, 66));
        if (rw > 4) {
            FillCircle(dc, cx - rw + 2, cy - 9, (rw - 2) * 2, 18, RGB(255, 238, 150));
            FillCircle(dc, cx - rw / 2, cy - 6, rw, 12, RGB(255, 249, 214));
        }
    }
}

static void DrawObstacles(HDC dc)
{
    for (size_t i = 0; i < g_game.obs.size(); ++i) {
        const Obstacle& o = g_game.obs[i];
        int x = (int)(o.x - g_game.camX);
        if (x < -80 || x > W + 80) continue;
        int y = (int)o.y, w = (int)o.w, h = (int)o.h;

        if (o.type == 2) {
            // 无人机
            COLORREF hot = RGB(255, 96, 140);
            FillRound(dc, x - 3, y - 3, w + 6, h + 6, 12, RGB(74, 22, 44));
            FillRound(dc, x, y, w, h, 10, hot);
            FillRound(dc, x + 3, y + 3, w - 6, h - 6, 8, RGB(46, 12, 30));
            // 螺旋桨
            FillRectC(dc, x - 6, y + 2, w + 12, 3, RGB(255, 150, 180));
            FillRectC(dc, x + w / 2 - 2, y - 6, 4, 8, RGB(255, 150, 180));
            // 眼
            int pulse = (int)((sinf(g_game.time * 9.0f) * 0.5f + 0.5f) * 2);
            FillCircle(dc, x + w / 2 - 8 - pulse, y + h / 2 - 8 - pulse,
                       16 + pulse * 2, 16 + pulse * 2, RGB(255, 60, 90));
            FillCircle(dc, x + w / 2 - 4, y + h / 2 - 4, 8, 8, RGB(255, 236, 200));
        } else {
            // 地面桩
            COLORREF hot = (o.type == 1) ? RGB(255, 70, 110) : RGB(255, 128, 60);
            FillRound(dc, x - 3, y - 3, w + 6, h + 6, 8, RGB(66, 18, 40));
            FillRound(dc, x, y, w, h, 6, hot);
            FillRound(dc, x + 3, y + 3, w - 6, h - 6, 4, RGB(44, 12, 30));
            // 内部警示条
            for (int yy = y + 8; yy < y + h - 8; yy += 14) {
                FillRectC(dc, x + 7, yy, w - 14, 3, Lerp(hot, RGB(255, 240, 200), 0.35f));
            }
            // 顶端亮边
            FillRectC(dc, x + 2, y + 2, w - 4, 2, RGB(255, 232, 210));
        }
    }
}

static void DrawPlayer(HDC dc)
{
    GameState& g = g_game;
    float h = g.duck ? PH_DUCK : PH;
    int x = (int)PX;
    int y = (int)(g.py - h);
    int hh = (int)h;

    COLORREF glow  = RGB(34, 116, 156);
    COLORREF body  = RGB(76, 232, 255);
    COLORREF inner = RGB(13, 42, 72);
    COLORREF eye   = RGB(255, 255, 255);

    // 残影（速度感）
    if (g.mode == M_PLAY && g.speed > 520.0f) {
        float a = (g.speed - 520.0f) / 380.0f;
        int len = (int)(18 + a * 40);
        for (int i = 1; i <= 3; ++i) {
            COLORREF c = Lerp(RGB(10, 8, 24), glow, 0.10f * i * a);
            FillRound(dc, x - i * (len / 3), y + 6, (int)PW - 6, hh - 12, 8, c);
        }
    }

    if (g.duck) {
        FillRound(dc, x - 2, y - 2, (int)PW + 4, hh + 4, 12, glow);
        FillRound(dc, x, y, (int)PW, hh, 10, body);
        FillRound(dc, x + 4, y + 4, (int)PW - 8, hh - 8, 8, inner);
        FillRectC(dc, x + (int)PW - 13, y + 8, 6, 5, eye);
        FillRectC(dc, x + (int)PW - 13, y + 17, 5, 4, RGB(120, 220, 240));
        FillRectC(dc, x + 6, y + hh - 8, 4, 4, RGB(255, 180, 60));
    } else {
        bool air = !g.onGround;
        int swing = air ? 3 : (int)(sinf(g.anim) * 4.5f);
        int lift  = air ? -3 : 0;

        // 腿
        FillRound(dc, x + 8 + swing,  y + 38, 7, 14 + lift, 3, RGB(38, 152, 194));
        FillRound(dc, x + 19 - swing, y + 38, 7, 14 + lift, 3, RGB(38, 152, 194));
        FillRectC(dc, x + 7 + swing,  y + 50, 9, 3, RGB(120, 240, 255));
        FillRectC(dc, x + 18 - swing, y + 50, 9, 3, RGB(120, 240, 255));

        // 身体
        FillRound(dc, x + 2, y + 11, 30, 30, 9, glow);
        FillRound(dc, x + 3, y + 12, 28, 28, 8, body);
        FillRound(dc, x + 6, y + 15, 22, 22, 6, inner);
        FillRectC(dc, x + 14, y + 21, 7, 7, RGB(255, 186, 66));

        // 头
        FillRound(dc, x + 5, y - 1, 24, 17, 6, glow);
        FillRound(dc, x + 6, y, 22, 16, 6, body);
        FillRound(dc, x + 8, y + 2, 18, 12, 4, inner);
        FillRectC(dc, x + 11, y + 6, 4, 4, eye);
        FillRectC(dc, x + 19, y + 6, 4, 4, eye);
    }
}

static void DrawParticles(HDC dc)
{
    for (size_t i = 0; i < g_game.ps.size(); ++i) {
        const Particle& p = g_game.ps[i];
        float a = p.life / p.maxLife;
        int s = (int)(p.size * (0.35f + a * 0.65f));
        if (s < 1) s = 1;
        COLORREF c = Lerp(RGB(10, 8, 24), p.col, a);
        FillRectC(dc, (int)p.x, (int)p.y, s, s, c);
    }
}

static void DrawHUD(HDC dc)
{
    wchar_t buf[128];

    swprintf_s(buf, L"%d", (int)g_game.score);
    DrawTextL(dc, buf, 30, 20, g_fScore, RGB(120, 244, 255));

    swprintf_s(buf, L"最高  %d", g_game.best);
    DrawTextL(dc, buf, 34, 74, g_fSmall, RGB(128, 140, 196));

    swprintf_s(buf, L"◆ %d", g_game.coins);
    DrawTextL(dc, buf, 34, 98, g_fSmall, RGB(255, 206, 96));

    // 右上：速度
    int spd = (int)((g_game.speed - 340.0f) / 5.6f);
    if (spd < 0) spd = 0;
    swprintf_s(buf, L"%d km/h", spd);
    DrawTextL(dc, buf, W - 150, 30, g_fSmall, RGB(120, 136, 190));
}

static void DrawMenu(HDC dc)
{
    // 顶部压暗
    for (int i = 0; i < 210; ++i)
        FillRectC(dc, 0, i, W, 1, Lerp(RGB(6, 8, 26), RGB(10, 6, 26), 0.65f));

    DrawTextC(dc, L"NEON  RUNNER", W / 2 + 3, 96, g_fTitle, RGB(20, 40, 80));
    DrawTextC(dc, L"NEON  RUNNER", W / 2, 93, g_fTitle, RGB(96, 244, 255));

    DrawTextC(dc, L"霓  虹  跑  酷", W / 2, 172, g_fSub, RGB(255, 130, 170));

    DrawTextC(dc, L"[空格] / [↑] / [W]   跳跃 · 空中再按一次二段跳", W / 2, 250, g_fUI, RGB(176, 200, 230));
    DrawTextC(dc, L"[S] / [↓]            下蹲，躲避低空无人机", W / 2, 282, g_fUI, RGB(176, 200, 230));
    DrawTextC(dc, L"[ESC] / [P]          暂停", W / 2, 314, g_fUI, RGB(176, 200, 230));

    int blink = (int)(g_game.anim * 2.4f) % 2;
    COLORREF c = blink ? RGB(255, 226, 120) : RGB(140, 118, 60);
    DrawTextC(dc, L"按  [ 空格 ]  开 始", W / 2, 380, g_fSub, c);

    if (g_game.best > 0) {
        wchar_t buf[64];
        swprintf_s(buf, L"最高纪录  %d", g_game.best);
        DrawTextC(dc, buf, W / 2, 428, g_fSmall, RGB(120, 132, 178));
    }
}

static void DrawPause(HDC dc)
{
    for (int y = 0; y < H; y += 2) FillRectC(dc, 0, y, W, 1, RGB(6, 4, 16));
    DrawTextC(dc, L"已  暂  停", W / 2, 210, g_fHuge, RGB(120, 244, 255));
    DrawTextC(dc, L"按 [空格] 或 [ESC] 继续", W / 2, 300, g_fUI, RGB(180, 200, 230));
}

static void DrawOver(HDC dc)
{
    for (int y = 0; y < H; y += 2) FillRectC(dc, 0, y, W, 1, RGB(8, 4, 18));

    DrawTextC(dc, L"GAME  OVER", W / 2 + 3, 104, g_fHuge, RGB(60, 12, 30));
    DrawTextC(dc, L"GAME  OVER", W / 2, 101, g_fHuge, RGB(255, 76, 120));

    wchar_t buf[128];
    swprintf_s(buf, L"得分   %d", (int)g_game.score);
    DrawTextC(dc, buf, W / 2, 216, g_fSub, RGB(150, 246, 255));

    swprintf_s(buf, L"金币 %d      距离 %d m", g_game.coins, (int)(g_game.camX / 10.0f));
    DrawTextC(dc, buf, W / 2, 258, g_fUI, RGB(210, 206, 170));

    if ((int)g_game.score > g_game.best) {
        DrawTextC(dc, L"★ 新 纪 录 ★", W / 2, 300, g_fSub, RGB(255, 214, 90));
    } else {
        swprintf_s(buf, L"最高纪录   %d", g_game.best);
        DrawTextC(dc, buf, W / 2, 300, g_fUI, RGB(140, 148, 196));
    }

    if (g_game.overTime > 0.35f) {
        int blink = (int)(g_game.anim * 2.4f) % 2;
        COLORREF c = blink ? RGB(255, 226, 120) : RGB(140, 118, 60);
        DrawTextC(dc, L"按 [ 空格 ] 再来一次      [ESC] 退出", W / 2, 376, g_fSub, c);
    }
}

static void RenderFrame(HDC dc)
{
    BitBlt(dc, 0, 0, W, H, g_bgDC, 0, 0, SRCCOPY);
    DrawCity(dc);
    DrawAtmosphere(dc);
    DrawGround(dc);
    DrawCoins(dc);
    DrawObstacles(dc);
    DrawPlayer(dc);
    DrawParticles(dc);

    if (g_game.mode == M_PLAY || g_game.mode == M_PAUSE) DrawHUD(dc);
    if (g_game.mode == M_MENU)  DrawMenu(dc);
    if (g_game.mode == M_PAUSE) DrawPause(dc);
    if (g_game.mode == M_OVER)  DrawOver(dc);
}

// --------------------------------------------------------------- 逻辑 ----
static void AddParticle(float x, float y, float vx, float vy, float life,
                        float size, COLORREF c, int grav)
{
    if (g_game.ps.size() > 420) return;
    Particle p;
    p.x = x; p.y = y; p.vx = vx; p.vy = vy;
    p.life = p.maxLife = life;
    p.size = size; p.col = c; p.grav = grav;
    g_game.ps.push_back(p);
}

static void BurstDust(float x, float y, int n)
{
    for (int i = 0; i < n; ++i) {
        float a = frand() * 6.28318f;
        float sp = 40.0f + frand() * 140.0f;
        AddParticle(x, y,
            cosf(a) * sp * 0.6f, -fabsf(sinf(a)) * sp * 0.6f,
            0.25f + frand() * 0.3f,
            2.0f + frand() * 3.0f,
            RGB(90, 200, 235), 1);
    }
}

static void BurstHit(float x, float y)
{
    for (int i = 0; i < 70; ++i) {
        float a = frand() * 6.28318f;
        float sp = 90.0f + frand() * 420.0f;
        COLORREF c = (i % 3 == 0) ? RGB(255, 236, 190)
                   : (i % 3 == 1) ? RGB(255, 90, 120)
                                  : RGB(90, 240, 255);
        AddParticle(x, y, cosf(a) * sp, sinf(a) * sp - 120.0f,
                    0.45f + frand() * 0.55f,
                    2.0f + frand() * 5.0f, c, 1);
    }
}

static void SpawnPattern(float worldX)
{
    GameState& g = g_game;
    float r = frand();
    int type;
    if (g.time < 9.0f)      type = (r < 0.5f) ? 0 : 1;
    else if (r < 0.38f)     type = 0;
    else if (r < 0.68f)     type = 1;
    else                    type = 2;

    Obstacle o;
    o.type = type;
    if (type == 0)      { o.w = 30.0f; o.h = 44.0f; o.y = (float)(GROUND_Y - 44); }
    else if (type == 1) { o.w = 36.0f; o.h = 76.0f; o.y = (float)(GROUND_Y - 76); }
    else                { o.w = 54.0f; o.h = 58.0f; o.y = (float)(GROUND_Y - 98); }
    o.x = worldX;
    g.obs.push_back(o);

    // 金币
    if (frand() < 0.70f) {
        int n = 3 + (int)(frand() * 3.0f);
        float baseY = (float)GROUND_Y - 96.0f - frand() * 86.0f;
        for (int i = 0; i < n; ++i) {
            Coin c;
            c.x = worldX + 46.0f + i * 36.0f;
            c.y = baseY - sinf(i * 0.95f) * 16.0f;
            c.spin = frand() * 6.28f;
            g.cns.push_back(c);
        }
    }
}

static void ResetGame()
{
    GameState& g = g_game;
    g.mode = M_PLAY;
    g.camX = 0.0f;
    g.speed = 340.0f;
    g.time = 0.0f;
    g.score = 0.0f;
    g.coins = 0;
    g.py = (float)GROUND_Y;
    g.pyv = 0.0f;
    g.jumps = 0;
    g.onGround = true;
    g.duck = false;
    g.shake = 0.0f;
    g.overTime = 0.0f;
    g.spawnX = (float)(W + 170);
    g.obs.clear();
    g.cns.clear();
    g.ps.clear();
    PlaySnd(g_sndStart);
}

static void LoadBest()
{
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(NULL, path, MAX_PATH);
    wchar_t* p = wcsrchr(path, L'\\');
    if (p) *(p + 1) = 0;
    wcscat_s(path, L"highscore.txt");

    FILE* f = _wfopen(path, L"r");
    if (f) {
        int v = 0;
        if (fscanf_s(f, "%d", &v) == 1) g_game.best = v;
        fclose(f);
    }
}

static void SaveBest()
{
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(NULL, path, MAX_PATH);
    wchar_t* p = wcsrchr(path, L'\\');
    if (p) *(p + 1) = 0;
    wcscat_s(path, L"highscore.txt");

    FILE* f = _wfopen(path, L"w");
    if (f) {
        fprintf(f, "%d\n", g_game.best);
        fclose(f);
    }
}

static bool HitBox(float ax, float ay, float aw, float ah,
                   float bx, float by, float bw, float bh)
{
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

static void UpdateGame(float dt)
{
    GameState& g = g_game;

    // 粒子
    for (size_t i = 0; i < g.ps.size();) {
        Particle& p = g.ps[i];
        p.life -= dt;
        if (p.life <= 0.0f) { g.ps.erase(g.ps.begin() + i); continue; }
        p.vy += (p.grav ? 1400.0f : 0.0f) * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        ++i;
    }
    if (g.shake > 0.0f) g.shake -= dt * 2.6f;
    if (g.shake < 0.0f) g.shake = 0.0f;

    // 菜单：待机动画 + 开始游戏
    if (g.mode == M_MENU) {
        g.anim += dt * 7.0f;
        if (g_keyHit[VK_SPACE] || g_keyHit[VK_UP] || g_keyHit['W'] || g_keyHit[VK_RETURN]) {
            ResetGame();
        } else if (g_keyHit[VK_ESCAPE]) {
            PostQuitMessage(0);
        }
        return;
    }

    if (g.mode == M_PAUSE) {
        if (g_keyHit[VK_ESCAPE] || g_keyHit[VK_SPACE] || g_keyHit['P']) g.mode = M_PLAY;
        return;
    }

    if (g.mode == M_OVER) {
        g.anim += dt * 3.0f;
        g.overTime += dt;
        if (g.overTime > 0.35f && (g_keyHit[VK_SPACE] || g_keyHit['R'])) ResetGame();
        if (g_keyHit[VK_ESCAPE]) PostQuitMessage(0);
        return;
    }

    // ---------------- 游戏中 ----------------
    g.time += dt;
    g.speed = 340.0f + g.time * 7.5f;
    if (g.speed > 900.0f) g.speed = 900.0f;
    g.camX += g.speed * dt;
    g.score += g.speed * dt * 0.085f;
    g.anim += dt * (7.0f + g.speed * 0.010f);

    // 输入
    bool jumpKey = g_keyHit[VK_SPACE] || g_keyHit[VK_UP] || g_keyHit['W'];
    bool duckKey = g_keyDown[VK_DOWN] || g_keyDown['S'];
    g.duck = duckKey && g.onGround;            // 只有站在地面才能蹲下
    bool fastFall = duckKey && !g.onGround;    // 空中按下 = 加速下落

    if (jumpKey) {
        if (g.onGround) {
            g.pyv = JUMP_V;
            g.onGround = false;
            g.duck = false;
            g.jumps = 1;
            BurstDust(PX + PW * 0.5f, (float)GROUND_Y, 8);
            PlaySnd(g_sndJump);
        } else if (g.jumps < 2) {
            g.pyv = JUMP2_V;
            g.jumps = 2;
            for (int i = 0; i < 14; ++i) {
                float a = frand() * 6.28318f;
                AddParticle(PX + PW * 0.5f, g.py - 12.0f,
                            cosf(a) * (60.0f + frand() * 90.0f),
                            sinf(a) * (60.0f + frand() * 90.0f),
                            0.35f, 3.0f, RGB(120, 246, 255), 0);
            }
            PlaySnd(g_sndJump2);
        }
    }

    // 物理
    g.pyv += GRAVITY * dt;
    if (fastFall) g.pyv += GRAVITY * 0.9f * dt;
    g.py += g.pyv * dt;

    if (g.py >= GROUND_Y) {
        if (!g.onGround) BurstDust(PX + PW * 0.5f, (float)GROUND_Y, 7);
        g.py = (float)GROUND_Y;
        g.pyv = 0.0f;
        g.onGround = true;
        g.jumps = 0;
    } else {
        g.onGround = false;
    }

    // 跑步尘土
    if (g.onGround && frand() < dt * 34.0f) {
        AddParticle(PX + frand() * PW, (float)GROUND_Y - 2.0f,
                    -60.0f - frand() * 90.0f, -20.0f - frand() * 60.0f,
                    0.3f, 2.0f + frand() * 2.0f, RGB(70, 180, 220), 1);
    }

    // 生成
    while (g.spawnX < g.camX + W + 420.0f) {
        SpawnPattern(g.spawnX);
        float gap = g.speed * (0.80f + frand() * 0.62f);
        g.spawnX += gap;
    }

    // 清理
    for (size_t i = 0; i < g.obs.size();) {
        if (g.obs[i].x + g.obs[i].w - g.camX < -120.0f) g.obs.erase(g.obs.begin() + i);
        else ++i;
    }
    for (size_t i = 0; i < g.cns.size();) {
        if (g.cns[i].x - g.camX < -60.0f) g.cns.erase(g.cns.begin() + i);
        else ++i;
    }

    // 金币旋转
    for (size_t i = 0; i < g.cns.size(); ++i) g.cns[i].spin += dt * 5.2f;

    // 玩家碰撞盒
    float curH = g.duck ? PH_DUCK : PH;
    float px = PX + 4.0f;
    float py = g.py - curH + 3.0f;
    float pw = PW - 8.0f;
    float ph = curH - 4.0f;

    // 吃金币
    for (size_t i = 0; i < g.cns.size();) {
        float sx = g.cns[i].x - g.camX;
        float dx = (sx) - (PX + PW * 0.5f);
        float dy = g.cns[i].y - (g.py - curH * 0.5f);
        if (dx * dx + dy * dy < 34.0f * 34.0f) {
            g.coins++;
            g.score += 25.0f;
            for (int k = 0; k < 10; ++k) {
                float a = frand() * 6.28318f;
                AddParticle(sx, g.cns[i].y,
                            cosf(a) * 150.0f, sinf(a) * 150.0f,
                            0.35f, 3.0f, RGB(255, 226, 120), 0);
            }
            PlaySnd(g_sndCoin);
            g.cns.erase(g.cns.begin() + i);
        } else ++i;
    }

    // 撞障碍
    for (size_t i = 0; i < g.obs.size(); ++i) {
        const Obstacle& o = g.obs[i];
        float ox = o.x - g.camX;
        if (ox > W + 60) continue;
        if (HitBox(px, py, pw, ph, ox + 3.0f, o.y + 3.0f, o.w - 6.0f, o.h - 6.0f)) {
            g.mode = M_OVER;
            g.overTime = 0.0f;
            g.shake = 1.0f;
            BurstHit(PX + PW * 0.5f, g.py - curH * 0.5f);
            PlaySnd(g_sndHit);
            if ((int)g.score > g.best) {
                g.best = (int)g.score;
                SaveBest();
            }
            return;
        }
    }
}

// --------------------------------------------------------------- 入口 ----
static void InitGraphics(HWND hwnd)
{
    HDC screen = GetDC(NULL);

    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;   // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = NULL;
    g_memBmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    g_bits = (unsigned char*)bits;
    g_memDC = CreateCompatibleDC(screen);
    SelectObject(g_memDC, g_memBmp);

    g_bgBmp = CreateCompatibleBitmap(screen, W, H);
    g_bgDC = CreateCompatibleDC(screen);
    SelectObject(g_bgDC, g_bgBmp);

    ReleaseDC(NULL, screen);

    g_fTitle = MakeFont(64, FW_HEAVY, L"微软雅黑");
    g_fHuge  = MakeFont(56, FW_HEAVY, L"微软雅黑");
    g_fSub   = MakeFont(26, FW_BOLD,  L"微软雅黑");
    g_fUI    = MakeFont(19, FW_NORMAL, L"微软雅黑");
    g_fSmall = MakeFont(16, FW_NORMAL, L"微软雅黑");
    g_fScore = MakeFont(40, FW_HEAVY, L"Consolas");

    BuildBackground();
}

static void InitSounds()
{
    g_sndJump  = { MakeWav(420.0f, 880.0f, 0.10f, 0.35f, 1) };
    g_sndJump2 = { MakeWav(660.0f, 1180.0f, 0.10f, 0.32f, 1) };
    g_sndCoin  = { MakeWav(1180.0f, 1760.0f, 0.11f, 0.30f, 0) };
    g_sndHit   = { MakeWav(320.0f, 52.0f, 0.42f, 0.45f, 2) };
    g_sndStart = { MakeWav(520.0f, 980.0f, 0.16f, 0.30f, 0) };
}

static void SaveScreenshotBMP(const wchar_t* path)
{
    int rowSize = (W * 3 + 3) & ~3;
    int dataSize = rowSize * H;

    BITMAPFILEHEADER fh = {};
    BITMAPINFOHEADER ih = {};
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof(fh) + sizeof(ih);
    fh.bfSize = fh.bfOffBits + dataSize;
    ih.biSize = sizeof(ih);
    ih.biWidth = W;
    ih.biHeight = H;
    ih.biPlanes = 1;
    ih.biBitCount = 24;
    ih.biCompression = BI_RGB;
    ih.biSizeImage = dataSize;

    std::vector<unsigned char> buf(dataSize, 0);
    if (g_bits) {
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                unsigned char* src = g_bits + ((size_t)y * W + x) * 4;
                unsigned char* dst = &buf[(size_t)(H - 1 - y) * rowSize + x * 3];
                dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2];
            }
        }
    }

    FILE* f = _wfopen(path, L"wb");
    if (!f) return;
    fwrite(&fh, sizeof(fh), 1, f);
    fwrite(&ih, sizeof(ih), 1, f);
    fwrite(buf.data(), 1, buf.size(), f);
    fclose(f);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_KEYDOWN: {
        int k = (int)wp;
        if (k >= 0 && k < 256) {
            if (!(lp & 0x40000000)) g_keyHit[k] = true;
            g_keyDown[k] = true;
        }
        if (k == VK_F11) { /* 预留 */ }
        return 0;
    }
    case WM_KEYUP: {
        int k = (int)wp;
        if (k >= 0 && k < 256) g_keyDown[k] = false;
        return 0;
    }
    case WM_KILLFOCUS:
        memset(g_keyDown, 0, sizeof(g_keyDown));
        if (g_game.mode == M_PLAY) g_game.mode = M_PAUSE;
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect(dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
        BitBlt(dc, 0, 0, W, H, g_memDC, 0, 0, SRCCOPY);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int)
{
    SetProcessDPIAware();

    LoadBest();
    InitCity();
    InitSounds();
    InitGraphics(NULL);

    // 离屏出图 / 自检模式：NeonRunner.exe --shot out.bmp [--menu]
    if (wcsstr(GetCommandLineW(), L"--shot")) {
        auto shotPath = [](const wchar_t* def) -> const wchar_t* {
            static wchar_t buf[MAX_PATH];
            const wchar_t* p = wcsstr(GetCommandLineW(), L"--shot");
            if (!p) return def;
            p += 6;
            while (*p == L' ') ++p;
            if (!*p || *p == L'-') return def;
            int n = 0;
            while (p[n] && p[n] != L' ' && p[n] != L'-' && n < MAX_PATH - 1) {
                buf[n] = p[n];
                ++n;
            }
            buf[n] = 0;
            return (n > 0) ? buf : def;
        };

        // 菜单画面出图
        if (wcsstr(GetCommandLineW(), L"--menu")) {
            for (int i = 0; i < 30; ++i) UpdateGame(1.0f / 60.0f);
            RenderFrame(g_memDC);
            SaveScreenshotBMP(shotPath(L"menu.bmp"));
            return 0;
        }

        // 自检：模拟按下空格，必须从菜单进入游戏
        g_keyHit[VK_SPACE] = true;
        UpdateGame(1.0f / 60.0f);
        memset(g_keyHit, 0, sizeof(g_keyHit));
        if (g_game.mode != M_PLAY) return 2;   // 空格启动失败

        for (int i = 0; i < 260; ++i) {
            UpdateGame(1.0f / 60.0f);
            memset(g_keyHit, 0, sizeof(g_keyHit));
            if (g_game.mode != M_PLAY) break;
        }
        if (g_game.mode != M_PLAY) g_game.mode = M_PLAY;
        RenderFrame(g_memDC);
        SaveScreenshotBMP(shotPath(L"shot.bmp"));
        return 0;
    }

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"NeonRunnerWnd";
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX;
    RECT rc = { 0, 0, W, H };
    AdjustWindowRect(&rc, style, FALSE);

    g_hwnd = CreateWindowExW(0, L"NeonRunnerWnd", L"NEON RUNNER  ·  霓虹跑酷",
        style, CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, hInst, NULL);
    if (!g_hwnd) return 0;

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
    SetForegroundWindow(g_hwnd);
    SetFocus(g_hwnd);

    timeBeginPeriod(1);

    LARGE_INTEGER freq, prev, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);

    bool running = true;
    while (running) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { running = false; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running) break;

        QueryPerformanceCounter(&now);
        float dt = (float)((double)(now.QuadPart - prev.QuadPart) / (double)freq.QuadPart);
        prev = now;
        if (dt > 0.05f) dt = 0.05f;

        UpdateGame(dt);

        RenderFrame(g_memDC);

        HDC wdc = GetDC(g_hwnd);
        int sx = 0, sy = 0;
        if (g_game.shake > 0.0f) {
            sx = (int)((frand() * 2.0f - 1.0f) * g_game.shake * 9.0f);
            sy = (int)((frand() * 2.0f - 1.0f) * g_game.shake * 7.0f);
        }
        if (sx || sy) {
            RECT r = { 0, 0, W, H };
            FillRect(wdc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
        }
        BitBlt(wdc, sx, sy, W, H, g_memDC, 0, 0, SRCCOPY);
        ReleaseDC(g_hwnd, wdc);

        memset(g_keyHit, 0, sizeof(g_keyHit));

        // 限制到约 120 FPS，避免空转烧 CPU
        LARGE_INTEGER t2;
        QueryPerformanceCounter(&t2);
        double elapsed = (double)(t2.QuadPart - now.QuadPart) / (double)freq.QuadPart;
        if (elapsed < 0.008)
            Sleep((DWORD)((0.008 - elapsed) * 1000.0 + 0.5));
    }

    timeEndPeriod(1);
    if (g_game.mode == M_OVER && (int)g_game.score > g_game.best) SaveBest();
    return 0;
}
