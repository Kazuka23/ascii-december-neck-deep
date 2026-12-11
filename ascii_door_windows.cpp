#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <windows.h>
    #include <mmsystem.h> 
    #pragma comment(lib, "winmm.lib")
#else
    #include <sys/ioctl.h>
    #include <sys/wait.h>
    #include <unistd.h>
#endif

#include "assets.h"

struct V3 { float x, y, z; };
static inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline V3 norm(V3 a) { return a * (1.f / std::sqrt(dot(a, a))); }
static inline float clampf(float x, float a = 0.f, float b = 1.f) { return x < a ? a : (x > b ? b : x); }
static inline float smooth(float x) { x = clampf(x); return x * x * x * (x * (x * 6 - 15) + 10); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

static inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x;
}
static inline float h01(uint32_t a, uint32_t b = 0, uint32_t c = 0) {
    return (hash32(a * 73856093u ^ b * 19349663u ^ (c * 83492791u + 0x9e3779b9u)) & 0xFFFFFF) / 16777216.f;
}

static std::vector<uint8_t> b64dec(const char* s) {
    int T[256];
    for (int i = 0; i < 256; i++) T[i] = -1;
    const char* A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (int i = 0; i < 64; i++) T[(uint8_t)A[i]] = i;
    std::vector<uint8_t> o;
    uint32_t v = 0; int n = 0;
    for (; *s; s++) {
        int d = T[(uint8_t)*s];
        if (d < 0) continue;
        v = v << 6 | d;
        if (++n == 4) { o.push_back(v >> 16); o.push_back(v >> 8); o.push_back(v); v = 0; n = 0; }
    }
    if (n == 3) { v <<= 6; o.push_back(v >> 16); o.push_back(v >> 8); }
    else if (n == 2) { v <<= 12; o.push_back(v >> 16); }
    return o;
}

static std::vector<float> g_tex;        
static std::vector<uint8_t> g_font;     

static void loadAssets() {
    std::vector<uint8_t> d = b64dec(DOOR_B64);
    g_tex.resize(d.size());
    for (size_t i = 0; i < d.size(); i++) g_tex[i] = d[i] / 255.f;
    g_font = b64dec(FONT_B64);
}

static V3 texAt(float u, float v) {
    float x = clampf(u) * (DOOR_W - 1), y = clampf(v) * (DOOR_H - 1);
    int x0 = (int)x, y0 = (int)y, x1 = std::min(x0 + 1, DOOR_W - 1), y1 = std::min(y0 + 1, DOOR_H - 1);
    float fx = x - x0, fy = y - y0;
    auto px = [&](int xx, int yy) { const float* p = &g_tex[(yy * DOOR_W + xx) * 3]; return V3{p[0], p[1], p[2]}; };
    V3 a = px(x0, y0) * (1 - fx) + px(x1, y0) * fx;
    V3 b = px(x0, y1) * (1 - fx) + px(x1, y1) * fx;
    return a * (1 - fy) + b * fy;
}


static const float DW = 1.0f;      
static const float DH = 2.2f;      
static const float INTRO = 2.5f;   
static const float CYCLE = 10.0f;  

struct Scene {
    float t, yaw, theta, glow;
    V3 C, f, r, u;
    float k;      
    float build;  
};

static float doorAngle(float t) {
    if (t < INTRO) return 0.f;
    float tc = std::fmod(t - INTRO, CYCLE);
    float th = 0.f;
    const float kn[3] = {0.5f, 1.0f, 1.7f};                    
    for (float k : kn) if (tc > k) { float d = tc - k; th += 0.05f * std::exp(-16.f * d) * std::sin(46.f * d); }
    float open = smooth((tc - 2.4f) / 2.2f) - smooth((tc - 6.6f) / 2.0f);
    th += open * 0.87f;                                         
    if (tc > 4.6f && tc < 6.6f) th += 0.05f * std::sin((tc - 4.6f) * 3.2f) * open;
    if (tc > 8.6f) { float d = tc - 8.6f; th += 0.09f * std::exp(-10.f * d) * std::fabs(std::sin(16.f * d)); }
    return std::max(th, 0.f);
}

