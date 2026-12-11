/* BLOQUES PS1 - motor voxel en punto fijo para PSn00bSDK */
#include <stdint.h>
#include <stddef.h>
#include <psxgpu.h>
#include <psxgte.h>
#include <psxapi.h>
#include <psxpad.h>
#include <inline_c.h>

#define WX 32
#define WY 16
#define WZ 32
#define SEA 4
#define B 256
#define OTN 1024
#define PBUF 196608
enum { AIR, GRASS, DIRT, STONE, SAND, WOOD, LEAVES, PLANKS, BRICK, WATER, FLOWER };

typedef struct { DISPENV disp; DRAWENV draw; uint32_t ot[2][OTN]; uint8_t p[PBUF]; } Frame;
static Frame fr[2];
static int db;
static uint8_t *np;
static uint32_t *ot;

typedef struct { int x, y, z, vy, yaw, pitch, sel, ground, walk, tx, ty, tz, px, py, pz, hit; uint16_t old; } Player;
typedef struct { int x, y, z, dir, t, sheep; } Animal;
typedef struct { int x, y, z, vx, vy, vz, life, c; } Part;

static uint8_t world[WX][WY][WZ];
static Player pl[2];
static Animal an[6];
static Part pt[32];
static uint8_t padbuf[2][34];
static uint32_t seed = 12345, ticks;
static int light = 128, state, nplayers = 1, cursor, fly;
static int camx, camy, camz, csy, ccy, csp, ccp;

static int rnd(int n) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 16) % (unsigned)n); }
static int get(int x, int y, int z) {
    if (y < 0) return STONE;
    if (x < 0 || z < 0 || x >= WX || z >= WZ) return y <= SEA ? STONE : AIR;
    if (y >= WY) return AIR;
    return world[x][y][z];
}
static int solid(int b) { return b != AIR && b != WATER && b != FLOWER; }

/* ---------- texturas y fuente ---------- */
static uint16_t tpg, tpw;
#define RGB(r,g,b) ((uint16_t)(((r)>>3) | (((g)>>3)<<5) | (((b)>>3)<<10)))

static const uint8_t font[37][5] = {
 {62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},{24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},{54,73,73,73,54},{6,73,73,41,30},
 {126,17,17,17,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},{127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},{0,65,127,65,0},{32,64,65,63,1},
 {127,8,20,34,65},{127,64,64,64,64},{127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},{70,73,73,73,49},{1,1,127,1,1},
 {63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},{7,8,112,8,7},{97,81,73,69,67},{8,8,8,8,8}};

static void textures(void) {
    static uint16_t px[16 * 16];
    static const uint8_t base[11][3] = {{80,170,55},{135,95,60},{135,95,60},{128,128,132},{220,205,140},{110,80,45},{45,120,40},{180,140,85},{165,70,55},{45,105,210},{0,0,0}};
    RECT r;
    for (int t = 0; t < 11; t++) {
        for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
            int n = rnd(36) - 18, R = base[t][0], G = base[t][1], Bl = base[t][2];
            if (t == 1 && y < 3 + ((x * 7) % 3)) { R = 80; G = 170; Bl = 55; }
            if (t == 3 && ((x / 4 + y / 3) & 1)) n -= 14;
            if (t == 5 && (x % 4) == 0) n -= 30;
            if (t == 6 && rnd(5) == 0) n -= 30;
            if (t == 7 && (y % 4 == 3 || (x == ((y / 4) * 5) % 16))) n -= 40;
            if (t == 8 && (y % 4 == 3 || x == ((y / 4) & 1) * 4 + 3 || x == ((y / 4) & 1) * 4 + 11)) { R = G = Bl = 190; }
            if (t == 9 && ((x + y * 3) % 11) < 2) n += 30;
            R += n; G += n; Bl += n;
            R = R < 8 ? 8 : R > 255 ? 255 : R; G = G < 8 ? 8 : G > 255 ? 255 : G; Bl = Bl < 8 ? 8 : Bl > 255 ? 255 : Bl;
            uint16_t c = RGB(R, G, Bl);
            if (t == 9) c |= 0x8000;
            if (t == 10) {
                int dx = x - 8, dy = y - 5, d = dx * dx + dy * dy;
                c = d <= 2 ? RGB(255,220,40) : d <= 14 ? RGB(230,50,60) : ((x == 8 && y > 7) || (y == 12 && x > 5 && x < 11)) ? RGB(40,140,40) : 0;
            }
            px[y * 16 + x] = c;
        }
        setRECT(&r, 320 + t * 16, 0, 16, 16);
        LoadImage(&r, (uint32_t *)px); DrawSync(0);
    }
    for (int g = 0; g < 37; g++) {
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++)
            px[y * 8 + x] = (x < 5 && ((font[g][x] >> y) & 1)) ? 0x7fff : 0;
        setRECT(&r, 320 + (g % 32) * 8, 32 + (g / 32) * 8, 8, 8);
        LoadImage(&r, (uint32_t *)px); DrawSync(0);
    }
    tpg = getTPage(2, 0, 320, 0); tpw = tpg;
}

