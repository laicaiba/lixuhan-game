// ============================================================
//  深空吞噬者 · VOID DEVOURER  ——  C++ 控制台版
//  Windows 控制台 / 零第三方依赖 / 单文件
//  编译: cl /utf-8 /std:c++17 /O2 /EHsc void_devourer.cpp
//        g++ -O2 -std=c++17 void_devourer.cpp -o void_devourer.exe
//  玩法: WASD 移动  空格 相位冲刺  自动攻击  升级三选一(1/2/3)
//        活过 10 分钟，途中 3:00 / 6:30 / 9:30 各有一个 Boss
// ============================================================
#define NOMINMAX
#include <windows.h>
#include <conio.h>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <cstdlib>
#include <vector>
#include <string>
#include <chrono>
#include <algorithm>

using namespace std;

// ---------------- 基础 ----------------
static HANDLE hOut = INVALID_HANDLE_VALUE;
static int SW = 110, SH = 38;      // 控制台缓冲尺寸
static const int PLAY_TOP = 4;     // HUD 占 0..3 行

struct Vec { float x = 0, y = 0; };
static inline float vlen(Vec v) { return sqrtf(v.x * v.x + v.y * v.y); }
static inline Vec vnorm(Vec v) { float l = vlen(v); return l > 1e-5f ? Vec{ v.x / l, v.y / l } : Vec{ 0,0 }; }
static inline float rndf(float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); }
static inline int   rndi(int a, int b) { return a + rand() % (b - a + 1); }

// ---------------- 调色板 ----------------
enum Color {
    C_BG, C_WHITE, C_CYAN, C_GREEN, C_MAGENTA, C_ORANGE, C_PURPLE,
    C_RED, C_YELLOW, C_TEAL, C_GRAY, C_PINK, C_DIM, C_COUNT
};
struct RGB { int r, g, b; };
static const RGB PAL[C_COUNT] = {
    {  6,  8, 18 }, // BG
    {234,246,255 }, // WHITE
    { 79,195,255 }, // CYAN
    { 93,255,138 }, // GREEN
    {255,122,224 }, // MAGENTA
    {255,160, 77 }, // ORANGE
    {176,109,255 }, // PURPLE
    {255, 90,110 }, // RED
    {255,215,106 }, // YELLOW
    { 77,255,210 }, // TEAL
    {120,150,190 }, // GRAY
    {255,180,220 }, // PINK
    { 40, 52, 80 }, // DIM
};
static wstring COLCODE[C_COUNT];

// ---------------- 屏幕缓冲（宽字符） ----------------
static vector<wchar_t> bch;
static vector<unsigned char> bcl;

static inline int dispW(wchar_t c) {
    // 粗略东亚宽字符判定
    unsigned int u = (unsigned int)c;
    if (u >= 0x1100 && (u <= 0x115F || u == 0x2329 || u == 0x232A ||
        (u >= 0x2E80 && u <= 0xA4CF) || (u >= 0xAC00 && u <= 0xD7A3) ||
        (u >= 0xF900 && u <= 0xFAFF) || (u >= 0xFE30 && u <= 0xFE6F) ||
        (u >= 0xFF00 && u <= 0xFF60) || (u >= 0xFFE0 && u <= 0xFFE6)))
        return 2;
    return 1;
}

static void bufClear() {
    for (size_t i = 0; i < bch.size(); i++) { bch[i] = L' '; bcl[i] = C_BG; }
}
static inline void put(int x, int y, wchar_t c, int col) {
    if (x < 0 || y < 0 || x >= SW || y >= SH) return;
    bch[y * SW + x] = c; bcl[y * SW + x] = (unsigned char)col;
}
static void textAt(int x, int y, const wstring& s, int col) {
    int cx = x;
    for (wchar_t c : s) {
        int w = dispW(c);
        if (cx + w > SW) break;
        put(cx, y, c, col);
        if (w == 2) put(cx + 1, y, 0, col); // 0 = 被宽字符占用
        cx += w;
    }
}
static int twidth(const wstring& s) { int w = 0; for (wchar_t c : s) w += dispW(c); return w; }
static void box(int x, int y, int w, int h, int col) {
    for (int i = 1; i < w - 1; i++) { put(x + i, y, L'-', col); put(x + i, y + h - 1, L'-', col); }
    for (int j = 1; j < h - 1; j++) { put(x, y + j, L'|', col); put(x + w - 1, y + j, L'|', col); }
    put(x, y, L'+', col); put(x + w - 1, y, L'+', col);
    put(x, y + h - 1, L'+', col); put(x + w - 1, y + h - 1, L'+', col);
}

static void dumpBuf(const char* path) {
    string out;
    for (int y = 0; y < SH - 1; y++) {
        wstring row;
        for (int x = 0; x < SW - 1; x++) {
            wchar_t c = bch[y * SW + x];
            if (c == 0) continue;
            row += c;
        }
        int n = WideCharToMultiByte(CP_UTF8, 0, row.c_str(), (int)row.size(), nullptr, 0, nullptr, nullptr);
        string s2(n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, row.c_str(), (int)row.size(), &s2[0], n, nullptr, nullptr);
        out += s2; out += "\r\n";
    }
    FILE* f = fopen(path, "wb");
    if (f) { fwrite(out.data(), 1, out.size(), f); fclose(f); }
}

static void flush() {
    static wstring s;
    s.clear(); s.reserve((size_t)SW * SH * 2 + 64);
    s += L"\x1b[H";
    int cur = -1;
    for (int y = 0; y < SH - 1; y++) {
        for (int x = 0; x < SW - 1; x++) {
            wchar_t c = bch[y * SW + x];
            if (c == 0) continue;
            int cl = bcl[y * SW + x];
            if (cl != cur) { s += COLCODE[cl]; cur = cl; }
            s += c;
        }
        if (y < SH - 2) s += L"\x1b[0m\r\n";
    }
    s += L"\x1b[0m\x1b[J";
    DWORD written = 0;
    WriteConsoleW(hOut, s.c_str(), (DWORD)s.size(), &written, nullptr);
}

static void setupConsole() {
    SetConsoleOutputCP(CP_UTF8);
    hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    GetConsoleMode(hOut, &mode);
    SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING | ENABLE_PROCESSED_OUTPUT);
    CONSOLE_CURSOR_INFO ci{};
    if (GetConsoleCursorInfo(hOut, &ci)) { ci.bVisible = FALSE; SetConsoleCursorInfo(hOut, &ci); }

    for (int i = 0; i < C_COUNT; i++) {
        wchar_t b[48];
        swprintf(b, 48, L"\x1b[38;2;%d;%d;%dm", PAL[i].r, PAL[i].g, PAL[i].b);
        COLCODE[i] = b;
    }

    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (GetConsoleScreenBufferInfo(hOut, &csbi)) {
        SW = min<int>(csbi.dwSize.X, 120);
        SH = min<int>(csbi.dwSize.Y, 44);
    }
    if (SW < 90) SW = max<int>(csbi.dwSize.X, 90);
    if (SH < 30) SH = 30;
    bch.assign((size_t)SW * SH, L' ');
    bcl.assign((size_t)SW * SH, C_BG);
    wstring clear = L"\x1b[2J\x1b[H";
    DWORD w; WriteConsoleW(hOut, clear.c_str(), (DWORD)clear.size(), &w, nullptr);
}