static Scene makeScene(float t) {
    Scene S;
    S.t = t;
    S.yaw = 0.30f * std::sin(6.2831853f * t / 12.f);
    S.theta = doorAngle(t);
    float fl = 0.92f + 0.05f * std::sin(t * 23.f) + 0.03f * std::sin(t * 37.3f);
    S.glow = smooth(S.theta / 0.35f) * fl;
    S.build = clampf(t / (INTRO - 0.3f), 0.f, 1.001f);
    const float R = 5.4f;
    V3 T = {0.f, 1.1f, 0.f};
    S.C = {T.x + R * std::sin(S.yaw), 1.25f, T.z + R * std::cos(S.yaw)};
    S.f = norm(T - S.C);
    S.r = norm(cross(S.f, V3{0, 1, 0}));
    S.u = cross(S.r, S.f);
    S.k = 2.f * 0.353f;
    return S;
}

static V3 interior(const Scene& S, V3 C, V3 dir, float tw) {
    const float Zb = 3.0f, Hc = 3.0f, Xs = 1.6f;
    float tb = 1e9f; int hit = 0;
    float t = (-Zb - C.z) / dir.z;                  if (t > tw && t < tb) { tb = t; hit = 0; }
    if (dir.y < -1e-5f) { t = -C.y / dir.y;          if (t > tw && t < tb) { tb = t; hit = 1; } }
    if (dir.y > 1e-5f)  { t = (Hc - C.y) / dir.y;    if (t > tw && t < tb) { tb = t; hit = 2; } }
    if (dir.x > 1e-5f)  { t = (Xs - C.x) / dir.x;    if (t > tw && t < tb) { tb = t; hit = 3; } }
    if (dir.x < -1e-5f) { t = (-Xs - C.x) / dir.x;   if (t > tw && t < tb) { tb = t; hit = 3; } }
    V3 Q = C + dir * tb;
    float depth = clampf(-Q.z / Zb);
    V3 col;
    if (hit == 0) {
        float band = 0.82f + 0.18f * std::sin(Q.x * 8.f + S.t * 0.6f) * std::sin(Q.y * 3.f);
        float c = std::exp(-(Q.x * Q.x * 0.35f + (Q.y - 1.2f) * (Q.y - 1.2f) * 0.25f));
        col = V3{1.0f, 0.90f, 0.66f} * (band * (0.55f + 0.45f * c));
    } else {
        col = V3{1.0f, 0.55f, 0.22f} * (0.25f + 0.75f * depth);
    }
    return col * S.glow;
}

static V3 groundCol(const Scene& S, V3 P) {
    float dist = std::sqrt(P.x * P.x + P.z * P.z);
    float stripe = 0.75f + 0.25f * std::sin(P.z * 14.f);
    V3 c = V3{0.10f, 0.13f, 0.21f} * (std::exp(-dist * 0.10f) * stripe);
    if (S.glow > 0.f) {
        float w = DW * 0.5f + 0.55f * std::max(P.z, 0.f);
        float cone = std::pow(std::max(0.f, 1.f - std::fabs(P.x) / w), 1.5f);
        float sp = S.glow * std::exp(-P.z * 0.42f) * cone;
        c = c + V3{1.0f, 0.68f, 0.33f} * (sp * 0.95f * (0.8f + 0.2f * stripe));
    }
    return c;
}

static V3 wallCol(const Scene& S, V3 P, V3 dir, float tw) {
    float x = P.x, y = P.y;
    if (std::fabs(x) <= DW * 0.5f && y <= DH) return interior(S, S.C, dir, tw);
    float dx = std::max(std::fabs(x) - DW * 0.5f, 0.f), dy = std::max(y - DH, 0.f);
    float d = std::sqrt(dx * dx + dy * dy);
    V3 c = V3{0.035f, 0.035f, 0.05f};
    float halo = S.glow * std::exp(-d * 7.f);
    c = c + V3{1.0f, 0.66f, 0.31f} * (halo * 0.75f);
    if (d > 0.10f && d < 0.125f) c = V3{0.90f, 0.72f, 0.28f} * (0.55f + 0.45f * S.glow);
    return c;
}