/* ---------- primitivas 2D ---------- */
static void *alloc(int n) {
    if (np + n > fr[db].p + PBUF) return NULL;
    void *p = np; np += n; return p;
}
static void rect(int z, int x, int y, int w, int h, int r, int g, int b, int semi) {
    TILE *t = alloc(sizeof(TILE)); if (!t) return;
    setTile(t); setXY0(t, x, y); setWH(t, w, h); setRGB0(t, r, g, b); setSemiTrans(t, semi);
    addPrim(ot + z, t);
}
static void glyphs(const char *s, int x, int y, int sc, int r, int g, int b) {
    for (; *s; s++, x += 6 * sc) {
        int i = *s >= '0' && *s <= '9' ? *s - '0' : *s >= 'A' && *s <= 'Z' ? *s - 'A' + 10 : *s == '-' ? 36 : -1;
        if (i < 0) continue;
        POLY_FT4 *p = alloc(sizeof(POLY_FT4)); if (!p) return;
        int u = (i % 32) * 8, v = 32 + (i / 32) * 8;
        setPolyFT4(p); setXYWH(p, x, y, 8 * sc, 8 * sc); setUVWH(p, u, v, 7, 7);
        p->tpage = tpg; p->clut = 0; setRGB0(p, r, g, b);
        addPrim(ot, p);
    }
}
static void text(const char *s, int cy, int y, int sc, int r, int g, int b) {
    int n = 0; while (s[n]) n++;
    int x = cy - n * 3 * sc;
    glyphs(s, x, y, sc, r, g, b);          /* al frente */
    glyphs(s, x + sc, y + sc, sc, 8, 8, 8); /* sombra */
}
static void panel(int x, int y, int w, int h) {
    rect(1, x, y, w, 2, 200, 200, 210, 0); rect(1, x, y + h - 2, w, 2, 60, 60, 70, 0);
    rect(1, x, y, 2, h, 200, 200, 210, 0); rect(1, x + w - 2, y, 2, h, 60, 60, 70, 0);
    rect(1, x, y, w, h, 20, 20, 40, 1);
    DR_TPAGE *d = alloc(sizeof(DR_TPAGE)); if (!d) return;
    setDrawTPage(d, 0, 1, getTPage(0, 0, 0, 0)); addPrim(ot + 1, d);
}