// ---------------- 游戏数据 ----------------
enum State { ST_MENU, ST_PLAY, ST_LEVELUP, ST_PAUSE, ST_OVER, ST_WIN };

enum WType { W_FIRE, W_BLADE, W_THUNDER, W_NOVA, W_FROST, W_COUNT };
enum PType { P_MIGHT, P_HASTE, P_SWIFT, P_HEART, P_ARMOR, P_MAGNET, P_REGEN, P_COUNT };
enum EType { E_SLIME, E_BAT, E_BRUTE, E_SPITTER, E_BOSS };

struct Weapon { int type = 0; int level = 1; float t = 0; float angle = 0; float frostT = 0; };

struct Enemy {
    int id = 0; int type = E_SLIME;
    Vec p; float hp = 1, maxhp = 1, spd = 1, dmg = 1, r = 0.7f;
    float shootT = 2, bladeCd = 0, slowT = 0, wob = 0;
    int xp = 1; bool dead = false;
};

struct Bullet { Vec p, v; float dmg = 1, life = 1; int pierce = 1; vector<int> hit; };
struct EBullet { Vec p, v; float dmg = 4, life = 3; };
struct Gem { Vec p; float val = 1, vx = 0, vy = 0; };
struct Particle { Vec p; float vx = 0, vy = 0, life = .4f, t = .4f; wchar_t ch = L'*'; int col = C_WHITE; };
struct Nova { Vec p; float r = 0, maxR = 10, dmg = 10; vector<int> hit; int col = C_PURPLE; };
struct Bolt { Vec p; float t = .25f; };
struct Choice { bool weapon = true; int type = 0; bool isNew = false; };

// 武器属性表
static int  wMax(int) { return 8; }
static float wCd(int t, int lv) {
    switch (t) {
        case W_FIRE:    return 1.05f - 0.06f * lv;
        case W_THUNDER: return 2.30f - 0.13f * lv;
        case W_NOVA:    return 4.20f - 0.22f * lv;
    }
    return 1.0f;
}
static float wDmg(int t, int lv) {
    switch (t) {
        case W_FIRE:    return 12 + 5 * lv;
        case W_BLADE:   return 7 + 4 * lv;
        case W_THUNDER: return 18 + 9 * lv;
        case W_NOVA:    return 14 + 8 * lv;
        case W_FROST:   return 3 + 2.5f * lv;
    }
    return 5;
}
static int wCount(int t, int lv) {
    switch (t) {
        case W_FIRE:    return 1 + lv / 3;
        case W_BLADE:   return 1 + (lv + 1) / 2;
        case W_THUNDER: return 1 + (lv + 1) / 3;
    }
    return 1;
}
static const wchar_t* wName(int t) {
    switch (t) {
        case W_FIRE: return L"炽焰弹";
        case W_BLADE: return L"虚空刃环";
        case W_THUNDER: return L"天罚闪电";
        case W_NOVA: return L"湮灭冲击";
        case W_FROST: return L"绝对零度";
    }
    return L"?";
}
static const wchar_t* wShort(int t) {
    switch (t) {
        case W_FIRE: return L"炽";
        case W_BLADE: return L"刃";
        case W_THUNDER: return L"雷";
        case W_NOVA: return L"湮";
        case W_FROST: return L"冰";
    }
    return L"?";
}
static const wchar_t* wTag(int t) {
    switch (t) {
        case W_FIRE: return L"主动 · 追踪";
        case W_BLADE: return L"环绕 · 近战";
        case W_THUNDER: return L"随机 · 爆发";
        case W_NOVA: return L"脉冲 · 范围";
        case W_FROST: return L"光环 · 减速";
    }
    return L"";
}
static const wchar_t* pName(int t) {
    switch (t) {
        case P_MIGHT: return L"狂暴之力";
        case P_HASTE: return L"时之沙漏";
        case P_SWIFT: return L"疾风之靴";
        case P_HEART: return L"生命熔炉";
        case P_ARMOR: return L"虚空护甲";
        case P_MAGNET: return L"引力核心";
        case P_REGEN: return L"再生之种";
    }
    return L"?";
}
static const wchar_t* pShort(int t) {
    switch (t) {
        case P_MIGHT: return L"力";
        case P_HASTE: return L"沙";
        case P_SWIFT: return L"靴";
        case P_HEART: return L"心";
        case P_ARMOR: return L"甲";
        case P_MAGNET: return L"磁";
        case P_REGEN: return L"芽";
    }
    return L"?";
}
static const wchar_t* pDesc(int t) {
    switch (t) {
        case P_MIGHT: return L"所有伤害 +12%";
        case P_HASTE: return L"武器冷却 -8%";
        case P_SWIFT: return L"移动速度 +8%";
        case P_HEART: return L"最大生命 +25";
        case P_ARMOR: return L"受到伤害 -1";
        case P_MAGNET: return L"拾取范围 +40%";
        case P_REGEN: return L"每秒回复 0.6 生命";
    }
    return L"";
}

// ---------------- Game ----------------
struct Game {
    State st = ST_MENU;
    float time = 0;
    int kills = 0, pendingLevels = 0;
    bool bossDone[3] = { false,false,false };

    Vec pp; float pr = 0.7f;
    float hp = 100, maxhp = 100, speed = 11;
    float iframes = 0, dashT = 0, dashCd = 0;
    Vec dashDir{ 1,0 }, face{ 1,0 };

    int level = 1; float xp = 0, xpNext = 6;
    vector<Weapon> weapons;
    int pass[P_COUNT] = {};

    vector<Enemy> enemies;
    vector<Bullet> bullets;
    vector<EBullet> ebullets;
    vector<Gem> gems;
    vector<Particle> parts;
    vector<Nova> novas;
    vector<Bolt> bolts;
    vector<Choice> choices;

    float camX = 0, camY = 0, spawnT = 1, shake = 0;
    int nextId = 1, frame = 0;

    int playW() const { return SW - 1; }
    int playH() const { return SH - PLAY_TOP - 2; }

    void reset() {
        st = ST_PLAY; time = 0; kills = 0; pendingLevels = 0;
        for (int i = 0; i < 3; i++) bossDone[i] = false;
        pp = { 0,0 }; hp = maxhp = 100; speed = 11; iframes = dashT = dashCd = 0;
        face = { 1,0 }; dashDir = { 1,0 };
        level = 1; xp = 0; xpNext = 6;
        weapons.clear(); for (int i = 0; i < P_COUNT; i++) pass[i] = 0;
        enemies.clear(); bullets.clear(); ebullets.clear(); gems.clear();
        parts.clear(); novas.clear(); bolts.clear(); choices.clear();
        spawnT = 1; shake = 0; nextId = 1; frame = 0;
        addWeapon(W_FIRE);
    }
    void addWeapon(int t) { Weapon w; w.type = t; w.level = 1; w.t = 0; weapons.push_back(w); }

