// ============================================================================
//  STEP 02 · 让画面动起来
// ----------------------------------------------------------------------------
//  第一步的窗口只会响应"重绘消息"，画面是静止的。游戏需要每秒钟重画几十次。
//  这一步引入三个关键机制：
//
//    1) 主动渲染循环：不再依赖 WM_PAINT，自己 while 循环 -> 更新 -> 绘制
//    2) 双缓冲：先画到内存位图，再一次性贴到窗口，彻底消除闪烁
//    3) 高精度计时：用 QueryPerformanceCounter 算 dt，运动与帧率无关
//
//  效果：一个方块在屏幕上左右来回滑动，速度恒定（不受机器快慢影响）。
//
//  编译：cl /utf-8 /EHsc /O2 step02.cpp /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib
// ============================================================================
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

static const int W = 960;
static const int H = 540;

// ---------------------------------------------------------------- 全局 ----
static HWND           g_hwnd    = NULL;
static bool           g_running = true;
static HDC            g_memDC   = NULL;   // 后台缓冲区（内存画布）
static HBITMAP        g_memBmp  = NULL;

static float g_x  = 100.0f;               // 方块横坐标（逻辑单位：像素）
static float g_vx = 260.0f;               // 横向速度（像素/秒）

// ---------------------------------------------------------------- 绘制 ----
static HBRUSH Brush(COLORREF c)
{
    // 简化版：直接创建。完整的游戏里会用缓存，避免每帧创建大量 GDI 对象。
    return CreateSolidBrush(c);
}

static void FillRectC(HDC dc, int x, int y, int w, int h, COLORREF c)
{
    RECT r = { x, y, x + w, y + h };
    HBRUSH b = Brush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

// -------------------------------------------------------------- 双缓冲 ----
static void InitBuffer(HWND hwnd)
{
    HDC screen = GetDC(hwnd);

    g_memBmp = CreateCompatibleBitmap(screen, W, H);   // 一张和屏幕兼容的位图
    g_memDC  = CreateCompatibleDC(screen);             // 一个内存 DC
    SelectObject(g_memDC, g_memBmp);                   // 把位图作为画布

    ReleaseDC(hwnd, screen);
}

// ---------------------------------------------------------------- 更新 ----
static void Update(float dt)
{
    g_x += g_vx * dt;                       // 速度 × 时间 = 位移，帧率无关

    // 碰到边界就反弹
    if (g_x < 0) { g_x = 0; g_vx = -g_vx; }
    if (g_x + 80 > W) { g_x = (float)(W - 80); g_vx = -g_vx; }
}

// ---------------------------------------------------------------- 渲染 ----
static void Render(void)
{
    // 全部画到 g_memDC（看不见），最后一步才贴到窗口
    FillRectC(g_memDC, 0, 0, W, H, RGB(12, 10, 30));

    FillRectC(g_memDC, (int)g_x, H / 2 - 30, 80, 60, RGB(80, 230, 255));
    FillRectC(g_memDC, (int)g_x + 10, H / 2 - 20, 60, 40, RGB(14, 42, 72));
    FillRectC(g_memDC, (int)g_x + 28, H / 2 - 8, 10, 10, RGB(255, 255, 255));

    HDC dc = GetDC(g_hwnd);
    BitBlt(dc, 0, 0, W, H, g_memDC, 0, 0, SRCCOPY);    // 一次性贴图
    ReleaseDC(g_hwnd, dc);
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
        return 1;                     // 告诉系统"我自己画"，避免额外闪一下

    case WM_PAINT:
    {
        // 我们的循环在主动刷新，这里只需要把已有画面贴一次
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
    wc.lpszClassName = L"Step02Wnd";
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX;
    RECT rc = { 0, 0, W, H };
    AdjustWindowRect(&rc, style, FALSE);

    g_hwnd = CreateWindowExW(0, L"Step02Wnd", L"STEP 02 · 让画面动起来",
        style, CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, hInst, NULL);
    if (!g_hwnd) return 0;

    InitBuffer(g_hwnd);
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    // ---------- 主循环 ----------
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
        if (dt > 0.05f) dt = 0.05f;      // 卡顿时钳制，防止物体"瞬移"

        Update(dt);
        Render();
    }

    return 0;
}