/* ---------- 3D ---------- */
typedef struct { int x, y, z; } V3;
static int project(V3 w, int32_t *sxy, int *sz) {
    SVECTOR v = { w.x - camx, camy - w.y, w.z - camz, 0 };
    int32_t z;
    __asm__ volatile("" : : "r"(&v) : "memory"); gte_ldv0(&v); gte_rtps(); gte_stsxy(sxy); gte_stsz(&z);
    *sz = z; return z > 90;
}
static void camera(int x, int y, int z, int yaw, int pitch) {
    camx = x; camy = y; camz = z;
    csy = isin(yaw); ccy = icos(yaw); csp = isin(pitch); ccp = icos(pitch);
    MATRIX m = {{{ ccy, 0, -csy }, { -(csp * csy >> 12), ccp, -(csp * ccy >> 12) }, { ccp * csy >> 12, csp, ccp * ccy >> 12 }}, { 0, 0, 0 }};
    __asm__ volatile("" : : "r"(&m) : "memory"); gte_SetRotMatrix(&m); gte_SetTransMatrix(&m);
}
static int otz_of(int z) { z = (z >> 2) + 8; return z >= OTN - 2 ? OTN - 3 : z; }
static int offscreen(const int16_t *a, int n) {
    int l = 1, r = 1, u = 1, d = 1;
    for (int i = 0; i < n; i++) {
        int x = a[i * 2], y = a[i * 2 + 1];
        l &= x < 0; r &= x > 320; u &= y < 0; d &= y > 240;
    }
    return l | r | u | d;
}
/* cara: origen o, ejes a (u) y b (v), subdividida n x n */
static void face(V3 o, V3 a, V3 b, int tile, int shade, int n, int semi) {
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) {
        int32_t s[4]; int z[4], ok = 1;
        for (int k = 0; k < 4; k++) {
            int u = i + (k & 1), v = j + (k >> 1);
            V3 p = { o.x + (a.x * u + b.x * v) / n, o.y + (a.y * u + b.y * v) / n, o.z + (a.z * u + b.z * v) / n };
            ok &= project(p, &s[k], &z[k]);
        }
        if (!ok || offscreen((int16_t *)s, 4)) continue;
        POLY_FT4 *q = alloc(sizeof(POLY_FT4)); if (!q) return;
        setPolyFT4(q);
        *(int32_t *)&q->x0 = s[0]; *(int32_t *)&q->x1 = s[1]; *(int32_t *)&q->x2 = s[2]; *(int32_t *)&q->x3 = s[3];
        int u0 = tile * 16 + i * 16 / n, u1 = tile * 16 + (i + 1) * 16 / n - 1, v0 = j * 16 / n, v1 = (j + 1) * 16 / n - 1;
        setUV4(q, u0, v0, u1, v0, u0, v1, u1, v1);
        q->tpage = semi ? tpw : tpg; q->clut = 0;
        int c = shade * light >> 7;
        setRGB0(q, c, c, light < 90 ? c + 12 : c); setSemiTrans(q, semi);
        addPrim(ot + otz_of((z[0] + z[1] + z[2] + z[3]) >> 2), q);
    }
}
static void block(int x, int y, int z, int id) {
    static const uint8_t top[11] = {0,0,2,3,4,5,6,7,8,9,10}, side[11] = {0,1,2,3,4,5,6,7,8,9,10};
    int X = x * B, Y = y * B, Z = z * B;
    int dx = X + 128 - camx, dy = camy - Y - 128, dz = Z + 128 - camz;
    int z1 = (dx * csy + dz * ccy) >> 12, vx = (dx * ccy - dz * csy) >> 12;
    int vz = (dy * csp + z1 * ccp) >> 12;
    if (vz < -220 || (vx < 0 ? -vx : vx) > vz + 450) return;
    int d = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) + (dz < 0 ? -dz : dz);
    int n = d < 500 ? 4 : d < 1000 ? 2 : 1;
    if (id == FLOWER) {
        face((V3){X + 64, Y + 150, Z + 64}, (V3){128, 0, 128}, (V3){0, -150, 0}, 10, 128, 1, 0);
        face((V3){X + 192, Y + 150, Z + 64}, (V3){-128, 0, 128}, (V3){0, -150, 0}, 10, 128, 1, 0);
        return;
    }
    int w = id == WATER, t = top[id], s = side[id];
#define OPEN(X1,Y1,Z1) ({ int q_ = get(X1,Y1,Z1); w ? q_ == AIR : !solid(q_); })
    int H = w ? B - 40 : B;
    if (camy > Y + H && OPEN(x, y + 1, z)) face((V3){X, Y + H, Z + B}, (V3){B,0,0}, (V3){0,0,-B}, t, 128, n, w);
    if (w) return;
    if (camy < Y && OPEN(x, y - 1, z)) face((V3){X, Y, Z}, (V3){B,0,0}, (V3){0,0,B}, id == GRASS ? 2 : t, 60, n, 0);
    if (camz < Z && OPEN(x, y, z - 1)) face((V3){X, Y + B, Z}, (V3){B,0,0}, (V3){0,-B,0}, s, 104, n, 0);
    if (camz > Z + B && OPEN(x, y, z + 1)) face((V3){X + B, Y + B, Z + B}, (V3){-B,0,0}, (V3){0,-B,0}, s, 104, n, 0);
    if (camx < X && OPEN(x - 1, y, z)) face((V3){X, Y + B, Z + B}, (V3){0,0,-B}, (V3){0,-B,0}, s, 82, n, 0);
    if (camx > X + B && OPEN(x + 1, y, z)) face((V3){X + B, Y + B, Z}, (V3){0,0,B}, (V3){0,-B,0}, s, 82, n, 0);
}
/* caja de color: centro x,z; base y; semiejes hx,hz; alto h */
static void box(int x, int y, int z, int hx, int h, int hz, int r, int g, int b) {
    static const uint8_t f[5][4] = {{4,5,6,7},{0,1,4,5},{2,3,6,7},{0,2,4,6},{1,3,5,7}};
    static const uint8_t sh[5] = {128,104,104,80,80};
    int vis[5] = { camy > y + h, camz < z - hz, camz > z + hz, camx < x - hx, camx > x + hx };
    int32_t s[8]; int sz[8], ok = 1;
    for (int i = 0; i < 8; i++) {
        V3 p = { x + (i & 1 ? hx : -hx), y + (i & 4 ? h : 0), z + (i & 2 ? hz : -hz) };
        ok &= project(p, &s[i], &sz[i]);
    }
    if (!ok || offscreen((int16_t *)s, 8)) return;
    for (int i = 0; i < 5; i++) {
        if (!vis[i]) continue;
        POLY_F4 *q = alloc(sizeof(POLY_F4)); if (!q) return;
        setPolyF4(q);
        *(int32_t *)&q->x0 = s[f[i][0]]; *(int32_t *)&q->x1 = s[f[i][1]]; *(int32_t *)&q->x2 = s[f[i][2]]; *(int32_t *)&q->x3 = s[f[i][3]];
        int c = sh[i] * light >> 7;
        setRGB0(q, r * c >> 7, g * c >> 7, b * c >> 7);
        addPrim(ot + otz_of((sz[f[i][0]] + sz[f[i][3]]) >> 1), q);
    }
}