    float might() const { return 1.0f + pass[P_MIGHT] * 0.12f; }
    float haste() const { return 1.0f - pass[P_HASTE] * 0.08f; }
    float magnet() const { return 4.3f * (1.0f + pass[P_MAGNET] * 0.4f); }

    // ---- 敌人模板 ----
    void enemyStats(int t, float& r, float& hp0, float& spd, float& dmg, int& xp) const {
        switch (t) {
            case E_SLIME:   r = 0.7f; hp0 = 18; spd = 3.2f; dmg = 8;  xp = 1; break;
            case E_BAT:     r = 0.5f; hp0 = 12; spd = 6.4f; dmg = 6;  xp = 1; break;
            case E_BRUTE:   r = 1.2f; hp0 = 88; spd = 2.2f; dmg = 16; xp = 4; break;
            case E_SPITTER: r = 0.6f; hp0 = 28; spd = 2.6f; dmg = 8;  xp = 3; break;
            default:        r = 2.2f; hp0 = 2200; spd = 2.4f; dmg = 26; xp = 80; break;
        }
    }
    void spawnEnemy() {
        vector<int> pool;
        pool.push_back(E_SLIME);
        if (time > 25) { pool.push_back(E_BAT); }
        if (time > 60) { pool.push_back(E_BRUTE); pool.push_back(E_BAT); }
        if (time > 100) { pool.push_back(E_SPITTER); }
        if (time > 180) { pool.push_back(E_BAT); pool.push_back(E_SPITTER); }

        int t = pool[rndi(0, (int)pool.size() - 1)];
        Enemy e; e.id = nextId++;
        e.type = t;
        float ang = rndf(0, 6.2831853f);
        float R = max(playW(), playH()) * 0.75f + 6;
        e.p.x = pp.x + cosf(ang) * R;
        e.p.y = pp.y + sinf(ang) * R;
        float r, hp0, spd, dmg; int xp;
        enemyStats(t, r, hp0, spd, dmg, xp);
        e.r = r; e.maxhp = hp0 * (1.0f + time / 60.0f * 0.40f); e.hp = e.maxhp;
        e.spd = spd; e.dmg = dmg; e.xp = xp; e.shootT = rndf(1.5f, 3);
        e.wob = rndf(0, 6.28f);
        enemies.push_back(e);
    }
    void spawnBoss() {
        Enemy e; e.id = nextId++; e.type = E_BOSS;
        float ang = rndf(0, 6.2831853f);
        float R = max(playW(), playH()) * 0.6f;
        e.p.x = pp.x + cosf(ang) * R; e.p.y = pp.y + sinf(ang) * R;
        e.r = 2.2f; e.maxhp = 1800.0f * (1.0f + time / 300.0f * 1.2f) * (time > 540 ? 2.0f : 1.0f);
        e.hp = e.maxhp; e.spd = 2.4f; e.dmg = 26; e.xp = 80; e.shootT = 2; e.wob = 0;
        enemies.push_back(e);
        shake = 1.2f;
    }

    // ---- 特效 ----
    void burst(Vec p, int col, int n, float spd) {
        for (int i = 0; i < n; i++) {
            Particle q; float a = rndf(0, 6.28f), s = rndf(spd * 0.3f, spd);
            q.p = p; q.vx = cosf(a) * s; q.vy = sinf(a) * s;
            q.life = q.t = rndf(0.15f, 0.4f);
            q.ch = (rand() % 3 == 0) ? L'*' : L'.';
            q.col = col;
            parts.push_back(q);
        }
    }
    void hurtEnemy(Enemy& e, float dmg, float kx, float ky, float kb) {
        e.hp -= dmg;
        float l = sqrtf(kx * kx + ky * ky);
        if (l > 0.001f && kb > 0) { e.p.x += kx / l * kb * 0.01f; e.p.y += ky / l * kb * 0.01f; }
        if (e.hp <= 0) e.dead = true;
    }

    void nearest(Vec from, float maxR, int& idx, float& bestD) {
        idx = -1; bestD = maxR * maxR;
        for (int i = 0; i < (int)enemies.size(); i++) {
            if (enemies[i].dead) continue;
            float dx = enemies[i].p.x - from.x, dy = enemies[i].p.y - from.y;
            float d = dx * dx + dy * dy;
            if (d < bestD) { bestD = d; idx = i; }
        }
    }

    // ---- 升级 ----
    void buildChoices() {
        choices.clear();
        vector<Choice> pool;
        for (auto& w : weapons)
            if (w.level < wMax(w.type)) pool.push_back({ true, w.type, false });
        if ((int)weapons.size() < 5)
            for (int t = 0; t < W_COUNT; t++) {
                bool owned = false;
                for (auto& w : weapons) if (w.type == t) owned = true;
                if (!owned) pool.push_back({ true, t, true });
            }
        for (int t = 0; t < P_COUNT; t++)
            if (pass[t] < 5) pool.push_back({ false, t, false });

        for (int k = 0; k < 3 && !pool.empty(); k++) {
            int i = rndi(0, (int)pool.size() - 1);
            choices.push_back(pool[i]);
            pool.erase(pool.begin() + i);
        }
        st = ST_LEVELUP;
    }
    void applyChoice(int i) {
        if (i < 0 || i >= (int)choices.size()) return;
        Choice c = choices[i];
        if (c.weapon) {
            bool found = false;
            for (auto& w : weapons) if (w.type == c.type) { w.level++; found = true; }
            if (!found) addWeapon(c.type);
        } else {
            pass[c.type]++;
            switch (c.type) {
                case P_SWIFT:  speed *= 1.08f; break;
                case P_HEART:  maxhp += 25; hp = min(maxhp, hp + 25); break;
                case P_REGEN:  break; // 在 update 中按 pass 计算
            }
        }
        if (xp >= xpNext) { xp -= xpNext; level++; xpNext = 5 + level * 2.6f + level * level * 0.15f; buildChoices(); }
        else st = ST_PLAY;
    }

