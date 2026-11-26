// ============================================================================
//  STEP 06 · 障碍与碰撞（游戏成立了）
// ----------------------------------------------------------------------------
//  从这一步开始，它才真的"像个游戏"：会撞死，会重来。
//
//  两块新内容：
//
//  【1】程序化生成（Procedural Generation）
//      障碍不是预先摆好的，而是"跑着生成"的。思路是维护一个世界坐标 g_spawnX：
//          只要 g_spawnX 还在屏幕右侧 420 像素以内，就再生成一波，然后往后推一段间隔
//      间隔按当前速度换算（gap = speed × 0.8~1.4），这样速度越快，间隔越大，
//      玩家永远有足够的反应时间——这是跑酷类游戏的标准调参手法。
//
//  【2】AABB 碰撞（Axis-Aligned Bounding Box）
//      两个矩形重叠的判定只有四个条件，全部成立才算撞上：
//          A左 < B右  且  A右 > B左  且  A上 < B下  且  A下 > B上
//      注意我们给判定框各缩进 3~4 像素——这叫"宽容判定"，
//      玩家看起来擦边而过时不应该死，手感会好很多。
//
//  三种障碍（高度各不相同，逼玩家用不同动作应对）：
//      矮桩 44px —— 跳一下就能过
//      高柱 76px —— 需要跳得高一点或者二段跳
//      无人机 —— 悬在半空，必须下蹲才能钻过去
//
//  编译：cl /utf-8 /EHsc /O2 step06.cpp /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib
// ============================================================================
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <vector>
#include <cmath>
#include <unordered_map>
#include <cstring>
#include <cstdio>

static const int   W        = 960;
static const int   H        = 540;
static const int   GROUND_Y = 448;      // 地平线（地面顶部）
static const float CITY_SPAN = 1600.0f; // 城市剪影一屏的总长度（循环平铺用）

// ---- 角色尺寸：后面所有碰撞判定都依赖这三个数 ----
static const float PW = 34.0f;          // 宽
static const float PH = 52.0f;          // 站立高
static const float PH_DUCK = 30.0f;     // 下蹲高
static const float PX = 150.0f;         // 角色的横坐标永远固定在这个位置（世界在动，人不动）

// ---- 物理参数：改这三个数就等于改"手感" ----
static const float GRAVITY  = 2650.0f;  // 重力加速度
static const float JUMP_V   = -900.0f;  // 起跳初速（向上为负）
static const float JUMP2_V  = -790.0f;  // 二段跳初速

// ---------------------------------------------------------------- 随机 ----
static unsigned int g_seed = 0x9E3779B9u;
static float frand()
{
    g_seed ^= g_seed << 13; g_seed ^= g_seed >> 17; g_seed ^= g_seed << 5;
    return (g_seed & 0xFFFFFFu) / 16777216.0f;
}

// ------------------------------------------------------------ GDI 工具 ----
// 说明：每帧会画上千个矩形，如果每次都 CreateSolidBrush 会很慢。
//       这里用哈希表缓存"颜色 -> 画笔/画刷"，同样的颜色只创建一次。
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

static void FillCircle(HDC dc, int x, int y, int w, int h, COLORREF c)
{
    if (w <= 0 || h <= 0) return;
    HGDIOBJ ob = SelectObject(dc, GetBrush(c));
    HGDIOBJ op = SelectObject(dc, GetPen(c));
    Ellipse(dc, x, y, x + w, y + h);
    SelectObject(dc, ob);
    SelectObject(dc, op);
}

// 居中绘制一行文字
static void DrawTextC(HDC dc, const wchar_t* s, int cx, int y, HFONT f, COLORREF c)
{
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    SIZE sz;
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
    TextOutW(dc, cx - sz.cx / 2, y, s, (int)wcslen(s));
    SelectObject(dc, of);
}