static V3 shade(const Scene& S, float px, float py) {
    V3 dir = norm(S.f + S.r * (px * S.k) + S.u * (py * S.k));
    const V3& C = S.C;
    float st = std::sin(S.theta), ct = std::cos(S.theta);


    V3 Hp = {DW * 0.5f, 0.f, 0.f}, n = {st, 0.f, ct}, d = {-ct, 0.f, st};
    float dn = dot(dir, n);
    if (std::fabs(dn) > 1e-5f) {
        float t = dot(Hp - C, n) / dn;
        if (t > 0.f) {
            V3 P = C + dir * t;
            float s = dot(P - Hp, d), y = P.y;
            if (s >= 0.f && s <= DW && y >= 0.f && y <= DH) {
                if (dn < 0.f) {
                    V3 tex = texAt(1.f - s / DW, 1.f - y / DH);
                    V3 L = norm(V3{-0.35f, 0.45f, 1.f});
                    float lam = clampf(dot(n, L));
                    V3 c = tex * (0.42f + 0.58f * lam);
                    c = c + V3{1.0f, 0.7f, 0.35f} * (S.glow * std::exp(-(DW - s) * 9.f) * 0.30f);
                    return c;
                }
                return V3{0.30f, 0.04f, 0.04f} * (0.5f + 0.5f * clampf(-dot(n, norm(V3{-0.3f, 0.4f, 1.f}))));
            }
        }
    }

    if (dir.y < -1e-5f) {
        float tg = -C.y / dir.y;
        V3 P = C + dir * tg;
        if (P.z >= 0.f) return groundCol(S, P);
    }

    if (dir.z < -1e-5f) {
        float tw = -C.z / dir.z;
        V3 P = C + dir * tw;
        if (P.y >= 0.f) return wallCol(S, P, dir, tw);
    }
    return V3{0.f, 0.f, 0.f};
}


struct Cell { char ch; uint8_t r, g, b; };

static const char* GROUPS[8] = {" ", ".,", "-~'`", "=:+;", "*xvo", "OV%&", "#WX8", "@M$B"};

static void putText(std::vector<Cell>& cells, int cols, int rows, int row, int col, const std::string& s, V3 c) {
    if (row < 0 || row >= rows) return;
    for (size_t i = 0; i < s.size(); i++) {
        int cc = col + (int)i;
        if (cc < 0 || cc >= cols) continue;
        cells[row * cols + cc] = {s[i], (uint8_t)(c.x * 255), (uint8_t)(c.y * 255), (uint8_t)(c.z * 255)};
    }
}

static const int TITLE_END_MS = 4967;    
static const int VIDEO_END_MS = 21600;   
static const int AUDIO_END_MS = 21789;   
static const int LYRIC_OFFSET_MS = 0;    

struct LyricWord { const char* text; int start_ms; int line; };
static const LyricWord LYRICS[] = {

    {"Pain", 4967, 0}, {"is", 5433, 0}, {"never", 5633, 0}, {"permanent", 5967, 0},

    {"but", 7033, 1}, {"tonight", 7533, 1}, {"it's", 8133, 1}, {"killing", 8667, 1}, {"me", 9000, 1},

    {"I", 9667, 2}, {"hope", 10067, 2}, {"you", 10267, 2}, {"get", 10567, 2}, {"your", 10967, 2},
    {"ballroom", 11300, 2}, {"floor", 12100, 2},

    {"Your", 12633, 3}, {"perfect", 13133, 3}, {"house", 13533, 3}, {"with", 13933, 3},
    {"rose", 14333, 3}, {"red", 14733, 3}, {"doors", 15000, 3},

    {"I'm", 16067, 4}, {"the", 16500, 4}, {"last", 16667, 4}, {"thing", 16967, 4},
    {"you'd", 17233, 4}, {"remember", 18100, 4},

    {"It's", 18833, 5}, {"been", 19100, 5}, {"a", 19300, 5}, {"long", 19600, 5},
    {"lonely", 19933, 5}, {"December", 20600, 5},
};
static const int N_LYRICS = (int)(sizeof(LYRICS) / sizeof(LYRICS[0]));