    // ---- 武器 ----
    void updateWeapons(float dt) {
        float M = might(), H = haste();
        for (auto& w : weapons) {
            switch (w.type) {
                case W_FIRE: {
                    w.t -= dt;
                    if (w.t <= 0) {
                        int ni; float bd;
                        nearest(pp, 40, ni, bd);
                        if (ni >= 0) {
                            w.t = wCd(W_FIRE, w.level) * H;
                            int n = wCount(W_FIRE, w.level);
                            Vec tp = enemies[ni].p;
                            float base = atan2f(tp.y - pp.y, tp.x - pp.x);
                            for (int i = 0; i < n; i++) {
                                float a = base + (i - (n - 1) / 2.0f) * 0.22f;
                                Bullet b;
                                b.p = pp; b.v = { cosf(a) * 24, sinf(a) * 24 };
                                b.dmg = wDmg(W_FIRE, w.level) * M; b.life = 1.2f; b.pierce = 1;
                                bullets.push_back(b);
                            }
                        }
                    }
                    break;
                }
                case W_BLADE: {
                    w.angle += (2.4f + 0.12f * w.level) * dt;
                    int n = wCount(W_BLADE, w.level);
                    float R = 4.6f + 0.3f * w.level;
                    float dmg = wDmg(W_BLADE, w.level) * M;
                    for (int i = 0; i < n; i++) {
                        float a = w.angle + i * 6.2831853f / n;
                        float bx = pp.x + cosf(a) * R, by = pp.y + sinf(a) * R;
                        for (auto& e : enemies) {
                            if (e.dead || e.bladeCd > 0) continue;
                            float dx = e.p.x - bx, dy = e.p.y - by;
                            float rr = e.r + 0.6f;
                            if (dx * dx + dy * dy < rr * rr) {
                                e.bladeCd = 0.35f;
                                hurtEnemy(e, dmg, dx, dy, 160);
                            }
                        }
                    }
                    break;
                }
                case W_THUNDER: {
                    w.t -= dt;
                    if (w.t <= 0) {
                        vector<int> cand;
                        for (int i = 0; i < (int)enemies.size(); i++)
                            if (!enemies[i].dead && (enemies[i].p.x - pp.x) * (enemies[i].p.x - pp.x) + (enemies[i].p.y - pp.y) * (enemies[i].p.y - pp.y) < 900)
                                cand.push_back(i);
                        if (!cand.empty()) {
                            w.t = wCd(W_THUNDER, w.level) * H;
                            int n = min<int>(wCount(W_THUNDER, w.level), (int)cand.size());
                            for (int k = 0; k < n; k++) {
                                int ei = cand[rndi(0, (int)cand.size() - 1)];
                                Vec c = enemies[ei].p;
                                Bolt bo; bo.p = c; bolts.push_back(bo);
                                for (auto& e : enemies) {
                                    if (e.dead) continue;
                                    float dx = e.p.x - c.x, dy = e.p.y - c.y;
                                    if (dx * dx + dy * dy < 9.0f) hurtEnemy(e, wDmg(W_THUNDER, w.level) * M, dx, dy, 60);
                                }
                                burst(c, C_YELLOW, 6, 14);
                            }
                        }
                    }
                    break;
                }
                case W_NOVA: {
                    w.t -= dt;
                    if (w.t <= 0) {
                        w.t = wCd(W_NOVA, w.level) * H;
                        Nova n; n.p = pp; n.r = 0; n.maxR = 10 + 1.2f * w.level;
                        n.dmg = wDmg(W_NOVA, w.level) * M; n.col = C_PURPLE;
                        novas.push_back(n);
                        shake = max(shake, 0.5f);
                    }
                    break;
                }
                case W_FROST: {
                    w.frostT -= dt;
                    if (w.frostT <= 0) {
                        w.frostT = 0.5f;
                        float R = 7 + 0.9f * w.level;
                        for (auto& e : enemies) {
                            if (e.dead) continue;
                            float dx = e.p.x - pp.x, dy = e.p.y - pp.y;
                            if (dx * dx + dy * dy < (R + e.r) * (R + e.r)) {
                                hurtEnemy(e, wDmg(W_FROST, w.level) * 0.5f * M, 0, 0, 0);
                                e.slowT = 0.6f;
                            }
                        }
                    }
                    break;
                }
            }
        }
    }