// ---------------------------------------------------------------- 全局 ----
static HWND           g_hwnd    = NULL;
static bool           g_running = true;
static HDC            g_memDC   = NULL;
static HBITMAP        g_memBmp  = NULL;
static HDC            g_bgDC    = NULL;   // 天空层（预渲染一次）
static HBITMAP        g_bgBmp   = NULL;

static float g_camX  = 0.0f;              // 摄像机已滚动的距离
static float g_speed = 340.0f;            // 每秒滚动多少像素
static float g_anim  = 0.0f;              // 动画时钟：驱动腿摆、身体起伏
static float g_py    = (float)GROUND_Y;   // 角色脚底所在的 y
static float g_pyv   = 0.0f;              // 竖直速度（负 = 上升）
static int   g_jumps = 0;                 // 本次腾空已经跳了几段（0/1/2）
static bool  g_onGround = true;           // 是否站在地上
static bool  g_duck     = false;          // 是否正在下蹲

// 键盘状态：两套数组，解决"按住"和"刚按下"的区别
static bool g_keyDown[256];               // 当前是否按着
static bool g_keyHit[256];                // 本帧是否刚按下（每帧末清零）

// ---------------------------------------------------------------- 障碍 ----
// x / y 是"世界坐标"：x 不会因为摄像机移动而改变，画的时候才减去 g_camX。
// 这样物体在逻辑上始终待在原地，只有镜头在动——这是 2D 横版游戏的标准做法。
struct Obstacle { int type; float x, y, w, h; };

static std::vector<Obstacle> g_obs;
static float g_spawnX = 0.0f;             // 下一次生成障碍的世界坐标

static bool  g_over  = false;             // 是否已经撞死
static float g_time  = 0.0f;              // 本局存活时间（用来提升难度）
static float g_score = 0.0f;

static HFONT g_fBig = NULL;
static HFONT g_fUI  = NULL;

struct Building { float x, w, h; };
static std::vector<Building> g_buildings;

// -------------------------------------------------------------- 城市数据 ----
static void InitCity()
{
    g_buildings.clear();
    float x = -40.0f;
    while (x < CITY_SPAN)
    {
        Building b;
        b.w = 44.0f + frand() * 76.0f;
        b.h = 60.0f + frand() * 165.0f;
        b.x = x;
        g_buildings.push_back(b);
        x += b.w + 4.0f + frand() * 26.0f;
    }
}

// ------------------------------------------------------- 第 1 层：天空 ----
//  只在启动时画一次，之后每帧只要 BitBlt 贴过来，成本几乎为 0。
static void BuildSky()
{
    HDC dc = g_bgDC;

    // 垂直渐变：深蓝 -> 紫 -> 地平线附近的暖紫红
    for (int y = 0; y < GROUND_Y; ++y)
    {
        float t = (float)y / (float)GROUND_Y;
        COLORREF c;
        if (t < 0.62f) c = Lerp(RGB(6, 8, 26), RGB(34, 19, 62), t / 0.62f);
        else           c = Lerp(RGB(34, 19, 62), RGB(92, 26, 76), (t - 0.62f) / 0.38f);
        FillRectC(dc, 0, y, W, 1, c);
    }
    FillRectC(dc, 0, GROUND_Y, W, H - GROUND_Y, RGB(8, 6, 18));

    // 星星：亮度随机，亮的那几颗给 2x2，形成层次
    for (int i = 0; i < 260; ++i)
    {
        int x = (int)(frand() * W);
        int y = (int)(frand() * (GROUND_Y - 150));
        float b = frand();
        int s = (b > 0.93f) ? 2 : 1;
        COLORREF c = (b > 0.85f) ? RGB(255, 255, 255)
                   : (b > 0.45f) ? RGB(168, 178, 240)
                                 : RGB(78, 88, 140);
        FillRectC(dc, x, y, s, s, c);
    }

    // 月亮：由外向内画一圈圈同心圆，越靠外越接近天空色，形成柔和光晕
    int mx = 792, my = 112, mr = 46;
    for (int r = mr + 84; r >= mr; r -= 2)
    {
        float a = 1.0f - (float)(r - mr) / 84.0f;
        a = a * a * 0.30f;
        COLORREF c = Lerp(RGB(46, 26, 70), RGB(255, 238, 196), a);
        FillCircle(dc, mx - r, my - r, r * 2, r * 2, c);
    }
    FillCircle(dc, mx - mr, my - mr, mr * 2, mr * 2, RGB(255, 243, 209));
    FillCircle(dc, mx - 14, my - 12, 18, 18, RGB(238, 224, 190));  // 陨石坑
    FillCircle(dc, mx + 6,  my + 10, 13, 13, RGB(240, 226, 192));
    FillCircle(dc, mx + 2,  my - 20, 9,  9,  RGB(244, 232, 198));
}

