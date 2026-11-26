// ============================================================================
//  STEP 01 · 打开一扇窗
// ----------------------------------------------------------------------------
//  这一步只做三件事：
//    1) 向 Windows 注册一个"窗口类"
//    2) 创建并显示窗口
//    3) 在 WM_PAINT 里画第一笔颜色
//
//  知识点：
//    - Win32 程序的最小骨架：WinMain + WndProc + 消息循环
//    - 所有 UI 都是"系统发消息 -> 你处理消息"
//    - ESC 关闭窗口：DestroyWindow -> WM_DESTROY -> PostQuitMessage
//
//  编译（VS 开发者命令行）：
//    cl /utf-8 /EHsc /O2 step01.cpp /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib
// ============================================================================
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

static const int W = 960;   // 客户区宽
static const int H = 540;   // 客户区高

// ---------------------------------------------------------------------------
//  窗口过程：系统把发生在这扇窗上的所有事情都送到这里
// ---------------------------------------------------------------------------
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);          // 让消息循环收到 WM_QUIT 后退出
        return 0;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);

        // 背景：深紫黑
        RECT r = { 0, 0, W, H };
        HBRUSH bg = CreateSolidBrush(RGB(12, 10, 30));
        FillRect(dc, &r, bg);
        DeleteObject(bg);            // GDI 对象用完必须释放

        // 正中央一个青色方块
        HBRUSH fg = CreateSolidBrush(RGB(80, 230, 255));
        RECT box = { W / 2 - 40, H / 2 - 30, W / 2 + 40, H / 2 + 30 };
        FillRect(dc, &box, fg);
        DeleteObject(fg);

        EndPaint(hwnd, &ps);
        return 0;
    }
    }

    // 其余消息交还给系统默认处理（移动、最小化、关闭按钮……）
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
//  程序入口
// ---------------------------------------------------------------------------
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int)
{
    SetProcessDPIAware();            // 高分屏下不要被系统拉伸模糊

    // 1) 注册窗口类
    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"Step01Wnd";
    RegisterClassExW(&wc);

    // 2) 创建窗口：固定尺寸、不可拉伸
    DWORD style = WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX;
    RECT rc = { 0, 0, W, H };
    AdjustWindowRect(&rc, style, FALSE);   // 把"客户区尺寸"换算成"窗口尺寸"

    HWND hwnd = CreateWindowExW(0, L"Step01Wnd", L"STEP 01 · 打开一扇窗",
        style, CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, hInst, NULL);
    if (!hwnd) return 0;

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    // 3) 消息循环
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);      // 转发给 WndProc
    }
    return 0;
}