    // ---- 主更新 ----
    // 返回 true 表示本帧需要中断（升级 / 死亡 / 胜利）
    bool update(float dt, bool kUp, bool kDown, bool kLeft, bool kRight, bool kDash) {
        if (st != ST_PLAY) return false;
        time += dt;
        frame++;

        // 移动
        float mx = (kRight ? 1.f : 0.f) - (kLeft ? 1.f : 0.f);
        float my = (kDown ? 1.f : 0.f) - (kUp ? 1.f : 0.f);
        if (mx != 0 || my != 0) {
            float l = sqrtf(mx * mx + my * my);
            mx /= l; my /= l;
            face = { mx, my };
        }
        dashCd -= dt;
        if (kDash && dashCd <= 0) {
            dashCd = 2.4f; dashT = 0.16f; iframes = max(iframes, 0.32f);
            if (mx != 0 || my != 0) dashDir = { mx,my }; else dashDir = face;
        }
        float spd = speed;
        if (dashT > 0) { dashT -= dt; spd *= 3.4f; }
        pp.x += (mx * spd + dashDir.x * (dashT > 0 ? spd : 0)) * dt;
        pp.y += (my * spd + dashDir.y * (dashT > 0 ? spd : 0)) * dt;

        iframes -= dt;
        hp = min(maxhp, hp + pass[P_REGEN] * 0.6f * dt);

        // 刷怪
        spawnT -= dt;
        if (spawnT <= 0) {
            spawnT = max(0.22f, 1.2f - time / 110.0f);
            int cap = min(140, 20 + (int)(time / 7));
            if ((int)enemies.size() < cap) {
                spawnEnemy();
                if (time > 150 && rand() % 100 < 40) spawnEnemy();
                if (time > 300 && rand() % 100 < 50) spawnEnemy();
            }
        }
        // Boss
        const float bossT[3] = { 180, 390, 570 };
        for (int i = 0; i < 3; i++)
            if (time > bossT[i] && !bossDone[i]) { bossDone[i] = true; spawnBoss(); }
        // 胜利
        if (time >= 600) { st = ST_WIN; return true; }

        // 敌人行为
        for (auto& e : enemies) {
            if (e.dead) continue;
            e.bladeCd -= dt; e.shootT -= dt; e.wob += dt * 4;
            e.slowT -= dt;
            float sp = e.spd * (e.slowT > 0 ? 0.6f : 1.0f);
            float dx = pp.x - e.p.x, dy = pp.y - e.p.y;
            float d = sqrtf(dx * dx + dy * dy); if (d < 1e-4f) d = 1e-4f;

            if (e.type == E_SPITTER) {
                float want = 12;
                float dir = d > want + 2 ? 1.f : (d < want - 2 ? -1.f : 0.f);
                e.p.x += dx / d * sp * dir * dt;
                e.p.y += dy / d * sp * dir * dt;
                if (e.shootT <= 0 && d < 26) {
                    e.shootT = rndf(1.8f, 2.8f);
                    EBullet b; b.p = e.p; b.v = { dx / d * 9, dy / d * 9 }; b.dmg = e.dmg;
                    ebullets.push_back(b);
                }
            } else if (e.type == E_BOSS) {
                e.p.x += dx / d * sp * dt;
                e.p.y += dy / d * sp * dt;
                if (e.shootT <= 0) {
                    e.shootT = 3.0f;
                    for (int k = 0; k < 8; k++) {
                        float a = k * 0.785398f + time * 0.5f;
                        EBullet b; b.p = e.p; b.v = { cosf(a) * 7.5f, sinf(a) * 7.5f }; b.dmg = 10;
                        ebullets.push_back(b);
                    }
                }
            } else {
                e.p.x += dx / d * sp * dt + cosf(e.wob) * 0.35f * dt;
                e.p.y += dy / d * sp * dt + sinf(e.wob) * 0.35f * dt;
            }

            // 接触伤害
            float rs = e.r + pr;
            float ddx = e.p.x - pp.x, ddy = e.p.y - pp.y;
            if (ddx * ddx + ddy * ddy < rs * rs && iframes <= 0) {
                iframes = 0.7f;
                hp -= max(1.0f, e.dmg - pass[P_ARMOR]);
                shake = max(shake, 0.6f);
                burst(pp, C_RED, 5, 10);
                if (hp <= 0) { hp = 0; st = ST_OVER; return true; }
            }
        }

        updateWeapons(dt);

        // 玩家子弹
        for (auto& b : bullets) {
            b.p.x += b.v.x * dt; b.p.y += b.v.y * dt; b.life -= dt;
            if (b.life <= 0) continue;
            for (auto& e : enemies) {
                if (e.dead) continue;
                bool already = false;
                for (int id : b.hit) if (id == e.id) { already = true; break; }
                if (already) continue;
                float dx = e.p.x - b.p.x, dy = e.p.y - b.p.y, rr = e.r + 0.45f;
                if (dx * dx + dy * dy < rr * rr) {
                    b.hit.push_back(e.id);
                    hurtEnemy(e, b.dmg, dx, dy, 100);
                    b.pierce--;
                    if (b.pierce <= 0) { b.life = 0; break; }
                }
            }
        }
        // 敌方子弹
        for (auto& b : ebullets) {
            b.p.x += b.v.x * dt; b.p.y += b.v.y * dt; b.life -= dt;
            if (b.life <= 0) continue;
            float dx = pp.x - b.p.x, dy = pp.y - b.p.y, rr = pr + 0.45f;
            if (dx * dx + dy * dy < rr * rr && iframes <= 0) {
                b.life = 0; iframes = 0.7f;
                hp -= max(1.0f, b.dmg - pass[P_ARMOR]);
                shake = max(shake, 0.5f); burst(pp, C_RED, 5, 10);
                if (hp <= 0) { hp = 0; st = ST_OVER; return true; }
            }
        }
        // 冲击波
        for (auto& n : novas) {
            n.r += 26 * dt;
            for (auto& e : enemies) {
                if (e.dead) continue;
                bool hit = false;
                for (int id : n.hit) if (id == e.id) { hit = true; break; }
                if (hit) continue;
                float dx = e.p.x - n.p.x, dy = e.p.y - n.p.y;
                float rr = n.r + e.r;
                if (dx * dx + dy * dy < rr * rr) { n.hit.push_back(e.id); hurtEnemy(e, n.dmg, dx, dy, 340); }
            }
        }

        // 清理死亡敌人
        for (size_t i = 0; i < enemies.size();) {
            if (enemies[i].dead) {
                kills++;
                burst(enemies[i].p, enemies[i].type == E_BOSS ? C_RED : C_GREEN, enemies[i].type == E_BOSS ? 24 : 6, 16);
                if (enemies[i].type == E_BOSS) shake = 1.4f;
                int n = enemies[i].type == E_BOSS ? 12 : 1;
                for (int k = 0; k < n; k++) {
                    Gem g; g.p = { enemies[i].p.x + rndf(-1, 1), enemies[i].p.y + rndf(-1, 1) };
                    g.val = enemies[i].xp / (float)n;
                    gems.push_back(g);
                }
                enemies.erase(enemies.begin() + i);
            } else ++i;
        }
        // 移除过期子弹
        bullets.erase(remove_if(bullets.begin(), bullets.end(), [](const Bullet& b) { return b.life <= 0; }), bullets.end());
        ebullets.erase(remove_if(ebullets.begin(), ebullets.end(), [](const EBullet& b) { return b.life <= 0; }), ebullets.end());
        novas.erase(remove_if(novas.begin(), novas.end(), [](const Nova& n) { return n.r >= n.maxR; }), novas.end());
        for (auto& b : bolts) b.t -= dt;
        bolts.erase(remove_if(bolts.begin(), bolts.end(), [](const Bolt& b) { return b.t <= 0; }), bolts.end());

        // 经验宝石
        float mr = magnet();
        for (size_t i = 0; i < gems.size();) {
            Gem& g = gems[i];
            float dx = pp.x - g.p.x, dy = pp.y - g.p.y;
            float d = sqrtf(dx * dx + dy * dy);
            if (d < mr && d > 0.001f) { g.vx += dx / d * 40 * dt; g.vy += dy / d * 40 * dt; }
            else { g.vx *= 0.9f; g.vy *= 0.9f; }
            g.p.x += g.vx * dt; g.p.y += g.vy * dt;
            if (d < pr + 0.6f) {
                xp += g.val;
                gems.erase(gems.begin() + i);
                if (xp >= xpNext) {
                    xp -= xpNext; level++;
                    xpNext = 5 + level * 2.6f + level * level * 0.15f;
                    buildChoices();
                    return true;
                }
            } else ++i;
        }
        if (gems.size() > 260) gems.erase(gems.begin(), gems.begin() + (gems.size() - 260));

        // 粒子
        for (size_t i = 0; i < parts.size();) {
            Particle& q = parts[i];
            q.t -= dt;
            if (q.t <= 0) { parts.erase(parts.begin() + i); continue; }
            q.p.x += q.vx * dt; q.p.y += q.vy * dt; q.vx *= 0.94f; q.vy *= 0.94f;
            ++i;
        }
        shake *= powf(0.001f, dt);
        camX = pp.x - playW() / 2.0f;
        camY = pp.y - playH() / 2.0f;
        return false;
    }

    // ---------------- 渲染 ----------------
    int sxOf(float x) const { return (int)lroundf(x - camX); }
    int syOf(float y) const { return (int)lroundf(y - camY) + PLAY_TOP; }

    void drawFloor() {
        int x0 = (int)floorf(camX), y0 = (int)floorf(camY);
        for (int sy = PLAY_TOP; sy < PLAY_TOP + playH(); sy++) {
            for (int sx = 0; sx < playW(); sx++) {
                int wx = x0 + sx, wy = y0 + sy - PLAY_TOP;
                if (((wx % 8) == 0) && ((wy % 8) == 0)) put(sx, sy, L'.', C_DIM);
            }
        }
    }