// ---------------------------------------------------- 第 2 层：城市剪影 ----
static void DrawCity(HDC dc)
{
    // 视差系数 0.30：摄像机走 100 像素，城市只移动 30 像素
    float off = fmodf(g_camX * 0.30f, CITY_SPAN);

    for (int pass = 0; pass < 2; ++pass)          // 画两遍，处理循环接缝
    {
        for (size_t i = 0; i < g_buildings.size(); ++i)
        {
            const Building& b = g_buildings[i];
            int bx = (int)(b.x - off + pass * CITY_SPAN);
            int bw = (int)b.w;
            if (bx > W || bx + bw < 0) continue;  // 屏幕外的直接跳过

            int by = GROUND_Y - (int)b.h;

            FillRectC(dc, bx, by, bw, (int)b.h, RGB(12, 8, 28));   // 楼体
            FillRectC(dc, bx, by, bw, 2, RGB(48, 28, 78));         // 楼顶描边

            // 窗户：用坐标做哈希，保证同一格在每一帧都是同样的亮/暗
            for (int wy = by + 10; wy < GROUND_Y - 14; wy += 20)
            {
                for (int wx = bx + 8; wx < bx + bw - 8; wx += 16)
                {
                    unsigned hh = (unsigned)(wx * 73856093u ^ wy * 19349663u
                                             ^ (unsigned)i * 83492791u);
                    if ((hh & 15u) == 0u)      FillRectC(dc, wx, wy, 4, 6, RGB(226, 168, 96));
                    else if ((hh & 31u) == 1u) FillRectC(dc, wx, wy, 4, 6, RGB(62, 128, 158));
                }
            }
        }
    }
}

// -------------------------------------------------- 第 3 层：地平线辉光 ----
static void DrawAtmosphere(HDC dc)
{
    // 从天空底色逐渐过渡到青色，越靠近地面越亮 -> 像远处有一片城市光污染
    COLORREF base = RGB(92, 26, 76);
    for (int i = 0; i < 44; ++i)
    {
        float t = 1.0f - (float)i / 44.0f;
        COLORREF c = Lerp(base, RGB(90, 235, 255), t * t * 0.34f);
        FillRectC(dc, 0, GROUND_Y - 44 + i, W, 1, c);
    }
}

// ------------------------------------------------------- 第 4 层：地面 ----
static void DrawGround(HDC dc)
{
    FillRectC(dc, 0, GROUND_Y, W, H - GROUND_Y, RGB(9, 6, 20));

    // 一条高亮的青色地平线，是整张图里最"跳"的颜色
    FillRectC(dc, 0, GROUND_Y, W, 3, RGB(84, 246, 255));
    FillRectC(dc, 0, GROUND_Y + 3, W, 2, RGB(26, 116, 140));
    FillRectC(dc, 0, GROUND_Y + 5, W, 1, RGB(14, 60, 78));

    // 滚动网格：速度 = 1.0，所以和玩家同速，视觉上就是"地面在往后跑"
    float gs  = 74.0f;
    float off = fmodf(g_camX, gs);
    for (float x = -off; x < W; x += gs)
    {
        int xi = (int)x;
        FillRectC(dc, xi, GROUND_Y + 6, 2, 12, RGB(30, 150, 190));            // 亮刻线
        FillRectC(dc, xi, GROUND_Y + 18, 2, H - GROUND_Y - 18, RGB(24, 18, 46)); // 暗延伸线
    }

    // 横向辅助线，让地面看起来像一块"透视跑道"
    for (int y = GROUND_Y + 40; y < H; y += 26)
        FillRectC(dc, 0, y, W, 1, RGB(22, 16, 40));
}

