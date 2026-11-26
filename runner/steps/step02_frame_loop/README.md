# STEP 02 · 让画面动起来

> 目标：从"被动重绘"切换到"主动刷新"，并解决闪烁问题。

## 三个新机制

### 1. 主动渲染循环

```cpp
while (g_running)
{
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { ... }   // 先处理消息
    Update(dt);   // 再更新逻辑
    Render();     // 最后画一帧
}
```

用 `PeekMessage`（看一眼就走）代替 `GetMessage`（等不到就睡）。
这样每帧都能拿到控制权，游戏才会动。

### 2. 双缓冲：闪烁的终结者

不缓冲的画法：先刷背景色 → 再画方块，两笔之间屏幕被刷出一次，
肉眼看到的就是闪烁和撕裂。

```cpp
// 一次性创建，之后一直复用
g_memBmp = CreateCompatibleBitmap(screen, W, H);
g_memDC  = CreateCompatibleDC(screen);
SelectObject(g_memDC, g_memBmp);

// 每帧：全画在 g_memDC 上（用户看不见），最后一次性贴过去
BitBlt(windowDC, 0, 0, W, H, g_memDC, 0, 0, SRCCOPY);
```

另外把 `WM_ERASEBKGND` 直接 `return 1`，告诉系统"背景我自己处理，别擦"，
否则系统会先用背景刷填一遍，反而制造闪烁。

### 3. 高精度计时

```cpp
QueryPerformanceCounter(&now);
float dt = (now - prev) / freq;   // 这一帧花了多少秒
if (dt > 0.05f) dt = 0.05f;       // 钳制：防止卡顿后物体瞬移
```

**为什么必须乘 dt？**
`x += 5` 意思是"每帧移动 5 像素"，快机器 300fps 就会跑 5 倍速。
`x += 速度 * dt` 才是"每秒移动多少像素"，与帧率无关。

## 运行效果

一个青蓝色小方块在屏幕里左右匀速滑动，碰到边缘反弹，不闪烁。

## 编译

```bat
cl /utf-8 /EHsc /O2 step02.cpp /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib
```

## 下一步

画面还是"空"的 → **加背景**：渐变天空、星星、月亮、视差城市、滚动地面。