    void drawEntities() {
        // 宝石
        for (auto& g : gems) {
            int x = sxOf(g.p.x), y = syOf(g.p.y);
            if (x < 0 || y < PLAY_TOP || x >= playW() || y >= PLAY_TOP + playH()) continue;
            put(x, y, L'*', C_TEAL);
        }
        // 敌人子弹
        for (auto& b : ebullets) {
            int x = sxOf(b.p.x), y = syOf(b.p.y);
            if (x < 0 || y < PLAY_TOP || x >= playW() || y >= PLAY_TOP + playH()) continue;
            put(x, y, L'*', C_PURPLE);
        }
        // 玩家子弹
        for (auto& b : bullets) {
            int x = sxOf(b.p.x), y = syOf(b.p.y);
            if (x < 0 || y < PLAY_TOP || x >= playW() || y >= PLAY_TOP + playH()) continue;
            put(x, y, L'o', C_ORANGE);
        }
        // 敌人
        for (auto& e : enemies) {
            int x = sxOf(e.p.x), y = syOf(e.p.y);
            if (x < 0 || y < PLAY_TOP || x >= playW() || y >= PLAY_TOP + playH()) continue;
            wchar_t ch = L's'; int col = C_GREEN;
            switch (e.type) {
                case E_SLIME: ch = L's'; col = C_GREEN; break;
                case E_BAT: ch = L'v'; col = C_MAGENTA; break;
                case E_BRUTE: ch = L'G'; col = C_ORANGE; break;
                case E_SPITTER: ch = L'p'; col = C_PURPLE; break;
                case E_BOSS: ch = L'X'; col = C_RED; break;
            }
            put(x, y, ch, e.slowT > 0 ? C_CYAN : col);
            // Boss 尺寸感：四角点缀
            if (e.type == E_BOSS) {
                put(x - 1, y, L'[', C_RED); put(x + 1, y, L']', C_RED);
            }
        }
        // 刃环
        for (auto& w : weapons) {
            if (w.type != W_BLADE) continue;
            int n = wCount(W_BLADE, w.level);
            float R = 4.6f + 0.3f * w.level;
            for (int i = 0; i < n; i++) {
                float a = w.angle + i * 6.2831853f / n;
                int x = sxOf(pp.x + cosf(a) * R), y = syOf(pp.y + sinf(a) * R);
                if (x >= 0 && y >= PLAY_TOP && x < playW() && y < PLAY_TOP + playH()) put(x, y, L'+', C_CYAN);
            }
        }
        // 冰霜光环
        for (auto& w : weapons) {
            if (w.type != W_FROST) continue;
            float R = 7 + 0.9f * w.level;
            int steps = (int)(R * 6.283f);
            for (int i = 0; i < steps; i += 2) {
                float a = i / (float)steps * 6.283f;
                int x = sxOf(pp.x + cosf(a) * R), y = syOf(pp.y + sinf(a) * R);
                if (x >= 0 && y >= PLAY_TOP && x < playW() && y < PLAY_TOP + playH()) put(x, y, L'~', C_CYAN);
            }
        }
        // 冲击波
        for (auto& n : novas) {
            int steps = (int)(n.r * 6.283f);
            for (int i = 0; i < steps; i++) {
                float a = i / (float)steps * 6.283f;
                int x = sxOf(n.p.x + cosf(a) * n.r), y = syOf(n.p.y + sinf(a) * n.r);
                if (x >= 0 && y >= PLAY_TOP && x < playW() && y < PLAY_TOP + playH()) put(x, y, L'~', C_PURPLE);
            }
        }
        // 闪电
        for (auto& b : bolts) {
            int x = sxOf(b.p.x), ty = syOf(b.p.y);
            for (int y = PLAY_TOP; y <= ty; y++) {
                if (x + rndi(-1, 1) >= 0 && x < playW()) put(x + rndi(-1, 1), y, L'|', C_YELLOW);
            }
            put(x, ty, L'#', C_YELLOW);
        }
        // 粒子
        for (auto& q : parts) {
            int x = sxOf(q.p.x), y = syOf(q.p.y);
            if (x >= 0 && y >= PLAY_TOP && x < playW() && y < PLAY_TOP + playH()) put(x, y, q.ch, q.col);
        }
        // 玩家
        {
            bool blink = iframes > 0 && ((int)(iframes * 20) % 2 == 0);
            int x = sxOf(pp.x), y = syOf(pp.y);
            put(x, y, L'█', blink ? C_WHITE : C_CYAN);
        }
    }

    void drawHUD() {
        // 第一行
        wchar_t b[256];
        swprintf(b, 256, L"  深空吞噬者    %d:%02d / 10:00    击杀 %d    场上 %d    Lv.%d",
                 (int)(time / 60), (int)fmodf(time, 60), kills, (int)enemies.size(), level);
        textAt(0, 0, b, C_WHITE);

        // 生命条
        int barLen = 26;
        int fill = (int)(barLen * (hp / maxhp));
        wstring hpBar = L"  HP [";
        for (int i = 0; i < barLen; i++) hpBar += (i < fill ? L'#' : L'.');
        hpBar += L"] ";
        swprintf(b, 256, L"%d/%d", (int)ceilf(hp), (int)maxhp);
        hpBar += b;
        textAt(0, 1, hpBar, C_RED);
        // 冲刺状态
        swprintf(b, 256, L"    冲刺: %ls", dashCd <= 0 ? L"就绪" : L"充能");
        textAt(46, 1, b, dashCd <= 0 ? C_CYAN : C_GRAY);
        if (dashCd > 0) {
            swprintf(b, 256, L" %.1fs", dashCd);
            textAt(58, 1, b, C_GRAY);
        }

        // 经验条
        int xf = (int)(barLen * (xp / xpNext));
        wstring xpBar = L"  XP [";
        for (int i = 0; i < barLen; i++) xpBar += (i < xf ? L'=' : L'.');
        swprintf(b, 256, L"] %d/%d", (int)xp, (int)xpNext);
        xpBar += b;
        textAt(0, 2, xpBar, C_TEAL);

        // 装备栏
        wstring eq = L"  武器 ";
        for (auto& w : weapons) { eq += wShort(w.type); eq += (wchar_t)(L'0' + w.level); eq += L' '; }
        eq += L"  被动 ";
        for (int i = 0; i < P_COUNT; i++) if (pass[i] > 0) { eq += pShort(i); eq += (wchar_t)(L'0' + pass[i]); eq += L' '; }
        textAt(0, 3, eq, C_GRAY);

        // 底部提示
        textAt(0, SH - 2, L"  WASD 移动   空格 冲刺   P 暂停   ESC 退出", C_DIM);
    }