// ------------------------------------------------------------ 角色绘制 ----
//  参数说明：
//    x, y —— 角色包围盒左上角（y = 脚底 py - 身高 PH）
//  所有细节都相对 x / y 计算，角色整体位置一变，整套图形跟着走
static void DrawPlayer(HDC dc)
{
    bool  air = !g_onGround;
    float h   = g_duck ? PH_DUCK : PH;   // 蹲下时整体压扁
    int   x   = (int)PX;
    int   y   = (int)(g_py - h);         // 无论站还是蹲，脚底 py 不变
    int   hh  = (int)h;

    COLORREF glow  = RGB(34, 116, 156);   // 外描边（模拟霓虹发光）
    COLORREF body  = RGB(76, 232, 255);   // 主体青色
    COLORREF inner = RGB(13, 42, 72);     // 内层深蓝，形成"面板"感
    COLORREF eye   = RGB(255, 255, 255);

    // ================= 蹲姿：整个压扁 =================
    if (g_duck)
    {
        FillRectC(dc, x - 2, y - 2, (int)PW + 4, hh + 4, glow);
        FillRectC(dc, x, y, (int)PW, hh, body);
        FillRectC(dc, x + 4, y + 4, (int)PW - 8, hh - 8, inner);
        FillRectC(dc, x + (int)PW - 13, y + 8,  6, 5, eye);
        FillRectC(dc, x + (int)PW - 13, y + 17, 5, 4, RGB(120, 220, 240));
        FillRectC(dc, x + 6, y + hh - 8, 4, 4, RGB(255, 180, 60));
        return;
    }

    // ================= 站姿 =================
    // 空中时腿固定往前收；落地时左右交替摆
    int swing = air ? 3 : (int)(sinf(g_anim) * 4.5f);
    int legH  = air ? 10 : 14;

    // ---------- 双腿（先画，因为身体要盖住腿根）----------
    FillRectC(dc, x + 8 + swing,  y + 38, 7, legH, RGB(38, 152, 194));
    FillRectC(dc, x + 19 - swing, y + 38, 7, legH, RGB(38, 152, 194));
    FillRectC(dc, x + 7 + swing,  y + 50, 9, 3, RGB(120, 240, 255));
    FillRectC(dc, x + 18 - swing, y + 50, 9, 3, RGB(120, 240, 255));

    // ---------- 身体：三层套娃 = 外发光 + 亮边 + 深色面板 ----------
    FillRectC(dc, x + 2, y + 11, 30, 30, glow);
    FillRectC(dc, x + 3, y + 12, 28, 28, body);
    FillRectC(dc, x + 6, y + 15, 22, 22, inner);

    // 胸口能量灯：用 sin 做呼吸闪烁
    int lamp = (int)(sinf(g_anim * 1.7f) * 1.5f + 2.0f);
    FillRectC(dc, x + 14 - lamp / 2, y + 21 - lamp / 2, 7 + lamp, 7 + lamp, RGB(255, 186, 66));

    // ---------- 头部 ----------
    FillRectC(dc, x + 5, y - 1, 24, 17, glow);
    FillRectC(dc, x + 6, y,     22, 16, body);
    FillRectC(dc, x + 8, y + 2, 18, 12, inner);

    // 两只眼睛
    FillRectC(dc, x + 11, y + 6, 4, 4, eye);
    FillRectC(dc, x + 19, y + 6, 4, 4, eye);
}