/* ---------- mundo ---------- */
static int noise(int x, int z, int s) {
    static uint8_t g[12][12];
    if (x < 0) { for (int i = 0; i < 144; i++) g[i / 12][i % 12] = rnd(256); return 0; }
    int i = x / s, j = z / s, fx = x % s, fz = z % s;
    int a = g[i][j] * (s - fx) + g[i + 1][j] * fx, b = g[i][j + 1] * (s - fx) + g[i + 1][j + 1] * fx;
    return (a * (s - fz) + b * fz) / (s * s);
}
static int surface(int x, int z) { int y = WY - 1; while (y > 0 && !solid(get(x, y, z))) y--; return y + 1; }
static void generate(void) {
    noise(-1, 0, 1);
    for (int x = 0; x < WX; x++) for (int z = 0; z < WZ; z++) {
        int h = 1 + (noise(x, z, 8) * 8 + noise(z, x, 4) * 3) / 256;
        for (int y = 0; y < WY; y++)
            world[x][y][z] = y < h - 2 ? STONE : y < h ? (h <= SEA + 1 ? SAND : DIRT) : y == h ? (h <= SEA + 1 ? SAND : GRASS) : y <= SEA ? WATER : AIR;
    }
    for (int i = 0; i < 90; i++) {
        int x = 2 + rnd(WX - 4), z = 2 + rnd(WZ - 4), y = surface(x, z);
        if (get(x, y - 1, z) != GRASS || get(x, y, z) != AIR || y > WY - 6) continue;
        if (i >= 11 || (x > 11 && x < 22 && z > 11 && z < 22)) { world[x][y][z] = FLOWER; continue; }
        for (int a = -2; a <= 2; a++) for (int b = -2; b <= 2; b++) for (int c = 2; c <= 4; c++) {
            int r = c == 4 ? 1 : 2;
            if (a >= -r && a <= r && b >= -r && b <= r && (a * a + b * b < 7) && !world[x + a][y + c][z + b]) world[x + a][y + c][z + b] = LEAVES;
        }
        for (int c = 0; c < 4; c++) world[x][y + c][z] = WOOD;
    }
    for (int i = 0; i < 2; i++) {
        Player *p = &pl[i];
        int x = 15 + i * 2, z = 15;
        *p = (Player){ .x = x * B + 128, .z = z * B + 128, .y = surface(x, z) * B, .sel = PLANKS, .pitch = 200, .yaw = i ? -512 : 512 };
    }
    for (int i = 0; i < 6; i++) {
        int x = 6 + rnd(20), z = 6 + rnd(20);
        an[i] = (Animal){ x * B + 128, surface(x, z) * B, z * B + 128, rnd(4), 30, i & 1 };
    }
}