    void drawMenu() {
        // 星空
        DWORD tick = GetTickCount();
        for (int i = 0; i < 150; i++) {
            int x = (i * 37 + (i * i) % 97) % (SW - 1);
            int y = (i * 53 + (i * i) % 61) % (SH - 1);
            int ph = (int)((tick / 240 + i) % 7);
            if (ph == 0) put(x, y, L'*', C_TEAL);
            else if (ph <= 2) put(x, y, L'.', C_DIM);
        }

        const int bw = 66;
        int x0 = (SW - 1 - bw) / 2;
        int y0 = SH / 2 - 10;

        auto hline = [&](int yy, wchar_t edge, wchar_t fill, int col) {
            put(x0, yy, edge, col); put(x0 + bw - 1, yy, edge, col);
            for (int i = 1; i < bw - 1; i++) put(x0 + i, yy, fill, col);
        };
        auto vline = [&](int yy, int col) { put(x0, yy, L'|', col); put(x0 + bw - 1, yy, L'|', col); };
        auto center = [&](int yy, const wstring& t, int col) {
            textAt(x0 + (bw - twidth(t)) / 2, yy, t, col);
        };

        hline(y0, L'+', L'=', C_CYAN);
        for (int yy = y0 + 1; yy < y0 + 12; yy++) vline(yy, C_CYAN);
        hline(y0 + 12, L'+', L'=', C_CYAN);
        // 清空框内，避免星星穿透
        for (int yy = y0 + 1; yy < y0 + 12; yy++)
            for (int xx = x0 + 1; xx < x0 + bw - 1; xx++) put(xx, yy, L' ', C_BG);

        center(y0 + 2, L"深  空  吞  噬  者", C_WHITE);
        center(y0 + 4, L"V O I D     D E V O U R E R", C_TEAL);
        center(y0 + 5, L"C++ 控制台版", C_GRAY);

        // 中分隔线
        put(x0, y0 + 7, L'+', C_DIM); put(x0 + bw - 1, y0 + 7, L'+', C_DIM);
        for (int i = 1; i < bw - 1; i++) put(x0 + i, y0 + 7, L'-', C_DIM);

        center(y0 + 9, L"WASD / 方向键 移动      空格 相位冲刺（短暂无敌）", C_TEAL);
        center(y0 + 10, L"武器自动攻击 · 捡经验升级 · 三选一构筑流派", C_TEAL);
        center(y0 + 11, L"目标：活过 10 分钟，3:00 / 6:30 / 9:30 各一个 Boss", C_TEAL);

        if ((GetTickCount() / 480) % 2 == 0)
            center(y0 + 15, L"[ 按 Enter 开始生存 ]", C_YELLOW);
        else
            center(y0 + 15, L"                      ", C_YELLOW);

        center(y0 + 17, L"ESC 退出", C_DIM);
    }

    void drawLevelUp() {
        // 半透明遮罩（控制台不透明，用深色块覆盖可玩区）
        for (int y = PLAY_TOP; y < PLAY_TOP + playH(); y++)
            for (int x = 0; x < playW(); x++) put(x, y, L' ', C_BG);

        wstring title = L"等 级 提 升  ——  选 择 一 项 强 化";
        textAt((SW - 1 - twidth(title)) / 2, PLAY_TOP + 3, title, C_YELLOW);

        int cw = 28, gap = 4;
        int total = cw * 3 + gap * 2;
        int x0 = (SW - 1 - total) / 2;
        int y0 = PLAY_TOP + 6, ch = 13;

        for (int i = 0; i < (int)choices.size(); i++) {
            int x = x0 + i * (cw + gap);
            box(x, y0, cw, ch, C_TEAL);
            Choice& c = choices[i];
            wchar_t b[128];
            if (c.weapon) {
                int lv = c.isNew ? 1 : 1;
                for (auto& w : weapons) if (w.type == c.type) lv = w.level + 1;
                swprintf(b, 128, L"%ls", wName(c.type));
                textAt(x + (cw - twidth(b)) / 2, y0 + 2, b, C_WHITE);
                swprintf(b, 128, L"%ls", wTag(c.type));
                textAt(x + (cw - twidth(b)) / 2, y0 + 3, b, C_CYAN);
                if (c.isNew) {
                    wstring s = L"★ 新武器 ★";
                    textAt(x + (cw - twidth(s)) / 2, y0 + 5, s, C_GREEN);
                    swprintf(b, 128, L"伤害 %d", (int)wDmg(c.type, 1));
                } else {
                    swprintf(b, 128, L"Lv.%d → Lv.%d", lv - 1, lv);
                    wstring s = b;
                    textAt(x + (cw - twidth(s)) / 2, y0 + 5, s, C_GRAY);
                    swprintf(b, 128, L"伤害 %d → %d", (int)wDmg(c.type, lv - 1), (int)wDmg(c.type, lv));
                }
                textAt(x + (cw - twidth(b)) / 2, y0 + 7, b, C_ORANGE);
            } else {
                swprintf(b, 128, L"%ls", pName(c.type));
                textAt(x + (cw - twidth(b)) / 2, y0 + 2, b, C_WHITE);
                int lv = pass[c.type];
                swprintf(b, 128, L"被动 · Lv.%d → %d", lv, lv + 1);
                textAt(x + (cw - twidth(b)) / 2, y0 + 3, b, C_CYAN);
                swprintf(b, 128, L"%ls", pDesc(c.type));
                textAt(x + (cw - twidth(b)) / 2, y0 + 5, b, C_GREEN);
            }
            swprintf(b, 128, L"[ 按 %d 选择 ]", i + 1);
            wstring s = b;
            textAt(x + (cw - twidth(s)) / 2, y0 + ch - 2, s, C_YELLOW);
        }
    }

    void drawOver() {
        for (int y = PLAY_TOP; y < PLAY_TOP + playH(); y++)
            for (int x = 0; x < playW(); x++) put(x, y, L' ', C_BG);
        bool win = (st == ST_WIN);
        wstring t = win ? L"生  存  成  功" : L"你  被  吞  噬  了";
        textAt((SW - 1 - twidth(t)) / 2, PLAY_TOP + 6, t, win ? C_GREEN : C_RED);

        wchar_t b[256];
        swprintf(b, 256, L"存活时间  %d:%02d        击杀  %d        最终等级  Lv.%d",
                 (int)(time / 60), (int)fmodf(time, 60), kills, level);
        wstring s = b;
        textAt((SW - 1 - twidth(s)) / 2, PLAY_TOP + 10, s, C_WHITE);

        wstring s2 = L"最终构筑： ";
        for (auto& w : weapons) { s2 += wName(w.type); swprintf(b, 256, L" Lv.%d   ", w.level); s2 += b; }
        textAt((SW - 1 - twidth(s2)) / 2, PLAY_TOP + 12, s2, C_CYAN);

        wstring s3 = L"[ R ] 再来一局        [ ESC ] 退出";
        textAt((SW - 1 - twidth(s3)) / 2, PLAY_TOP + 16, s3, C_YELLOW);
    }

    void drawPause() {
        wstring t = L"暂  停";
        textAt((SW - 1 - twidth(t)) / 2, SH / 2 - 2, t, C_YELLOW);
        wstring t2 = L"[ P ] 继续      [ ESC ] 退出";
        textAt((SW - 1 - twidth(t2)) / 2, SH / 2, t2, C_GRAY);
    }