// ------------------------------------------------------------ 障碍绘制 ----
static void DrawObstacles(HDC dc)
{
    for (size_t i = 0; i < g_obs.size(); ++i)
    {
        const Obstacle& o = g_obs[i];

        // 世界坐标 -> 屏幕坐标：只在这里减一次 g_camX
        int x = (int)(o.x - g_camX);
        if (x < -80 || x > W + 80) continue;

        int y = (int)o.y, w = (int)o.w, h = (int)o.h;

        if (o.type == 2)
        {
            // ---------- 无人机：悬在半空，只能蹲着钻过去 ----------
            FillRectC(dc, x - 3, y - 3, w + 6, h + 6, RGB(66, 18, 40));
            FillRectC(dc, x, y, w, h, RGB(255, 96, 140));
            FillRectC(dc, x + 3, y + 3, w - 6, h - 6, RGB(46, 12, 30));

            // 顶上的螺旋桨
            FillRectC(dc, x - 6, y + 2, w + 12, 3, RGB(255, 150, 180));
            FillRectC(dc, x + w / 2 - 2, y - 6, 4, 8, RGB(255, 150, 180));

            // 会呼吸的红色"眼睛"，警告玩家"我在盯着你"
            int pulse = (int)((sinf(g_anim * 1.3f) * 0.5f + 0.5f) * 3);
            FillCircle(dc, x + w / 2 - 8 - pulse, y + h / 2 - 8 - pulse,
                       16 + pulse * 2, 16 + pulse * 2, RGB(255, 60, 90));
            FillCircle(dc, x + w / 2 - 4, y + h / 2 - 4, 8, 8, RGB(255, 236, 200));
        }
        else
        {
            // ---------- 地面桩：矮的跳一下，高的要跳高/二段跳 ----------
            COLORREF hot = (o.type == 1) ? RGB(255, 70, 110) : RGB(255, 128, 60);

            FillRectC(dc, x - 3, y - 3, w + 6, h + 6, RGB(66, 18, 40));  // 外发光
            FillRectC(dc, x, y, w, h, hot);                              // 主体
            FillRectC(dc, x + 3, y + 3, w - 6, h - 6, RGB(44, 12, 30));  // 深色内芯

            // 内部警示横条
            for (int yy = y + 8; yy < y + h - 8; yy += 14)
                FillRectC(dc, x + 7, yy, w - 14, 3, Lerp(hot, RGB(255, 240, 200), 0.35f));

            // 顶端高光
            FillRectC(dc, x + 2, y + 2, w - 4, 2, RGB(255, 232, 210));
        }
    }
}

// ------------------------------------------------------------ 障碍生成 ----
static void SpawnPattern(float worldX)
{
    // 随机挑一种障碍，同时决定它的尺寸和垂直位置
    float r = frand();
    int type;
    if (g_time < 9.0f)   type = (r < 0.5f) ? 0 : 1;   // 开局 9 秒不刷无人机，先熟悉跳跃
    else if (r < 0.38f)  type = 0;
    else if (r < 0.68f)  type = 1;
    else                 type = 2;

    Obstacle o;
    o.type = type;
    if (type == 0)      { o.w = 30.0f; o.h = 44.0f; o.y = (float)(GROUND_Y - 44); }
    else if (type == 1) { o.w = 36.0f; o.h = 76.0f; o.y = (float)(GROUND_Y - 76); }
    else                { o.w = 54.0f; o.h = 58.0f; o.y = (float)(GROUND_Y - 98); }
    o.x = worldX;
    g_obs.push_back(o);
}

// ------------------------------------------------------------ 重开一局 ----
static void ResetGame()
{
    g_over   = false;
    g_camX   = 0.0f;
    g_time   = 0.0f;
    g_speed  = 340.0f;
    g_score  = 0.0f;
    g_py     = (float)GROUND_Y;
    g_pyv    = 0.0f;
    g_jumps  = 0;
    g_onGround = true;
    g_duck   = false;
    g_spawnX = (float)(W + 170);   // 第一波障碍放在屏幕外面一段距离，给玩家反应时间
    g_obs.clear();
}

