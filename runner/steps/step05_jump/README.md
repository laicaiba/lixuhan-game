# STEP 05 · 跳起来（物理与输入）

> 目标：加上重力、跳跃、二段跳、下蹲——游戏"手感"基本由这一步决定。

## 三个数字定生死

```cpp
static const float GRAVITY = 2650.0f;   // 像素/秒²
static const float JUMP_V  = -900.0f;   // 起跳初速（负数 = 向上）
static const float JUMP2_V = -790.0f;   // 二段跳初速
```

**最大跳高**可以由动能定理直接算出来：

```
h = v² / 2g = 900² / (2 × 2650) ≈ 153 像素
```

而最高的障碍是 76 像素——**故意留了一倍余量**。这个余量就是"容错感"：
玩家不需要完美起跳，早一点晚一点都能过。

## 逐帧积分（半隐式欧拉）

```cpp
g_pyv += GRAVITY * dt;   // ① 速度受重力影响
g_py  += g_pyv  * dt;    // ② 位置受速度影响
```

顺序很重要：先更新速度再更新位置，比反过来更稳定。
这是游戏开发里 90% 的平台跳跃都在用的写法。

## 落地检测

```cpp
if (g_py >= GROUND_Y)      // 脚底穿到地面以下了
{
    g_py       = GROUND_Y; // 把它按回地面
    g_pyv      = 0.0f;     // 清零速度，否则会持续累积
    g_onGround = true;
    g_jumps    = 0;        // 重置跳跃次数，才能再次二段跳
}
```

## 二段跳

```cpp
if (jumpKey) {
    if (g_onGround)          { g_pyv = JUMP_V;  g_jumps = 1; }   // 第一段
    else if (g_jumps < 2)    { g_pyv = JUMP2_V; g_jumps = 2; }   // 第二段，更弱
}
```

## 关键点：keyDown 和 keyHit 是两回事

这是新手最容易踩的坑——如果直接用"是否按着空格"来判断跳跃，
**按住空格会连续起跳**，角色像直升机一样飞走。

```cpp
g_keyDown[k] = true;                              // 一直按住期间都为 true
if (!(lp & 0x40000000)) g_keyHit[k] = true;       // 只有"刚按下"那一帧为 true
```

`lParam` 的第 30 位表示"这条消息之前，这个键是不是已经按着了"。
为 0 才是真正的"按下瞬间"。

用途分工：

| 状态 | 用什么 | 为什么 |
|------|--------|--------|
| 跳跃 | `keyHit` | 一次性触发，按一次跳一次 |
| 下蹲 | `keyDown` | 需要按住持续生效 |

`g_keyHit` 必须在每帧结束时清零，否则会一直为真。

## 别忘了失焦清键

```cpp
case WM_KILLFOCUS:
    memset(g_keyDown, 0, sizeof(g_keyDown));
```

不然切出去再切回来，会出现"角色一直往一个方向跑"的卡键现象。

## 蹲下的两个作用

```cpp
g_duck = duckKey && g_onGround;                    // 地面：蹲下（压扁身高）
if (duckKey && !g_onGround) g_pyv += GRAVITY * 0.9f * dt;  // 空中：加速下落
```

蹲下把身高从 52 压到 30，这是躲无人机的前提（STEP 06 会用到）。

## 运行效果

空格起跳、空中再按一次二段跳、按住 S 下蹲、空中按 S 快速落地。
角色在空中会把腿收起来。

## 编译

```bat
cl /utf-8 /EHsc /O2 step05.cpp /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib
```

## 下一步

能跳了，但没有东西可跳 → **加障碍和碰撞检测**。