/* ---------- juego ---------- */
static int hits(int x, int y, int z) {
    for (int i = 0; i < 8; i++) {
        int px = x + (i & 1 ? 64 : -64), pz = z + (i & 2 ? 64 : -64), py = y + (i >> 2) * 220;
        if (px < 0 || pz < 0 || px >= WX * B || pz >= WZ * B) return 1;
        if (solid(get(px / B, py / B, pz / B))) return 1;
    }
    return solid(get(x / B, (y + 440) / B, z / B));
}
static void burst(int x, int y, int z, int c) {
    for (int i = 0, n = 0; i < 32 && n < 10; i++)
        if (!pt[i].life) { pt[i] = (Part){ x * B + 128, y * B + 128, z * B + 128, rnd(25) - 12, rnd(30), rnd(25) - 12, 20 + rnd(10), c }; n++; }
}
static uint16_t buttons(int i) {
    PADTYPE *p = (PADTYPE *)padbuf[i];
    return p->stat ? 0 : (uint16_t)~p->btn;
}
static void update_player(Player *p, uint16_t b, uint16_t hit) {
    if (b & PAD_SQUARE) p->yaw -= 52;
    if (b & PAD_CIRCLE) p->yaw += 52;
    if (b & PAD_TRIANGLE) p->pitch -= 36;
    if (b & PAD_CROSS) p->pitch += 36;
    if (p->pitch < -900) p->pitch = -900;
    if (p->pitch > 900) p->pitch = 900;
    int f = !!(b & PAD_UP) - !!(b & PAD_DOWN), s = !!(b & PAD_RIGHT) - !!(b & PAD_LEFT);
    int sn = isin(p->yaw), cs = icos(p->yaw);
    int mx = (f * sn + s * cs) * 34 >> 12, mz = (f * cs - s * sn) * 34 >> 12;
    int water = get(p->x / B, p->y / B, p->z / B) == WATER;
    if (water) { mx /= 2; mz /= 2; }
    if (p->ground && !fly && (f || s) && hits(p->x + mx * 3, p->y, p->z + mz * 3) && !hits(p->x + mx * 3, p->y + B + 8, p->z + mz * 3)) { p->vy = 60; p->ground = 0; }
    else if (p->ground) p->vy = 0;
    int jump = p->vy;
    if (!hits(p->x + mx, p->y, p->z)) p->x += mx;
    if (!hits(p->x, p->y, p->z + mz)) p->z += mz;
    if (f || s) p->walk += 140;
    if (fly) p->vy = b & PAD_SELECT ? 24 : ((b & (PAD_L2 | PAD_R2)) == (PAD_L2 | PAD_R2)) ? -24 : 0;
    else {
        if ((b & PAD_SELECT) && (p->ground || water)) p->vy = water ? 24 : 60;
        if (jump == 60) p->vy = 60;
        p->vy -= water ? 3 : 6;
        if (p->vy < (water ? -16 : -90)) p->vy = water ? -16 : -90;
    }
    p->ground = 0;
    if (!hits(p->x, p->y + p->vy, p->z)) p->y += p->vy;
    else { if (p->vy < 0) { p->ground = 1; if (!hits(p->x, p->y / B * B, p->z)) p->y = p->y / B * B; } p->vy = 0; }
    if (p->y > (WY + 2) * B) p->y = (WY + 2) * B;
    if (hit & PAD_R2) p->sel = p->sel % 8 + 1;
    if (hit & PAD_L2) p->sel = (p->sel + 6) % 8 + 1;
    /* rayo */
    int dx = icos(p->pitch) * sn >> 12, dy = -isin(p->pitch), dz = icos(p->pitch) * cs >> 12;
    int lx = -1, ly = 0, lz = 0;
    p->hit = 0;
    for (int d = 0; d < 1400; d += 24) {
        int x = p->x + (dx * d >> 12), y = p->y + 400 + (dy * d >> 12), z = p->z + (dz * d >> 12);
        if (x < 0 || y < 0 || z < 0 || x >= WX * B || y >= WY * B || z >= WZ * B) break;
        x /= B; y /= B; z /= B;
        int id = world[x][y][z];
        if (id != AIR && id != WATER) { p->hit = 1; p->tx = x; p->ty = y; p->tz = z; p->px = lx; p->py = ly; p->pz = lz; break; }
        lx = x; ly = y; lz = z;
    }
    if (p->hit && (hit & PAD_R1) && p->ty > 0) {
        burst(p->tx, p->ty, p->tz, world[p->tx][p->ty][p->tz]);
        world[p->tx][p->ty][p->tz] = AIR;
    } else if (p->hit && (hit & PAD_L1) && p->px >= 0) {
        uint8_t *c = &world[p->px][p->py][p->pz], old = *c;
        *c = p->sel;
        for (int i = 0; i < nplayers; i++) if (hits(pl[i].x, pl[i].y, pl[i].z)) *c = old;
    }
}
static void update_world(void) {
    static const int ddx[4] = {0,1,0,-1}, ddz[4] = {1,0,-1,0};
    for (int i = 0; i < 6; i++) {
        Animal *a = &an[i];
        if (--a->t < 0) { a->t = 30 + rnd(90); a->dir = rnd(5); }
        if (a->dir < 4) {
            int x = a->x + ddx[a->dir] * 6, z = a->z + ddz[a->dir] * 6;
            int tx = (x + ddx[a->dir] * 100) / B, tz = (z + ddz[a->dir] * 100) / B;
            if (tx > 0 && tz > 0 && tx < WX - 1 && tz < WZ - 1 && get(tx, a->y / B, tz) != WATER && !solid(get(tx, a->y / B + 1, tz))) { a->x = x; a->z = z; }
            else a->t = 0;
        }
        int h = surface(a->x / B, a->z / B) * B;
        a->y += h > a->y ? 32 : h < a->y ? -32 : 0;
    }
    for (int i = 0; i < 32; i++) if (pt[i].life) { pt[i].life--; pt[i].x += pt[i].vx; pt[i].y += pt[i].vy; pt[i].z += pt[i].vz; pt[i].vy -= 3; }
}

