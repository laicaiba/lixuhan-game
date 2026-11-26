# STEP 07 · 完整版

> 目标：把前六步的零件焊成一个"有反馈、有闭环"的完整游戏。

这一步新增的东西可以分成两类。

---

## 一、反馈：让玩家"感觉到"发生了什么

### 1. 金币

```cpp
struct Coin { float x, y; float spin; };
```

`spin` 每帧增加，绘制时用 `fabsf(cosf(spin))` 把圆压扁——

```cpp
float sw = fabsf(cosf(c.spin));   // 1 → 0 → 1，模拟金币绕竖轴旋转
int   rw = (int)(11.0f * sw) + 2;
```

不需要任何贴图，一个椭圆宽度的变化就能读出"旋转"。

### 2. 粒子系统

```cpp
struct Particle { float x,y,vx,vy,life,maxLife,size; COLORREF col; int grav; };

void AddParticle(...)   // 加一个
// 更新：life 递减，vy += 重力，越大越暗越小
// 绘制：颜色按 life/maxLife 向背景色插值 = 淡出
```

一个结构体 + 一个 `vector` 就够用了，不需要引擎。
本项目用了四处：

| 场景 | 效果 |
|------|------|
| 起跳 / 落地 | 地面扬尘 |
| 二段跳 | 青色光环 |
| 吃金币 | 金色迸射 |
| 撞击 | 70 颗碎片 + 屏幕震动 |

### 3. 屏幕震动

```cpp
g_shake = 1.0f;                    // 撞击时置 1，每帧衰减
int sx = (int)((frand()*2-1) * g_game.shake * 9.0f);
BitBlt(wdc, sx, sy, W, H, g_memDC, 0, 0, SRCCOPY);   // 贴图时偏移
```

只改 `BitBlt` 的目标坐标，不重画内容。几十毫秒的抖动，
比任何"Game Over"文字都更能传达"撞得很重"。

### 4. 音效：不读文件，现场合成

```cpp
std::vector<char> MakeWav(float f0, float f1, float dur, float vol, int shape);
// 生成 44 字节 WAV 头 + 22.05kHz 16bit 单声道 PCM
// shape: 0=正弦 1=方波 2=噪声

PlaySoundA(data.data(), NULL, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
```

五个音效全部由几行数学公式生成：

| 音效 | 频率 | 波形 | 听感 |
|------|------|------|------|
| 跳跃 | 420 → 880 Hz | 方波 | 清脆的上扬 |
| 二段跳 | 660 → 1180 Hz | 方波 | 更高更急 |
| 吃金币 | 1180 → 1760 Hz | 正弦 | 叮 |
| 撞击 | 320 → 52 Hz | 噪声 | 闷响 |

好处：exe 里没有任何资源，复制一个文件就能玩。
注意 `SND_MEMORY` 要求数据在播放期间保持有效，所以必须存成全局变量。

---

## 二、闭环：四态状态机

```cpp
enum GameMode { M_MENU, M_PLAY, M_PAUSE, M_OVER };

switch (g_game.mode) {
    case M_MENU:  /* 待机动画，等空格 */  return;
    case M_PAUSE: /* 冻结，等空格继续 */  return;
    case M_OVER:  /* 显示成绩，等 R/空格 */ return;
    case M_PLAY:  /* 真正的游戏逻辑 */    break;
}
```

**要点：每个非 PLAY 状态都必须 `return`，绝不能掉进游戏逻辑。**
这次 bug 就出在这里——`M_MENU` 只推进了动画就 return，忘了读空格，
结果永远停在标题页。（所以现在每个状态分支都明确处理了自己的输入。）

### 窗口失焦自动暂停

```cpp
case WM_KILLFOCUS:
    if (g_game.mode == M_PLAY) g_game.mode = M_PAUSE;
```

玩家切出去看个网页，回来不会发现自己已经撞死了。

### 最高分存档

```cpp
GetModuleFileNameW(NULL, path, MAX_PATH);   // 拿到 exe 自己的路径
// 同目录下写 highscore.txt
```

存纯文本，4 字节，出问题也不影响游戏运行。

---

## 三、代码的七个板块

打开 `step07.cpp`，按这个顺序读：

| 行号区间（约） | 板块 | 内容 |
|---------------|------|------|
| 30–80 | A 常量与随机 | 尺寸、物理参数、`frand()` |
| 80–130 | B 绘制工具 | `Lerp` / `GetBrush` / `FillRectC` / `FillRound` / `FillCircle` / 文字 |
| 130–210 | C 音效合成 | `MakeWav` / `PlaySnd` |
| 210–330 | D 场景层 | 城市数据 / 天空烘焙 / `DrawCity` / `DrawAtmosphere` / `DrawGround` |
| 330–470 | E 实体层 | `DrawCoins` / `DrawObstacles` / `DrawPlayer` / `DrawParticles` |
| 470–720 | F 逻辑层 | 状态机 / 物理 / 生成 / 碰撞 / 粒子更新 |
| 720–820 | 界面 | `DrawHUD` / `DrawMenu` / `DrawPause` / `DrawOver` |
| 820–1050 | G 外壳 | `InitGraphics` / `WndProc` / `wWinMain` |

**分层的纪律：**

- E 只画图，不改状态
- F 只改状态，不碰 HDC
- D 只依赖 `camX`，不认识任何实体

所以调美术（E/D）和调手感（F）互不干扰。

---

## 运行效果

标题页 → 空格开始 → 躲避障碍吃金币 → 撞击后震屏+爆炸 → 结算 → 再来一局。
最高分自动保存。

## 编译

```bat
cl /utf-8 /EHsc /O2 step07.cpp /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib winmm.lib /OUT:Step07.exe
```

注意多了 `winmm.lib`（`PlaySound` 在多媒体库里）。

## 自检模式

```bat
Step07.exe --shot out.bmp          :: 模拟开局并离屏导出画面
Step07.exe --shot menu.bmp --menu  :: 导出标题页
```

`--shot` 内部会**模拟按一次空格并断言必须进入游戏状态**，
失败时返回退出码 2 —— 这就是上次那个 bug 的回归测试。

## 还可以继续加

- 障碍上下浮动 / 会追踪的浮游炮
- 冲刺（Shift）与无敌帧
- 连击与倍率
- 输入回放 / 帧同步
- 把绘制换成 Direct2D 做抗锯齿
