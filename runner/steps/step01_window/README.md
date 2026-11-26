# STEP 01 · 打开一扇窗

> 目标：用纯 Win32 API 创建一个 960×540 的窗口，画上第一笔颜色。

## 这一步做了什么

| 动作 | 对应 API | 说明 |
|------|----------|------|
| 注册窗口类 | `RegisterClassExW` | 告诉系统"我要开一个这种款式的窗口"，并登记回调函数 |
| 创建窗口 | `CreateWindowExW` | 真正造出窗口对象 |
| 显示 | `ShowWindow` + `UpdateWindow` | 显示并触发第一次重绘 |
| 跑消息循环 | `GetMessage / DispatchMessage` | 不断把系统事件送到 `WndProc` |

## 关键点：一切都是消息

程序本身不主动干活，它只是在**等消息**：

```
用户按键 → 系统投递 WM_KEYDOWN → 消息循环取出 → DispatchMessage → WndProc 处理
```

`WM_PAINT` 就是"该重画了"的消息。这一步所有绘制都写在 `WM_PAINT` 里，
所以画面是**静态**的——只有窗口被拖动、遮挡后才会重画一次。

这正是 STEP 02 要解决的问题。

## 客户区 vs 窗口尺寸

```cpp
RECT rc = { 0, 0, W, H };
AdjustWindowRect(&rc, style, FALSE);   // 把 960×540 的"客户区"换算成带边框的"窗口"
```

不换算的话，实际可绘制区域会比 960×540 小一圈（少了标题栏和边框）。

## 运行效果

深紫黑背景，正中央一块 80×60 的青色方块，按 ESC 或点关闭按钮退出。

## 编译

```bat
cl /utf-8 /EHsc /O2 step01.cpp /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib
```

## 上一步没有 / 下一步加什么

- 上一步：无
- 下一步 → **主动渲染循环 + 双缓冲 + 高精度计时**，让画面动起来
