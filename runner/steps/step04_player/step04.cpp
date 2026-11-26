// ============================================================================
//  STEP 04 · 主角登场
// ----------------------------------------------------------------------------
//  背景有了，现在放一个"人"进去。这一步只做绘制，不做物理（下一步才跳）。
//
//  角色不是一个图片，而是用十几个矩形/圆角矩形拼出来的小机器人：
//
//      头部  ┌────┐      两根"眼睛"用白色小方块，最抓视线
//            │ ●● │
//      身体  ├────┤      胸口一颗橙色能量灯，跑步时会一闪一闪
//            │ ▭  │
//      双腿  └─┬┬─┘      靠 sin(时间) 左右交替摆动，制造跑步感
//
//  关键思路：所有坐标都相对 (x, top) 计算，这样角色整体移动时不用改每一笔。
//  动画：g_anim 每秒累加（速度越快累加越快），用 sin(g_anim) 就能得到 -1~1
//        的周期值，腿摆、身体起伏全都由它驱动。
//
//  编译：cl /utf-8 /EHsc /O2 step04.cpp /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib
// ============================================================================
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <vector>
#include <cmath>
#include <unordered_map>

static const int   W        = 960;
static const int   H        = 540;
static const int   GROUND_Y = 448;      // 地平线（地面顶部）
static const float CITY_SPAN = 1600.0f; // 城市剪影一屏的总长度（循环平铺用）

// ---- 角色尺寸：后面所有碰撞判定都依赖这三个数 ----
static const float PW = 34.0f;          // 宽
static const float PH = 52.0f;          // 站立高
static const float PX = 150.0f;         // 角色的横坐标永远固定在这个位置（世界在动，人不动）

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
static float g_py    = (float)GROUND_Y;   // 角色脚底所在的 y（下一步会被物理改写）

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
    int x  = (int)PX;
    int y  = (int)(g_py - PH);
    int hh = (int)PH;

    COLORREF glow  = RGB(34, 116, 156);   // 外描边（模拟霓虹发光）
    COLORREF body  = RGB(76, 232, 255);   // 主体青色
    COLORREF inner = RGB(13, 42, 72);     // 内层深蓝，形成"面板"感
    COLORREF eye   = RGB(255, 255, 255);

    // 腿的摆动幅度：sin 在 -1~1 之间循环，乘 4.5 就是 ±4.5 像素
    int swing = (int)(sinf(g_anim) * 4.5f);

    // ---------- 双腿（先画，因为身体要盖住腿根）----------
    FillRectC(dc, x + 8 + swing,  y + 38, 7, 14, RGB(38, 152, 194));
    FillRectC(dc, x + 19 - swing, y + 38, 7, 14, RGB(38, 152, 194));
    // 脚底的一小条亮色，让"落地"有存在感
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

    // 动画时钟：跑得越快，腿摆得越快
    g_anim += dt * (7.0f + g_speed * 0.010f);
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
        if (wp == VK_ESCAPE) g_running = false;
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
    wc.lpszClassName = L"Step04Wnd";
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX;
    RECT rc = { 0, 0, W, H };
    AdjustWindowRect(&rc, style, FALSE);

    g_hwnd = CreateWindowExW(0, L"Step04Wnd", L"STEP 04 · 主角登场",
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
    }
    return 0;
}