    void render() {
        bufClear();
        // 轻微震屏：整体画面偏移（仅可玩区）
        switch (st) {
            case ST_MENU: drawMenu(); break;
            case ST_OVER:
            case ST_WIN:
                drawHUD(); drawEntities(); drawOver(); break;
            case ST_LEVELUP:
                drawHUD(); drawEntities(); drawLevelUp(); break;
            case ST_PAUSE:
                drawHUD(); drawEntities(); drawPause(); break;
            default:
                drawFloor(); drawEntities(); drawHUD(); break;
        }
        flush();
    }
};

// ---------------- 输入 ----------------
struct Input { bool up = false, down = false, left = false, right = false, dash = false; };
static bool down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

static Input readInput() {
    Input in;
    in.up = down('W') || down(VK_UP);
    in.down = down('S') || down(VK_DOWN);
    in.left = down('A') || down(VK_LEFT);
    in.right = down('D') || down(VK_RIGHT);
    in.dash = down(VK_SPACE);
    return in;
}

// ---------------- 自检 ----------------
static void selfTest() {
    srand(7);
    Game g;
    g.reset();
    const float dt = 1.0f / 60.0f;
    float dirT = 0, dx = 0, dy = 0;
    int steps = (int)(640.0f / dt);
    int levelUps = 0;
    for (int i = 0; i < steps; i++) {
        dirT -= dt;
        if (dirT <= 0) { dirT = 0.4f; float a = rndf(0, 6.28f); dx = cosf(a); dy = sinf(a); }
        bool up = dy < -0.3f, dn = dy > 0.3f, lf = dx < -0.3f, rt = dx > 0.3f;
        g.update(dt, up, dn, lf, rt, (i % 90 == 0));
        int guard = 0;
        while (g.st == ST_LEVELUP && guard++ < 40) {
            levelUps++;
            g.applyChoice(rndi(0, (int)g.choices.size() - 1));
        }
        if (g.hp < 40) g.hp = g.maxhp;          // 模拟会躲的玩家，跑满全程
        if (g.st == ST_OVER || g.st == ST_WIN) break;
    }
    wprintf(L"[selftest] state=%d time=%.1fs kills=%d level=%d hp=%.0f enemies=%zu gems=%zu\n",
            (int)g.st, g.time, g.kills, g.level, g.hp, g.enemies.size(), g.gems.size());
    wprintf(L"[selftest] weapons=%zu levelups=%d  passives:", g.weapons.size(), levelUps);
    for (int i = 0; i < P_COUNT; i++) if (g.pass[i]) wprintf(L" p%d=%d", i, g.pass[i]);
    wprintf(L"\n");

    if (g.st == ST_WIN) wprintf(L"[selftest] WIN state reached at 10:00\n");
    else wprintf(L"[selftest] not won, state=%d t=%.1f\n", (int)g.st, g.time);

    g.camX = g.pp.x - g.playW() / 2.0f;
    g.camY = g.pp.y - g.playH() / 2.0f;
    for (int i = 0; i < 5; i++) g.render();
    wprintf(L"[selftest] render ok\n");
}

// ---------------- 画面导出（调试排版） ----------------
static void dumpDemo() {
    Game g; g.reset();
    const float dt = 1.0f / 60.0f;
    float dirT = 0, dx = 0, dy = 0;
    for (int i = 0; i < (int)(95.0f / dt); i++) {
        dirT -= dt;
        if (dirT <= 0) { dirT = 0.5f; float a = rndf(0, 6.28f); dx = cosf(a); dy = sinf(a); }
        g.update(dt, dy < -0.3f, dy > 0.3f, dx < -0.3f, dx > 0.3f, false);
        int guard = 0;
        while (g.st == ST_LEVELUP && guard++ < 30) g.applyChoice(0);
        if (g.hp < 45) g.hp = g.maxhp;
    }
    g.st = ST_PLAY;
    g.camX = g.pp.x - g.playW() / 2.0f;
    g.camY = g.pp.y - g.playH() / 2.0f;
    g.render(); dumpBuf("dump_play.txt");
    g.buildChoices(); g.render(); dumpBuf("dump_levelup.txt");
    g.st = ST_MENU; g.render(); dumpBuf("dump_menu.txt");
    g.st = ST_OVER; g.render(); dumpBuf("dump_over.txt");
    wprintf(L"[dump] %d x %d done\r\n", SW, SH);
}

// ---------------- 主循环 ----------------
int main(int argc, char** argv) {
    bool test = (argc > 1 && string(argv[1]) == "--selftest");
    setupConsole();
    srand((unsigned)GetTickCount());

    if (argc > 1 && string(argv[1]) == "--dump") { dumpDemo(); return 0; }
    if (test) { selfTest(); return 0; }

    Game g;
    g.st = ST_MENU;
    auto last = chrono::steady_clock::now();
    bool quit = false;
    bool prevP = false;

    while (!quit) {
        auto now = chrono::steady_clock::now();
        float dt = chrono::duration<float>(now - last).count();
        last = now;
        if (dt > 0.08f) dt = 0.08f;

        Input in = readInput();

        switch (g.st) {
            case ST_MENU:
                g.camX = -g.playW() / 2.0f; g.camY = -g.playH() / 2.0f;
                if (down(VK_RETURN)) { g.reset(); }
                break;

            case ST_PLAY: {
                g.update(dt, in.up, in.down, in.left, in.right, in.dash);
                bool pNow = down('P');
                if (pNow && !prevP) g.st = ST_PAUSE;
                prevP = pNow;
                break;
            }
            case ST_PAUSE: {
                bool pNow = down('P');
                if (pNow && !prevP) g.st = ST_PLAY;
                prevP = pNow;
                break;
            }
            case ST_LEVELUP: {
                if (_kbhit()) {
                    int ch = _getch();
                    if (ch >= '1' && ch <= '3') {
                        int idx = ch - '1';
                        if (idx < (int)g.choices.size()) g.applyChoice(idx);
                    }
                }
                break;
            }
            case ST_OVER:
            case ST_WIN: {
                if (_kbhit()) {
                    int ch = _getch();
                    if (ch == 'r' || ch == 'R' || ch == 13) g.reset();
                }
                break;
            }
        }

        if (down(VK_ESCAPE)) {
            if (g.st == ST_PLAY) g.st = ST_PAUSE;        // 先暂停
            else if (g.st == ST_LEVELUP) { /* 升级时忽略，先选完 */ }
            else quit = true;                            // 菜单/暂停/结算：退出
        }

        g.render();
        Sleep(26);
    }
    // 恢复光标
    CONSOLE_CURSOR_INFO ci{};
    if (GetConsoleCursorInfo(hOut, &ci)) { ci.bVisible = TRUE; SetConsoleCursorInfo(hOut, &ci); }
    wstring bye = L"\x1b[2J\x1b[H";
    DWORD w; WriteConsoleW(hOut, bye.c_str(), (DWORD)bye.size(), &w, nullptr);
    return 0;
}