// ---------------------------------------------------------------- 更新 ----
static void Update(float dt)
{
    // 撞死之后：只响应"按 R 重开"
    if (g_over)
    {
        if (g_keyHit['R'] || g_keyHit[VK_SPACE]) ResetGame();
        return;
    }

    // ---------------- 难度曲线：越跑越快 ----------------
    g_time  += dt;
    g_speed  = 340.0f + g_time * 7.5f;
    if (g_speed > 900.0f) g_speed = 900.0f;

    g_camX  += g_speed * dt;
    g_score += g_speed * dt * 0.085f;
    g_anim  += dt * (7.0f + g_speed * 0.010f);

    // ---------------- 1. 读输入 ----------------
    bool jumpKey = g_keyHit[VK_SPACE] || g_keyHit[VK_UP] || g_keyHit['W'];
    bool duckKey = g_keyDown[VK_DOWN] || g_keyDown['S'];

    g_duck = duckKey && g_onGround;

    // ---------------- 2. 起跳 / 二段跳 ----------------
    if (jumpKey)
    {
        if (g_onGround)
        {
            g_pyv = JUMP_V; g_onGround = false; g_duck = false; g_jumps = 1;
        }
        else if (g_jumps < 2)
        {
            g_pyv = JUMP2_V; g_jumps = 2;
        }
    }

    // ---------------- 3. 物理积分 ----------------
    g_pyv += GRAVITY * dt;
    if (duckKey && !g_onGround) g_pyv += GRAVITY * 0.9f * dt;
    g_py  += g_pyv * dt;

    if (g_py >= GROUND_Y)
    {
        g_py = (float)GROUND_Y; g_pyv = 0.0f; g_onGround = true; g_jumps = 0;
    }
    else
    {
        g_onGround = false;
    }

    // ---------------- 4. 生成障碍 ----------------
    // 核心思路：一直生成到"屏幕右边界 + 420"为止，间隔随速度放大
    while (g_spawnX < g_camX + W + 420.0f)
    {
        SpawnPattern(g_spawnX);
        float gap = g_speed * (0.80f + frand() * 0.62f);
        g_spawnX += gap;
    }

    // 飞出屏幕左侧的障碍及时删除，避免 vector 无限增长
    for (size_t i = 0; i < g_obs.size();)
    {
        if (g_obs[i].x + g_obs[i].w - g_camX < -120.0f) g_obs.erase(g_obs.begin() + i);
        else ++i;
    }

    // ---------------- 5. 碰撞检测（AABB）----------------
    float curH = g_duck ? PH_DUCK : PH;
    float px = PX + 4.0f;                 // 四周各缩进几像素 = 宽容判定
    float py = g_py - curH + 3.0f;
    float pw = PW - 8.0f;
    float ph = curH - 4.0f;

    for (size_t i = 0; i < g_obs.size(); ++i)
    {
        const Obstacle& o = g_obs[i];
        float ox = o.x - g_camX;
        float oy = o.y;
        float ow = o.w;
        float oh = o.h;

        if (px < ox + ow && px + pw > ox && py < oy + oh && py + ph > oy)
        {
            g_over = true;
            return;
        }
    }
}

// ------------------------------------------------------------ 结算界面 ----
static void DrawOver(HDC dc)
{
    // GDI 没有原生的半透明填充，用"隔行填黑"模拟 50% 遮罩
    for (int y = 0; y < H; y += 2)
        FillRectC(dc, 0, y, W, 1, RGB(8, 4, 18));

    DrawTextC(dc, L"GAME  OVER", W / 2, 140, g_fBig, RGB(255, 76, 120));

    wchar_t buf[64];
    swprintf_s(buf, L"本局得分   %d", (int)g_score);
    DrawTextC(dc, buf, W / 2, 250, g_fUI, RGB(150, 246, 255));

    DrawTextC(dc, L"按 [ R ] 重新开始      [ESC] 退出", W / 2, 330, g_fUI, RGB(255, 226, 120));
}