static void outline(int bx, int by, int bz) {
    int32_t s[8]; int z[8];
    for (int i = 0; i < 8; i++)
        if (!project((V3){bx * B + (i & 1 ? B + 3 : -3), by * B + (i & 4 ? B + 3 : -3), bz * B + (i & 2 ? B + 3 : -3)}, &s[i], &z[i])) return;
    for (int i = 0; i < 8; i++) for (int k = 1; k <= 4; k <<= 1) {
        if (i & k) continue;
        LINE_F2 *l = alloc(sizeof(LINE_F2)); if (!l) return;
        setLineF2(l); setRGB0(l, 255, 255, 255);
        setXY2(l, (int16_t)s[i], s[i] >> 16, (int16_t)s[i | k], s[i | k] >> 16);
        int d = otz_of((z[i] + z[i | k]) >> 1) - 24;
        addPrim(ot + (d < 4 ? 4 : d), l);
    }
}
static void scene(int view, int top, int h) {
    Player *p = &pl[view];
    gte_SetGeomOffset(160, top + h / 2);
    if (state == 0) {
        int a = ticks * 4;
        camera(16 * B - (isin(a) * 2200 >> 12), 13 * B, 16 * B - (icos(a) * 2200 >> 12), a, 420);
    } else camera(p->x, p->y + 400, p->z, p->yaw, p->pitch);
    int R = state == 0 ? 13 : nplayers == 2 ? 8 : 12;
    int cx = state == 0 ? 16 : p->x / B, cz = state == 0 ? 16 : p->z / B;
    for (int x = cx - R; x <= cx + R; x++) for (int z = cz - R; z <= cz + R; z++) {
        if (x < 0 || z < 0 || x >= WX || z >= WZ || (x - cx) * (x - cx) + (z - cz) * (z - cz) > R * R + R) continue;
        for (int y = 0; y < WY; y++) if (world[x][y][z] && !(solid(get(x, y + 1, z)) && solid(get(x - 1, y, z)) && solid(get(x + 1, y, z)) && solid(get(x, y, z - 1)) && solid(get(x, y, z + 1)) && solid(get(x, y - 1, z)))) block(x, y, z, world[x][y][z]);
    }
    if (state && p->hit) outline(p->tx, p->ty, p->tz);
    for (int i = 0; i < 6; i++) {
        Animal *a = &an[i];
        int fx = a->dir == 1 ? 1 : a->dir == 3 ? -1 : 0, fz = fx ? 0 : a->dir == 2 ? -1 : 1;
        int r = a->sheep ? 230 : 235, g = a->sheep ? 230 : 140, b = a->sheep ? 220 : 150;
        int sw = a->dir < 4 ? isin(ticks * 200) * 30 >> 12 : 0;
        for (int k = 0; k < 4; k++)
            box(a->x + (k & 1 ? 50 : -50) + fx * (k & 2 ? sw : -sw), a->y, a->z + (k & 2 ? 50 : -50) + fz * (k & 1 ? sw : -sw), 20, 60, 20, 120, 90, 80);
        box(a->x, a->y + 60, a->z, fx ? 95 : 65, 90, fz ? 95 : 65, r, g, b);
        box(a->x + fx * 120, a->y + 100, a->z + fz * 120, 45, 80, 45, a->sheep ? 150 : r, a->sheep ? 120 : g, a->sheep ? 100 : b);
    }
    if (nplayers == 2 && state) {
        Player *o = &pl[view ^ 1];
        int sn = isin(o->yaw), cs = icos(o->yaw), sw = isin(o->walk) * 40 >> 12, sh = view ? 0 : 1;
        for (int k = -1; k <= 1; k += 2) {
            int lx = k * cs * 34 >> 12, lz = -k * sn * 34 >> 12, ax = k * cs * 96 >> 12, az = -k * sn * 96 >> 12;
            int wx = k * sw * sn >> 12, wz = k * sw * cs >> 12;
            box(o->x + lx + wx, o->y, o->z + lz + wz, 30, 170, 30, 50, 60, 140);
            box(o->x + ax - wx, o->y + 160, o->z + az - wz, 26, 160, 26, 220, 170, 130);
        }
        box(o->x, o->y + 170, o->z, 70, 160, 70, sh ? 220 : 40, 60, sh ? 50 : 200);
        box(o->x, o->y + 335, o->z, 65, 120, 65, 230, 180, 140);
        box(o->x + (sn * 62 >> 12), o->y + 390, o->z + (cs * 62 >> 12), 20, 25, 20, 30, 30, 60);
    }
    static const uint8_t pc[11][3] = {{0,0,0},{80,170,55},{135,95,60},{128,128,132},{220,205,140},{110,80,45},{45,120,40},{180,140,85},{165,70,55},{45,105,210},{230,50,60}};
    for (int i = 0; i < 32; i++) {
        int32_t s; int z;
        if (!pt[i].life || !project((V3){pt[i].x, pt[i].y, pt[i].z}, &s, &z)) continue;
        int sx = (int16_t)s, sy = s >> 16;
        if (sx >= 0 && sx < 316 && sy >= top && sy < top + h - 4)
            rect(otz_of(z), sx, sy, 4, 4, pc[pt[i].c][0], pc[pt[i].c][1], pc[pt[i].c][2], 0);
    }
}
static void hud(int view, int top, int h) {
    static const char *names[9] = {"", "CESPED", "TIERRA", "PIEDRA", "ARENA", "MADERA", "HOJAS", "TABLONES", "LADRILLO"};
    Player *p = &pl[view];
    int cy = top + h / 2, by = top + h - 22;
    rect(0, 156, cy, 9, 1, 255, 255, 255, 0); rect(0, 160, cy - 4, 1, 9, 255, 255, 255, 0);
    text(names[p->sel], 160, by - 11, 1, 128, 128, 128);
    for (int i = 1; i <= 8; i++) {
        int x = 80 + (i - 1) * 20;
        POLY_FT4 *q = alloc(sizeof(POLY_FT4)); if (!q) return;
        int u = (i == GRASS ? 1 : i) * 16;
        setPolyFT4(q); setXYWH(q, x + 2, by + 2, 16, 16); setUVWH(q, u, 0, 15, 15);
        q->tpage = tpg; q->clut = 0; setRGB0(q, 128, 128, 128); addPrim(ot + 1, q);
        if (i == p->sel) rect(2, x, by, 20, 20, 255, 255, 255, 0);
        else rect(2, x + 1, by + 1, 18, 18, 30, 30, 30, 0);
    }
    /* bloque en la mano: cubo falso en primera persona */
    int bob = isin(p->walk) * 3 >> 12, s = h == 240 ? 36 : 24, x = 320 - s * 2, y = top + h - s - 4 + bob;
    int u = (p->sel == GRASS ? 1 : p->sel) * 16;
    for (int k = 0; k < 3; k++) {
        POLY_FT4 *q = alloc(sizeof(POLY_FT4)); if (!q) return;
        setPolyFT4(q);
        if (k == 0) setXY4(q, x, y, x + s / 2, y - s / 3, x + s, y, x + s * 3 / 2, y - s / 3);
        else if (k == 1) setXY4(q, x, y, x + s, y, x, y + s, x + s, y + s);
        else setXY4(q, x + s, y, x + s * 3 / 2, y - s / 3, x + s, y + s, x + s * 3 / 2, y + s * 2 / 3);
        setUVWH(q, u, 0, 15, 15); q->tpage = tpg; q->clut = 0;
        int c = k == 0 ? 128 : k == 1 ? 104 : 80;
        setRGB0(q, c, c, c); addPrim(ot + 3, q);
    }
}
static void menu(const char *const *it, int y) {
    panel(70, y, 180, 74);
    for (int i = 0; i < 3; i++)
        text(it[i], 160, y + 12 + i * 20, 1, i == cursor ? 128 : 90, i == cursor ? 128 : 90, i == cursor ? 20 : 90);
    rect(1, 78, y + 9 + cursor * 20, 164, 14, 90, 90, 160, 0);
}

