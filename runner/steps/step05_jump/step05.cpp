// ============================================================================
//  STEP 05 · 跳起来（物理与输入）
// ----------------------------------------------------------------------------
//  这一步加入游戏最核心的手感来源：跳跃物理。三个数值决定一切：
//
//    重力 GRAVITY  = 2650 像素/秒²
//    起跳初速 JUMP_V = -900 像素/秒   （负数 = 向上，因为屏幕 y 轴朝下）
//    最大跳高 = v² / (2g) = 900² / (2×2650) ≈ 153 像素
//
//  每一帧的积分过程（半隐式欧拉，游戏开发里最常用的做法）：
//      速度 += 重力 × dt
//      位置 += 速度 × dt
//
//  二段跳 = 在空中且跳跃次数 < 2 时，把速度再重置一次（比第一段弱一点）。
//
//  为什么"按键按下瞬间"和"按键按住"要分开？
//    - keyDown（持续按住）：用于下蹲，按住一直蹲
//    - keyHit （本帧刚按下）：用于跳跃，否则按住空格会连跳
//  实现方式：WM_KEYDOWN 里判断 lParam 的 bit30 —— 0 表示"之前没按下"。
//
//  操作：空格 / ↑ / W 跳跃（空中再按一次二段跳），S / ↓ 下蹲
//
//  编译：cl /utf-8 /EHsc /O2 step05.cpp /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib
// ============================================================================
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <vector>
#include <cmath>
#include <unordered_map>
#include <cstring>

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

// ---------------------------------------------------------------- 更新 ----
static void Update(float dt)
{
    g_camX += g_speed * dt;      // 摄像机一直向前跑
    g_anim += dt * (7.0f + g_speed * 0.010f);

    // ---------------- 1. 读输入 ----------------
    bool jumpKey = g_keyHit[VK_SPACE] || g_keyHit[VK_UP] || g_keyHit['W'];
    bool duckKey = g_keyDown[VK_DOWN] || g_keyDown['S'];

    g_duck = duckKey && g_onGround;      // 只有站在地上才能蹲

    // ---------------- 2. 起跳 / 二段跳 ----------------
    if (jumpKey)
    {
        if (g_onGround)                  // 第一段：从地面起跳
        {
            g_pyv      = JUMP_V;
            g_onGround = false;
            g_duck     = false;
            g_jumps    = 1;
        }
        else if (g_jumps < 2)            // 第二段：空中再按一次
        {
            g_pyv   = JUMP2_V;
            g_jumps = 2;
        }
    }

    // ---------------- 3. 物理积分 ----------------
    g_pyv += GRAVITY * dt;                                  // v += g·dt
    if (duckKey && !g_onGround) g_pyv += GRAVITY * 0.9f * dt; // 空中按下 = 加速下落
    g_py  += g_pyv * dt;                                    // p += v·dt

    // ---------------- 4. 落地检测 ----------------
    if (g_py >= GROUND_Y)
    {
        g_py       = (float)GROUND_Y;
        g_pyv      = 0.0f;
        g_onGround = true;
        g_jumps    = 0;
    }
    else
    {
        g_onGround = false;
    }
}

// ---------------------------------------------------------------- 渲染 ----
static void Render(void)
{
    HDC dc = g_memDC;

    BitBlt(dc, 0, 0, W, H, g_bgDC, 0, 0, SRCCOPY);   // 天空层
    DrawCity(dc);                                     // 城市层（视差 0.30）
    DrawAtmosphere(dc);                               // 辉光
    DrawGround(dc);                                   // 地面层（视差 1.00）
    DrawPlayer(dc);                                   // 角色（画在地面之上）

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
    wc.lpszClassName = L"Step05Wnd";
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX;
    RECT rc = { 0, 0, W, H };
    AdjustWindowRect(&rc, style, FALSE);

    g_hwnd = CreateWindowExW(0, L"Step05Wnd", L"STEP 05 · 跳起来",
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