// ---------------------------------------------------------------- 渲染 ----
static void Render(void)
{
    HDC dc = g_memDC;

    BitBlt(dc, 0, 0, W, H, g_bgDC, 0, 0, SRCCOPY);   // 天空层
    DrawCity(dc);                                     // 城市层（视差 0.30）
    DrawAtmosphere(dc);                               // 辉光
    DrawGround(dc);                                   // 地面层（视差 1.00）
    DrawObstacles(dc);                                // 障碍（在角色身后一点）
    DrawPlayer(dc);                                   // 角色（画在地面之上）

    if (g_over) DrawOver(dc);                         // 结算遮罩永远画在最上层

    HDC wdc = GetDC(g_hwnd);
    BitBlt(wdc, 0, 0, W, H, dc, 0, 0, SRCCOPY);
    ReleaseDC(g_hwnd, wdc);
}

// ---------------------------------------------------------------- 消息 ----
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_KEYDOWN:
    {
        int k = (int)wp;
        if (k >= 0 && k < 256)
        {
            // lParam 的第 30 位 = "这条消息之前，这个键是不是已经按着了"
            // 为 0 说明是"刚按下"，于是记一次 keyHit（用于跳跃这种一次性动作）
            if (!(lp & 0x40000000)) g_keyHit[k] = true;
            g_keyDown[k] = true;
        }
        if (k == VK_ESCAPE) g_running = false;
        return 0;
    }

    case WM_KEYUP:
    {
        int k = (int)wp;
        if (k >= 0 && k < 256) g_keyDown[k] = false;
        return 0;
    }

    case WM_KILLFOCUS:
        // 窗口失去焦点时清空按键状态，否则切出去再切回来会"卡键"
        memset(g_keyDown, 0, sizeof(g_keyDown));
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        BitBlt(dc, 0, 0, W, H, g_memDC, 0, 0, SRCCOPY);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------- 入口 ----
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int)
{
    SetProcessDPIAware();

    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"Step06Wnd";
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX;
    RECT rc = { 0, 0, W, H };
    AdjustWindowRect(&rc, style, FALSE);

    g_hwnd = CreateWindowExW(0, L"Step06Wnd", L"STEP 06 · 障碍与碰撞",
        style, CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, hInst, NULL);
    if (!g_hwnd) return 0;

    // 后台缓冲
    HDC screen = GetDC(g_hwnd);
    g_memBmp = CreateCompatibleBitmap(screen, W, H);
    g_memDC  = CreateCompatibleDC(screen);
    SelectObject(g_memDC, g_memBmp);

    // 天空层缓冲
    g_bgBmp = CreateCompatibleBitmap(screen, W, H);
    g_bgDC  = CreateCompatibleDC(screen);
    SelectObject(g_bgDC, g_bgBmp);
    ReleaseDC(g_hwnd, screen);

    InitCity();
    BuildSky();

    // 结算界面要用的字体
    g_fBig = CreateFontW(56, 0, 0, 0, FW_HEAVY, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"微软雅黑");
    g_fUI = CreateFontW(21, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"微软雅黑");

    ResetGame();          // 初始化一局，否则第一帧会一次生成一堆障碍

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    LARGE_INTEGER freq, prev, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);

    while (g_running)
    {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT) { g_running = false; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g_running) break;

        QueryPerformanceCounter(&now);
        float dt = (float)((double)(now.QuadPart - prev.QuadPart) / (double)freq.QuadPart);
        prev = now;
        if (dt > 0.05f) dt = 0.05f;

        Update(dt);
        Render();

        // 每帧结束时清掉"刚按下"标记，这样 keyHit 只在按下那一帧为真
        memset(g_keyHit, 0, sizeof(g_keyHit));
    }
    return 0;
}