int main(void) {
    ResetGraph(0);
    for (int i = 0; i < 2; i++) {
        SetDefDispEnv(&fr[i].disp, 0, i * 240, 320, 240);
        SetDefDrawEnv(&fr[i].draw, 0, (i ^ 1) * 240, 320, 240);
        fr[i].draw.isbg = 1; fr[i].draw.dtd = 1;
    }
    InitGeom(); gte_SetGeomScreen(160);
    textures();
    InitPAD(padbuf[0], 34, padbuf[1], 34);
    padbuf[0][0] = padbuf[1][0] = 0xff;
    StartPAD(); ChangeClearPAD(0);
    generate();
    SetDispMask(1);
    uint16_t prev[2] = {0, 0};
    for (;;) {
        uint16_t b[2], hit[2];
        for (int i = 0; i < 2; i++) { b[i] = buttons(i); hit[i] = b[i] & ~prev[i]; prev[i] = b[i]; }
        uint16_t any = hit[0] | hit[1];
        ticks++;
        if (state == 1) {
            if (any & PAD_START) { state = 2; cursor = 0; }
            else { for (int i = 0; i < nplayers; i++) update_player(&pl[i], b[i], hit[i]); update_world(); }
        } else {
            if (any & PAD_UP) cursor = (cursor + 2) % 3;
            if (any & PAD_DOWN) cursor = (cursor + 1) % 3;
            if (state == 0) {
                update_world();
                seed += ticks & 1;
                if (any & (PAD_CROSS | PAD_START)) {
                    if (cursor == 2) generate();
                    else { nplayers = cursor + 1; state = 1; }
                }
            } else if (any & (PAD_CROSS | PAD_START)) {
                if ((any & PAD_START) || cursor == 0) state = 1;
                else if (cursor == 1) { fly ^= 1; state = 1; }
                else { state = 0; cursor = 0; }
            }
        }
        /* dia y noche: ciclo de unos 4 minutos */
        int sun = isin((ticks / 2 + 600) & 4095);
        int day = sun + 2048; day = day < 0 ? 0 : day > 4096 ? 4096 : day;
        light = 48 + (80 * day >> 12);

        db ^= 1;
        Frame *f = &fr[db];
        np = f->p;
        int views = state == 0 ? 1 : nplayers;
        for (int v = 0; v < views; v++) {
            int h = 240 / views, top = v * h;
            ot = f->ot[v];
            ClearOTagR(ot, OTN);
            scene(v, top, h);
            if (state) hud(v, top, h);
            if (views == 2) rect(0, 0, v ? top : h - 1, 320, 1, 0, 0, 0, 0);
            if (v == views - 1) {
                static const char *main_it[3] = {"1 JUGADOR", "2 JUGADORES", "NUEVO MUNDO"};
                const char *pause_it[3] = {"CONTINUAR", fly ? "VUELO - SI" : "VUELO - NO", "MENU PRINCIPAL"};
                /* en pantalla dividida el menu usa toda la pantalla */
                if (state == 0) {
                    text("BLOQUES", 160, 30, 4, 100, 170, 60);
                    text("AVENTURA EN PSX", 160, 70, 1, 128, 128, 128);
                    menu(main_it, 130);
                } else if (state == 2 && views == 1) menu(pause_it, 80);
            }
            /* cielo y recorte: se insertan al final para dibujarse primero */
            rect(OTN - 1, 0, top, 320, h, (20 + (90 * day >> 12)), (24 + (150 * day >> 12)), (50 + (185 * day >> 12)), 0);
            DR_AREA *a = alloc(sizeof(DR_AREA));
            if (a) {
                RECT clip = { 0, f->draw.clip.y + top, 320, h };
                setDrawArea(a, &clip); addPrim(ot + OTN - 1, a);
            }
        }
        uint32_t *menu_ot = NULL;
        if (state == 2 && views == 2) {
            static uint32_t mot[2][8];
            const char *pause_it[3] = {"CONTINUAR", fly ? "VUELO - SI" : "VUELO - NO", "MENU PRINCIPAL"};
            ot = menu_ot = mot[db];
            ClearOTagR(ot, 8);
            menu(pause_it, 80);
            DR_AREA *a = alloc(sizeof(DR_AREA));
            if (a) { setDrawArea(a, &f->draw.clip); addPrim(ot + 7, a); }
        }
        DrawSync(0);
        VSync(2);
        PutDispEnv(&f->disp);
        DrawOTagEnv(f->ot[0] + OTN - 1, &f->draw);
        if (views == 2) DrawOTag(f->ot[1] + OTN - 1);
        if (menu_ot) DrawOTag(menu_ot + 7);
    }
}