static void putCh(std::vector<Cell>& cells, int cols, int rows, int row, int col, char ch, V3 c) {
    if (row < 0 || row >= rows || col < 0 || col >= cols) return;
    cells[row * cols + col] = {ch, (uint8_t)(clampf(c.x) * 255), (uint8_t)(clampf(c.y) * 255), (uint8_t)(clampf(c.z) * 255)};
}

static void drawTitle(std::vector<Cell>& cells, int cols, int rows, int ms) {
    const char* A = "N E C K   D E E P";
    const char* B = "D E C E M B E R";
    const int R0 = (int)(rows * 0.86f);
    const V3 gold = {0.92f, 0.74f, 0.30f}, rule = {0.62f, 0.50f, 0.22f}, white = {1.f, 1.f, 0.92f};
    int k = 0;
    auto line = [&](int row, const char* s, bool isRule, V3 col) {
        int n = (int)std::strlen(s);
        int x0 = (cols - n) / 2;
        for (int c = x0 - 1; c <= x0 + n; c++) putCh(cells, cols, rows, row, c, ' ', V3{0, 0, 0});  
        for (int i = 0; i < n; i++) {
            if (s[i] == ' ' && !isRule) continue;
            int idx = k++;
            float appear = 250.f + idx * 45.f;
            float vanish = (TITLE_END_MS - 450.f) + h01(idx, 99) * 450.f;
            if (ms < appear || ms >= vanish) continue;
            bool flash = ms < appear + 120.f;
            putCh(cells, cols, rows, row, x0 + i, isRule ? '-' : s[i], flash ? white : col);
        }
    };
    line(R0, A, false, gold);
    line(R0 + 1, A, true, rule);
    line(R0 + 2, B, false, gold);
}


static void drawLyrics(std::vector<Cell>& cells, int cols, int rows, int ms) {
    int cur = -1;
    for (int i = 0; i < N_LYRICS; i++) if (LYRICS[i].start_ms <= ms) cur = LYRICS[i].line;
    if (cur < 0) return;

    std::vector<std::vector<int>> wrapped(1);
    int w = 0, maxw = std::max(8, cols - 2);
    for (int i = 0; i < N_LYRICS; i++) {
        if (LYRICS[i].line != cur) continue;
        int len = (int)std::strlen(LYRICS[i].text);
        int add = wrapped.back().empty() ? len : len + 1;
        if (!wrapped.back().empty() && w + add > maxw) { wrapped.emplace_back(); w = 0; add = len; }
        wrapped.back().push_back(i);
        w += add;
    }
    const int R0 = (int)(rows * 0.86f);
    int top = R0 + 1 - ((int)wrapped.size() - 1);   
    const V3 cream = {1.0f, 0.90f, 0.68f}, white = {1.f, 1.f, 1.f};

    for (size_t r = 0; r < wrapped.size(); r++) {
        int width = 0;
        for (int wi : wrapped[r]) width += (int)std::strlen(LYRICS[wi].text) + 1;
        width -= 1;
        int x = (cols - width) / 2;
        for (int c = x - 1; c <= x + width; c++) putCh(cells, cols, rows, top + (int)r, c, ' ', V3{0, 0, 0});  
        for (int wi : wrapped[r]) {
            const LyricWord& lw = LYRICS[wi];
            int len = (int)std::strlen(lw.text);
            if (ms >= lw.start_ms) {
                float age = clampf((ms - lw.start_ms) / 350.f);     
                V3 c = white * (1.f - age) + cream * age;
                for (int j = 0; j < len; j++) putCh(cells, cols, rows, top + (int)r, x + j, lw.text[j], c);
            }
            x += len + 1;
        }
    }
}

static void renderCells(const Scene& S, int cols, int rows, std::vector<Cell>& cells) {
    cells.assign(cols * rows, Cell{' ', 0, 0, 0});
    const float A = (cols * 9.f) / (rows * 16.f);
    const int SX = 3, SY = 4;
    float t = S.t;

    for (int row = 0; row < rows; row++) {
        for (int col = 0; col < cols; col++) {
            V3 acc = {0, 0, 0};
            for (int j = 0; j < SY; j++)
                for (int i = 0; i < SX; i++) {
                    float px = ((col + (i + 0.5f) / SX) / cols - 0.5f) * A;
                    float py = 0.5f - (row + (j + 0.5f) / SY) / rows;
                    acc = acc + shade(S, px, py);
                }
            acc = acc * (1.f / (SX * SY));

            float mx = std::max(acc.x, std::max(acc.y, acc.z));
            float lum = 0.2126f * acc.x + 0.7152f * acc.y + 0.0722f * acc.z;
            float Lc = clampf(0.6f * mx + 0.4f * lum);

            float thr = 0.7f * (1.f - (float)row / (rows - 1)) + 0.3f * h01(col, row, 7);
            bool shown = thr < S.build;
            bool flash = shown && thr > S.build - 0.05f && S.build < 1.f;

            if (!shown || Lc < 0.06f) continue;

            int g = std::min(7, (int)(std::pow(Lc, 0.85f) * 8.f));
            if (g == 0) continue;
            uint32_t seed = hash32(col * 7919 + row * 104729);
            if (h01(col, row, (uint32_t)(t * 6.f)) < 0.07f) seed = hash32(seed + (uint32_t)(t * 6.f));
            const char* grp = GROUPS[g];
            char ch = grp[seed % std::strlen(grp)];

            V3 gc = {clampf(acc.x * 1.5f), clampf(acc.y * 1.5f), clampf(acc.z * 1.5f)};
            if (flash) { ch = '@'; gc = {1.f, 1.f, 0.9f}; }
            cells[row * cols + col] = {ch, (uint8_t)(gc.x * 255), (uint8_t)(gc.y * 255), (uint8_t)(gc.z * 255)};
        }
    }

    const int NF = std::max(40, cols * rows / 28);
    for (int i = 0; i < NF; i++) {
        float h1 = h01(i, 1), h2 = h01(i, 2), h3 = h01(i, 3), h4 = h01(i, 4);
        float speed = 1.5f + 4.5f * h3;                         
        float yy = std::fmod(h2 * rows + speed * (rows / 64.f) * t, (float)rows);
        float xx = std::fmod(h1 * cols + 1.2f * std::sin(t * 0.8f + h4 * 6.28f) + cols * 4.f, (float)cols);
        int c = (int)xx, r = (int)yy;
        Cell& cell = cells[r * cols + c];
        if (cell.ch != ' ') continue;
        float br = 0.45f + 0.55f * (0.5f + 0.5f * std::sin(t * 3.f + h4 * 20.f));
        char ch = h3 > 0.75f ? '*' : (h3 > 0.35f ? '+' : '.');
        cell = {ch, (uint8_t)(255 * (0.75f + 0.25f * br) * br), (uint8_t)(255 * (0.82f + 0.18f * br) * br), (uint8_t)(255 * br)};
    }

    for (int i = 0; i < 36; i++) {
        int c = (int)(h01(i, 11) * cols), r = (int)(h01(i, 12) * rows * 0.6f);
        Cell& cell = cells[r * cols + c];
        if (cell.ch != ' ') continue;
        float br = 0.25f + 0.35f * (0.5f + 0.5f * std::sin(t * 1.7f + i * 2.3f));
        cell = {'.', (uint8_t)(200 * br), (uint8_t)(215 * br), (uint8_t)(255 * br)};
    }


    int ms = (int)std::lround((double)t * 1000.0) - LYRIC_OFFSET_MS;
    if (ms < TITLE_END_MS) drawTitle(cells, cols, rows, ms);
    else drawLyrics(cells, cols, rows, ms);


    char buf[64];
    std::snprintf(buf, sizeof buf, "t %05.2fs", t);
    putText(cells, cols, rows, 0, cols - (int)std::strlen(buf) - 1, buf, V3{1.0f, 0.75f, 0.27f});
    V3 dim = {0.43f, 0.47f, 0.60f};
    std::snprintf(buf, sizeof buf, "rotation %+07.2f", S.yaw * 57.29578f);
    putText(cells, cols, rows, rows - 3, 1, buf, dim);
    std::snprintf(buf, sizeof buf, "door     %06.2f", S.theta * 57.29578f);
    putText(cells, cols, rows, rows - 2, 1, buf, dim);
}


static volatile std::sig_atomic_t g_stop = 0;
static void onSig(int) { g_stop = 1; }

#if defined(_WIN32)
static bool extractAudioToWav(const char* sourcePath, std::string& wavPath) {
    char tempDir[MAX_PATH]{};
    DWORD n = GetTempPathA(MAX_PATH, tempDir);
    if (n == 0 || n >= MAX_PATH) {
        std::fprintf(stderr, "Tidak dapat menemukan folder TEMP Windows.\n");
        return false;
    }

    wavPath = std::string(tempDir) + "ascii_door_audio_" +
              std::to_string(GetCurrentProcessId()) + ".wav";
    std::string command = "ffmpeg -hide_banner -loglevel error -y -i \"" +
                          std::string(sourcePath) +
                          "\" -map 0:a:0 -vn -ac 2 -ar 44100 -c:a pcm_s16le \"" +
                          wavPath + "\"";

    std::fprintf(stderr, "Menyiapkan soundtrack...\n");
    int result = std::system(command.c_str());
    if (result != 0 || GetFileAttributesA(wavPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        std::fprintf(stderr,
            "Gagal mengekstrak audio. Pastikan FFmpeg tersedia di PATH dan file audio valid.\n");
        DeleteFileA(wavPath.c_str());
        wavPath.clear();
        return false;
    }
    return true;
}

static bool startWindowsAudio(const std::string& wavPath) {

    return PlaySoundA(wavPath.c_str(), nullptr,
                      SND_FILENAME | SND_ASYNC | SND_NODEFAULT) != FALSE;
}
#endif

static void liveTerminal(int cols, int rows, int fps, const char* audioPath) {
    std::signal(SIGINT, onSig);
    std::signal(SIGTERM, onSig);

#if defined(_WIN32)
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD oldConsoleMode = 0;
    bool restoreConsoleMode = false;
    if (hOut != INVALID_HANDLE_VALUE && GetConsoleMode(hOut, &oldConsoleMode)) {
        if (SetConsoleMode(hOut, oldConsoleMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING))
            restoreConsoleMode = true;
    }

    std::string tempWav;
    bool audioStarted = false;
    if (audioPath) {
        if (!extractAudioToWav(audioPath, tempWav)) {
            if (restoreConsoleMode) SetConsoleMode(hOut, oldConsoleMode);
            return;
        }
        audioStarted = startWindowsAudio(tempWav);
        if (!audioStarted) {
            std::fprintf(stderr, "Windows gagal memulai pemutaran audio. Periksa perangkat audio.\n");
            DeleteFileA(tempWav.c_str());
            if (restoreConsoleMode) SetConsoleMode(hOut, oldConsoleMode);
            return;
        }
    }
#else
    if (audioPath) {
        std::fprintf(stderr, "Pemutaran audio otomatis pada build ini hanya diimplementasikan untuk Windows.\n");
        return;
    }
#endif

    std::fputs("\x1b[?1049h\x1b[?25l\x1b[2J", stdout);
    std::vector<Cell> cells;
    std::string out;
    const auto t0 = std::chrono::steady_clock::now();
    auto next = t0;
    const double durationSeconds = audioPath ? (AUDIO_END_MS / 1000.0) : 0.0;

    while (!g_stop) {
        const auto now = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double>(now - t0).count();
        if (durationSeconds > 0.0 && elapsed >= durationSeconds) break;

        const float t = static_cast<float>(elapsed);
        Scene S = makeScene(t);
        renderCells(S, cols, rows, cells);
        out = "\x1b[H\x1b[48;2;3;6;15m";
        int lr = -1, lg = -1, lb = -1;
        for (int r = 0; r < rows; r++) {
            for (int c = 0; c < cols; c++) {
                const Cell& cl = cells[r * cols + c];
                if (cl.ch == ' ') { out += ' '; continue; }
                if (cl.r != lr || cl.g != lg || cl.b != lb) {
                    char b[32];
                    std::snprintf(b, sizeof b, "\x1b[38;2;%d;%d;%dm", cl.r, cl.g, cl.b);
                    out += b; lr = cl.r; lg = cl.g; lb = cl.b;
                }
                out += cl.ch;
            }
            if (r + 1 < rows) out += "\x1b[K\n";
        }
        std::fwrite(out.data(), 1, out.size(), stdout);
        std::fflush(stdout);

        next += std::chrono::microseconds(1000000 / fps);
        std::this_thread::sleep_until(next);
    }

#if defined(_WIN32)
    if (audioStarted) PlaySoundA(nullptr, nullptr, 0); 
#endif
    std::fputs("\x1b[0m\x1b[?25h\x1b[?1049l", stdout);
#if defined(_WIN32)
    if (!tempWav.empty()) DeleteFileA(tempWav.c_str());
    if (restoreConsoleMode) SetConsoleMode(hOut, oldConsoleMode);
#endif
}

static int detectTerminalRows() {
#if defined(_WIN32)
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (hOut != INVALID_HANDLE_VALUE && GetConsoleScreenBufferInfo(hOut, &info)) {
        const int visibleRows = info.srWindow.Bottom - info.srWindow.Top + 1;
        if (visibleRows > 8) return visibleRows - 1;
    }
#else
    struct winsize ws{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 8)
        return ws.ws_row - 1;
#endif
    return 40;
}

static bool fileExists(const char* path) {
#if defined(_WIN32)
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
#else
    return access(path, F_OK) == 0;
#endif
}

int main(int argc, char** argv) {
    const char* audio = nullptr;
    bool silent = false;
    int fps = 30, cols = 0, rows = 0;

    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        const bool has = i + 1 < argc;
        if (a == "--audio" && has) audio = argv[++i];
        else if (a == "--silent") silent = true;
        else if (a == "--fps" && has) fps = std::max(1, std::atoi(argv[++i]));
        else if (a == "--cols" && has) cols = std::max(8, std::atoi(argv[++i]));
        else if (a == "--rows" && has) rows = std::max(8, std::atoi(argv[++i]));
        else if (a == "--video") {
            std::fprintf(stderr,
                "Mode video sengaja tidak tersedia. Program ini berjalan langsung di terminal.\n");
            return 2;
        }
        else {
            std::fprintf(stderr,
                "Opsi tidak dikenal atau argumen kurang: %s\n\n"
                "Penggunaan:\n"
                "  ascii_door.exe                         (otomatis memakai door_lirik.mp4 jika ada)\n"
                "  ascii_door.exe --audio \"door_lirik.mp4\"\n"
                "  ascii_door.exe --silent                (tanpa soundtrack)\n",
                a.c_str());
            return 2;
        }
    }

    if (silent) audio = nullptr;
    else if (!audio && fileExists("door_lirik.mp4")) audio = "door_lirik.mp4";

    loadAssets();

    if (!rows) rows = std::min(detectTerminalRows(), 64);
    if (!cols) cols = rows; 

    if (audio) {
        std::fprintf(stderr, "Mode terminal aktif. Soundtrack: %s\n", audio);
        std::fprintf(stderr, "Lirik dan animasi berjalan mengikuti timer soundtrack.\n");
    } else {
        std::fprintf(stderr, "Mode terminal aktif tanpa soundtrack. Tekan Ctrl+C untuk keluar.\n");
    }

    liveTerminal(cols, rows, fps, audio);
    return 0;
}
