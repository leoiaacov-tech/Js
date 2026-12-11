/* BLOQUES PS1 - motor voxel en punto fijo para PSn00bSDK */
#include <stdint.h>
#include <stddef.h>
#include <psxgpu.h>
#include <psxgte.h>
#include <psxapi.h>
#include <psxpad.h>
#include <psxspu.h>
#include <inline_c.h>

#define WX 48
#define WY 18
#define WZ 48
#define NMOB 14
#define SEA 4
#define B 256
#define OTN 1024
#define PBUF 196608
enum { AIR, GRASS, DIRT, STONE, SAND, WOOD, LEAVES, PLANKS, BRICK, WATER, FLOWER, LAMP, GEM };

typedef struct { DISPENV disp; DRAWENV draw; uint32_t ot[2][OTN]; uint8_t p[PBUF]; } Frame;
static Frame fr[2];
static int db;
static uint8_t *np;
static uint32_t *ot;

typedef struct { int hp, inv, swing, x, y, z, vy, yaw, pitch, sel, ground, walk, tx, ty, tz, px, py, pz, hit; uint16_t old; } Player;
typedef struct { int x, y, z, dir, t, sheep, hp; } Animal;
typedef struct { int x, y, z, vx, vy, vz, life, c; } Part;

static uint8_t world[WX][WY][WZ];
static Player pl[2];
static Animal an[NMOB];
static uint8_t top_[WX][WZ], lm[WX][WY][WZ];
static int gems, night, fogr, fogg, fogb;
static uint8_t hi_[WX][WZ], hg_[WX][WZ];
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
    static const uint8_t base[13][3] = {{80,170,55},{135,95,60},{135,95,60},{128,128,132},{220,205,140},{110,80,45},{45,120,40},{180,140,85},{165,70,55},{45,105,210},{0,0,0},{250,200,90},{128,128,132}};
    RECT r;
    for (int t = 0; t < 13; t++) {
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
            if (t == 11 && (x % 15 == 0 || y % 15 == 0)) { R = 110; G = 70; Bl = 30; }
            if (t == 11 && x > 4 && x < 11 && y > 4 && y < 11) { R = 255; G = 250; Bl = 200; }
            if (t == 12 && ((x * 5 + y * 3) % 13 < 3) && x > 1 && y > 1 && x < 14) { R = 60; G = 240; Bl = 250; }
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

/* ---------- sonido ADPCM generado ---------- */
enum { S_BREAK, S_PUT, S_JUMP, S_HURT, S_GEM };
static uint32_t saddr[5];
static void sounds(void) {
    static uint32_t buf[256]; uint8_t *d = (uint8_t *)buf; int addr = 0x1010;
    SpuInit(); SpuSetTransferMode(SPU_TRANSFER_BY_DMA);
    for (int k = 0; k < 5; k++) {
        int n = 48, ph = 0;
        for (int b = 0; b < n; b++) {
            d[b * 16] = k == S_GEM || k == S_JUMP ? 2 : 1; d[b * 16 + 1] = b == n - 1 ? 1 : 0;
            for (int i = 0; i < 28; i++) {
                int t = b * 28 + i, v;
                ph += k == S_JUMP ? 20 + t / 12 : k == S_GEM ? (t < 500 ? 90 : 135) : k == S_HURT ? 40 - t / 50 : 18;
                v = k == S_BREAK ? rnd(15) - 7 : k == S_PUT ? (ph & 256 ? 5 : -5) + rnd(3) : (ph & 256 ? 6 : -6);
                v = v * (n * 28 - t) / (n * 28);
                uint8_t *q = &d[b * 16 + 2 + i / 2];
                *q = i & 1 ? (*q | ((v & 15) << 4)) : (v & 15);
            }
        }
        saddr[k] = addr; SpuSetTransferStartAddr(addr); SpuWrite(buf, n * 16); SpuIsTransferCompleted(SPU_TRANSFER_WAIT);
        addr += n * 16;
    }
}
static void play(int k) {
    static int ch; ch = (ch + 1) & 7;
    SpuSetKey(0, 1 << ch);
    SpuSetVoiceVolume(ch, 0x2800, 0x2800); SpuSetVoicePitch(ch, 0x400); SpuSetVoiceStartAddr(ch, saddr[k]);
    SPU_CH_ADSR1(ch) = 0x00ff; SPU_CH_ADSR2(ch) = 0x0000;
    SpuSetKey(1, 1 << ch);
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
static int otz_of(int z) { z = (z >> 3) + 8; return z >= OTN - 2 ? OTN - 3 : z; }
static int offscreen(const int16_t *a, int n) {
    int l = 1, r = 1, u = 1, d = 1;
    for (int i = 0; i < n; i++) {
        int x = a[i * 2], y = a[i * 2 + 1];
        l &= x < 0; r &= x > 320; u &= y < 0; d &= y > 240;
    }
    return l | r | u | d;
}
static void relight(void) {
    for (int x = 0; x < WX; x++) for (int z = 0; z < WZ; z++) {
        int h = WY - 1; while (h > 0 && !solid(world[x][h][z])) h--; top_[x][z] = h;
        h = WY - 1; while (h > 0 && (world[x][h][z] == AIR || world[x][h][z] == FLOWER)) h--; hi_[x][z] = h;
        while (h > 0 && (world[x][h][z] == AIR || world[x][h][z] == FLOWER || world[x][h][z] == LEAVES || world[x][h][z] == WOOD)) h--; hg_[x][z] = h;
        for (int y = 0; y < WY; y++) lm[x][y][z] = 0;
    }
    for (int x = 0; x < WX; x++) for (int y = 0; y < WY; y++) for (int z = 0; z < WZ; z++) if (world[x][y][z] == LAMP)
        for (int i = -5; i <= 5; i++) for (int j = -5; j <= 5; j++) for (int k = -5; k <= 5; k++) {
            int X = x + i, Y = y + j, Z = z + k, v = 110 - ((i < 0 ? -i : i) + (j < 0 ? -j : j) + (k < 0 ? -k : k)) * 18;
            if (X >= 0 && Y >= 0 && Z >= 0 && X < WX && Y < WY && Z < WZ && v > lm[X][Y][Z]) lm[X][Y][Z] = v;
        }
}
/* cara: origen o, ejes a (u) y b (v), subdividida n x n */
/* recorte contra la camara: evita huecos y transparencias de cerca */
typedef struct { int x, y, z, u, v, r, g, b; } CV;
static int ofy = 120;
static int dist_plane(const CV *p, int k) {
    return k == 0 ? p->z - 40 : k == 1 ? p->z * 5 / 4 - p->x : k == 2 ? p->z * 5 / 4 + p->x : k == 3 ? p->z - p->y : p->z + p->y;
}
static void clipped(const V3 *w, const int *u, const int *v, const int *col, int semi) {
    static const uint8_t ord[4] = {0, 1, 3, 2};
    CV buf[2][12]; int n = 4, cur = 0;
    for (int i = 0; i < 4; i++) {
        int k = ord[i], x = w[k].x - camx, y = camy - w[k].y, z = w[k].z - camz;
        int z1 = (x * csy + z * ccy) >> 12;
        buf[0][i] = (CV){ (x * ccy - z * csy) >> 12, (y * ccp - z1 * csp) >> 12, (y * csp + z1 * ccp) >> 12, u[k], v[k], col[k] & 255, col[k] >> 8 & 255, col[k] >> 16 & 255 };
    }
    for (int pl_ = 0; pl_ < 5; pl_++) {
        int m = 0;
        for (int i = 0; i < n; i++) {
            const CV *a = &buf[cur][i], *b = &buf[cur][(i + 1) % n];
            int da = dist_plane(a, pl_), db_ = dist_plane(b, pl_);
            if (da >= 0) buf[cur ^ 1][m++] = *a;
            if ((da >= 0) != (db_ >= 0)) {
#define L(f) a->f + (b->f - a->f) * da / (da - db_)
                buf[cur ^ 1][m++] = (CV){ L(x), L(y), L(z), L(u), L(v), L(r), L(g), L(b) };
            }
        }
        n = m; cur ^= 1; if (n < 3) return;
    }
    for (int i = 1; i < n - 1; i++) {
        const CV *t[3] = { &buf[cur][0], &buf[cur][i], &buf[cur][i + 1] };
        POLY_GT3 *q = alloc(sizeof(POLY_GT3)); if (!q) return;
        setPolyGT3(q);
        int sx[3], sy[3];
        for (int k = 0; k < 3; k++) { int z = t[k]->z < 40 ? 40 : t[k]->z; sx[k] = 160 + t[k]->x * 160 / z; sy[k] = ofy + t[k]->y * 160 / z; }
        setXY3(q, sx[0], sy[0], sx[1], sy[1], sx[2], sy[2]);
        setUV3(q, t[0]->u, t[0]->v, t[1]->u, t[1]->v, t[2]->u, t[2]->v);
        setRGB0(q, t[0]->r, t[0]->g, t[0]->b); setRGB1(q, t[1]->r, t[1]->g, t[1]->b); setRGB2(q, t[2]->r, t[2]->g, t[2]->b);
        q->tpage = semi ? tpw : tpg; q->clut = 0; setSemiTrans(q, semi);
        addPrim(ot + otz_of((t[0]->z + t[1]->z + t[2]->z) / 3), q);
    }
}
static void face(V3 o, V3 a, V3 b, int tile, int shade, int n, int semi) {
    int nx = a.y * b.z - a.z * b.y, ny = a.z * b.x - a.x * b.z, nz = a.x * b.y - a.y * b.x;
    int cr[4], cg[4], cb[4];
    int32_t s4[4]; int z4[4], vis = 1;
    for (int k = 0; k < 4; k++) vis &= project((V3){o.x + a.x * (k & 1) + b.x * (k >> 1), o.y + a.y * (k & 1) + b.y * (k >> 1), o.z + a.z * (k & 1) + b.z * (k >> 1)}, &s4[k], &z4[k]);
    if (vis && offscreen((int16_t *)s4, 4)) return;
    int near = n > 1;
    for (int k = 0; k < 4; k++) {
        int px = (o.x + a.x * (k & 1) + b.x * (k >> 1) + 128) / B, py = (o.y + a.y * (k & 1) + b.y * (k >> 1) + 48) / B, pz = (o.z + a.z * (k & 1) + b.z * (k >> 1) + 128) / B;
        int occ = 0, lamp = 0, sky = 0;
        for (int q = 0; q < (near ? 4 : 1); q++) {
            int x = nx ? px - (nx < 0) : px - (q & 1), y = ny ? py - (ny < 0) : py - (nx ? q & 1 : q >> 1), z = nz ? pz - (nz < 0) : pz - (nx || ny ? q >> 1 : 0);
            if (solid(get(x, y, z))) occ++;
            else if (x >= 0 && z >= 0 && x < WX && z < WZ && y >= 0 && y < WY) { if (lm[x][y][z] > lamp) lamp = lm[x][y][z]; if (y > top_[x][z]) sky = 1; }
            else sky = 1;
        }
        int c = shade * light >> 7;
        c = c * (8 - occ) >> 3;
        if (!sky) c = c * 3 / 4;
        if (tile == 11 || tile == 12) c = 135;
        if (semi) c += isin(ticks * 90 + px * 900 + pz * 600) >> 9;
        lamp = lamp * (150 - light) >> 7;
        cr[k] = c + lamp; cg[k] = c + (lamp * 3 >> 2); cb[k] = c + (lamp >> 2) + (light < 80 ? 14 : 0);
    }
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) {
        int32_t s[4]; int z[4], ok = 1, col[4];
        V3 wp[4]; int tu[4], tv[4];
        for (int k = 0; k < 4; k++) {
            int u = i + (k & 1), v = j + (k >> 1);
            V3 p = { o.x + (a.x * u + b.x * v) / n, o.y + (a.y * u + b.y * v) / n, o.z + (a.z * u + b.z * v) / n };
            if (n == 1) { s[k] = s4[k]; z[k] = z4[k]; ok = vis; } else ok &= project(p, &s[k], &z[k]);
            wp[k] = p; tu[k] = tile * 16 + (k & 1 ? (i + 1) * 16 / n - 1 : i * 16 / n); tv[k] = k >> 1 ? (j + 1) * 16 / n - 1 : j * 16 / n;
#define MIX(c) (((c[0] * (n - u) + c[1] * u) * (n - v) + (c[2] * (n - u) + c[3] * u) * v) / (n * n))
            int R = cr[k], G = cg[k], Bl = cb[k];
            if (n > 1) { R = MIX(cr); G = MIX(cg); Bl = MIX(cb); }
            col[k] = (R > 255 ? 255 : R) | (G > 255 ? 255 : G) << 8 | (Bl > 255 ? 255 : Bl) << 16;
        }
        for (int k = 0; k < 4 && ok; k++) { int x = (int16_t)s[k], y = s[k] >> 16; ok = x > -300 && x < 620 && y > -150 && y < 390; }
        if (!ok) { clipped(wp, tu, tv, col, semi); continue; }
        if (offscreen((int16_t *)s, 4)) continue;
        POLY_GT4 *q = alloc(sizeof(POLY_GT4)); if (!q) return;
        setPolyGT4(q);
        *(int32_t *)&q->x0 = s[0]; *(int32_t *)&q->x1 = s[1]; *(int32_t *)&q->x2 = s[2]; *(int32_t *)&q->x3 = s[3];
        int u0 = tile * 16 + i * 16 / n, u1 = tile * 16 + (i + 1) * 16 / n - 1, v0 = j * 16 / n, v1 = (j + 1) * 16 / n - 1;
        setUV4(q, u0, v0, u1, v0, u0, v1, u1, v1);
        q->tpage = semi ? tpw : tpg; q->clut = 0;
        setRGB0(q, col[0], col[0] >> 8, col[0] >> 16); setRGB1(q, col[1], col[1] >> 8, col[1] >> 16);
        setRGB2(q, col[2], col[2] >> 8, col[2] >> 16); setRGB3(q, col[3], col[3] >> 8, col[3] >> 16);
        setSemiTrans(q, semi);
        addPrim(ot + otz_of((z[0] + z[1] + z[2] + z[3]) >> 2), q);
    }
}
static void block(int x, int y, int z, int id) {
    static const uint8_t top[13] = {0,0,2,3,4,5,6,7,8,9,10,11,12}, side[13] = {0,1,2,3,4,5,6,7,8,9,10,11,12};
    int X = x * B, Y = y * B, Z = z * B;
    int dx = X + 128 - camx, dy = camy - Y - 128, dz = Z + 128 - camz;
    int z1 = (dx * csy + dz * ccy) >> 12, vx = (dx * ccy - dz * csy) >> 12;
    int vz = (dy * csp + z1 * ccp) >> 12;
    if (vz < -220 || (vx < 0 ? -vx : vx) > vz + 450) return;
    int d = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) + (dz < 0 ? -dz : dz);
    int n = d < 450 ? 4 : d < 900 ? 2 : 1;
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
    static uint8_t g[13][13];
    if (x < 0) { for (int i = 0; i < 169; i++) g[i / 13][i % 13] = rnd(256); return 0; }
    int i = x / s, j = z / s, fx = x % s, fz = z % s;
    int a = g[i][j] * (s - fx) + g[i + 1][j] * fx, b = g[i][j + 1] * (s - fx) + g[i + 1][j + 1] * fx;
    return (a * (s - fz) + b * fz) / (s * s);
}
static int surface(int x, int z) { int y = WY - 1; while (y > 0 && !solid(get(x, y, z))) y--; return y + 1; }
static void generate(void) {
    noise(-1, 0, 1);
    for (int x = 0; x < WX; x++) for (int z = 0; z < WZ; z++) {
        int h = 1 + (noise(x, z, 8) * 8 + noise(z, x, 4) * 3) / 256;
        { int m_ = noise((x + 17) % WX, (z + 9) % WZ, 8); if (m_ > 150) h += (m_ - 150) / 20; if (h > WY - 5) h = WY - 5; }
        for (int y = 0; y < WY; y++)
            world[x][y][z] = y < h - 2 ? STONE : y < h ? (h <= SEA + 1 ? SAND : DIRT) : y == h ? (h <= SEA + 1 ? SAND : GRASS) : y <= SEA ? WATER : AIR;
    }
    for (int i = 0; i < 220; i++) {
        int x = 2 + rnd(WX - 4), z = 2 + rnd(WZ - 4), y = surface(x, z);
        if (get(x, y - 1, z) != GRASS || get(x, y, z) != AIR || y > WY - 6) continue;
        if (i >= 40 || (x > 18 && x < 30 && z > 18 && z < 30)) { world[x][y][z] = FLOWER; continue; }
        for (int a = -2; a <= 2; a++) for (int b = -2; b <= 2; b++) for (int c = 2; c <= 4; c++) {
            int r = c == 4 ? 1 : 2;
            if (a >= -r && a <= r && b >= -r && b <= r && (a * a + b * b < 7) && !world[x + a][y + c][z + b]) world[x + a][y + c][z + b] = LEAVES;
        }
        for (int c = 0; c < 4; c++) world[x][y + c][z] = WOOD;
    }
    for (int i = 0; i < 2; i++) {
        Player *p = &pl[i];
        int x = 23 + i * 2, z = 23;
        *p = (Player){ .x = x * B + 128, .z = z * B + 128, .y = surface(x, z) * B, .sel = LAMP, .hp = 8, .pitch = 200, .yaw = i ? -512 : 512 };
    }
    for (int i = 0; i < NMOB; i++) {
        int x = 6 + rnd(36), z = 6 + rnd(36);
        an[i] = (Animal){ x * B + 128, surface(x, z) * B, z * B + 128, rnd(4), 30, i < 8 ? i & 1 : 2, i < 8 ? 3 : 0 };
    }
    gems = 0;
    for (int i = 0; i < 8; ) {
        int x = 3 + rnd(WX - 6), z = 3 + rnd(WZ - 6), y = surface(x, z);
        if (y < WY && get(x, y, z) == AIR) { world[x][y][z] = GEM; i++; }
    }
    static const uint8_t home[4][2] = {{8,8},{35,9},{9,35},{33,33}};
    for (int k = 0; k < 4; k++) {
        int hx = home[k][0], hz = home[k][1], y = surface(hx + 2, hz + 2);
        if (y < SEA + 2) y = SEA + 2;
        if (y > WY - 7) y = WY - 7;
        for (int i = 0; i < 5; i++) for (int j = 0; j < 5; j++) for (int c = 0; c < WY; c++) {
            int edge = i == 0 || i == 4 || j == 0 || j == 4;
            uint8_t *b = &world[hx + i][c][hz + j];
            if (c < y - 1) { if (!*b || *b == WATER) *b = DIRT; }
            else if (c == y - 1) *b = PLANKS;
            else if (c < y + 3) *b = edge && !(i == 2 && j == 0 && c < y + 2) ? ((i % 4 == 0 && j % 4 == 0) ? WOOD : (c == y + 1 && (i == 2 || j == 2)) ? AIR : PLANKS) : AIR;
            else if (c == y + 3) *b = BRICK;
            else if (c == y + 4) *b = edge ? AIR : BRICK;
            else *b = AIR;
        }
        world[hx + 3][y][hz + 3] = LAMP;
    }
    relight();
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
        if ((b & PAD_SELECT) && (p->ground || water)) { p->vy = water ? 24 : 60; if (!water) play(S_JUMP); }
        if (jump == 60) p->vy = 60;
        p->vy -= water ? 3 : 6;
        if (p->vy < (water ? -16 : -90)) p->vy = water ? -16 : -90;
    }
    p->ground = 0;
    if (!hits(p->x, p->y + p->vy, p->z)) p->y += p->vy;
    else { if (p->vy < 0) { p->ground = 1; if (!hits(p->x, p->y / B * B, p->z)) p->y = p->y / B * B; } p->vy = 0; }
    if (p->y > (WY + 2) * B) p->y = (WY + 2) * B;
    if (hit & PAD_R2) p->sel = p->sel == BRICK ? LAMP : p->sel == LAMP ? 1 : p->sel + 1;
    if (hit & PAD_L2) p->sel = p->sel == LAMP ? BRICK : p->sel == 1 ? LAMP : p->sel - 1;
    if (p->inv) p->inv--;
    if (p->swing) p->swing--;
    if (hit & PAD_R1) {
        p->swing = 8;
        for (int i = 0; i < NMOB; i++) {
            Animal *m = &an[i]; int ex = m->x - p->x, ez = m->z - p->z;
            if (m->hp && (ex * sn + ez * cs) >> 12 > 0 && ex * ex + ez * ez < 420 * 420) {
                m->hp--; m->x += sn >> 5; m->z += cs >> 5; play(S_HURT);
                burst(m->x / B, m->y / B, m->z / B, m->sheep == 2 ? LEAVES : FLOWER);
                return;
            }
        }
    }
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
        if (world[p->tx][p->ty][p->tz] == GEM) { gems++; play(S_GEM); } else play(S_BREAK);
        world[p->tx][p->ty][p->tz] = AIR; relight();
    } else if (p->hit && (hit & PAD_L1) && p->px >= 0) {
        uint8_t *c = &world[p->px][p->py][p->pz], old = *c;
        *c = p->sel;
        for (int i = 0; i < nplayers; i++) if (hits(pl[i].x, pl[i].y, pl[i].z)) *c = old;
        if (*c != old) { play(S_PUT); relight(); }
    }
}
static void update_world(void) {
    static const int ddx[4] = {0,1,0,-1}, ddz[4] = {1,0,-1,0};
    for (int i = 0; i < NMOB; i++) {
        Animal *a = &an[i];
        if (a->sheep == 2) {
            if (!night) { a->hp = 0; a->t = 60 + rnd(200); continue; }
            Player *p = &pl[nplayers == 2 ? i & 1 : 0];
            if (!a->hp) {
                if (--a->t > 0) continue;
                int x = p->x / B + rnd(17) - 8, z = p->z / B + rnd(17) - 8;
                if (x > 1 && z > 1 && x < WX - 2 && z < WZ - 2 && (x - p->x / B) * (x - p->x / B) + (z - p->z / B) * (z - p->z / B) > 20 && !lm[x][surface(x, z) % WY][z]) { a->x = x * B + 128; a->z = z * B + 128; a->y = surface(x, z) * B; a->hp = 3; }
                a->t = 90; continue;
            }
            int ex = p->x - a->x, ez = p->z - a->z;
            if (state == 1) {
                int ax = ex > 0 ? 7 : -7, az = ez > 0 ? 7 : -7;
                if ((ex > 90 || ex < -90) && !solid(get((a->x + ax * 12) / B, a->y / B + 1, a->z / B))) a->x += ax;
                if ((ez > 90 || ez < -90) && !solid(get(a->x / B, a->y / B + 1, (a->z + az * 12) / B))) a->z += az;
                a->dir = (ex < 0 ? -ex : ex) > (ez < 0 ? -ez : ez) ? (ex > 0 ? 1 : 3) : (ez > 0 ? 0 : 2);
                if (!p->inv && ex * ex + ez * ez < 190 * 190 && p->y - a->y < B * 2 && a->y - p->y < B * 2) {
                    p->hp--; p->inv = 30; play(S_HURT);
                    if (p->hp <= 0) { p->hp = 8; p->x = 23 * B + 128; p->z = 23 * B + 128; p->y = surface(23, 23) * B; }
                }
            }
            int h = surface(a->x / B, a->z / B) * B;
            a->y += h > a->y ? 32 : h < a->y ? -32 : 0;
            continue;
        }
        if (!a->hp) continue;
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
        int d = otz_of((z[i] + z[i | k]) >> 1) - 12;
        addPrim(ot + (d < 4 ? 4 : d), l);
    }
}
static const uint8_t pc[13][3] = {{0,0,0},{80,165,55},{130,92,60},{125,125,130},{215,200,135},{105,78,45},{42,112,38},{175,135,82},{160,75,62},{45,105,205},{230,50,60},{250,200,90},{60,240,250}};
static void quad(V3 a, V3 b, V3 c, V3 d, int id, int sh, int fog) {
    int32_t s[4]; int z[4];
    if (!project(a, &s[0], &z[0]) || !project(b, &s[1], &z[1]) || !project(c, &s[2], &z[2]) || !project(d, &s[3], &z[3]) || offscreen((int16_t *)s, 4)) return;
    POLY_F4 *q = alloc(sizeof(POLY_F4)); if (!q) return;
    setPolyF4(q);
    *(int32_t *)&q->x0 = s[0]; *(int32_t *)&q->x1 = s[1]; *(int32_t *)&q->x2 = s[2]; *(int32_t *)&q->x3 = s[3];
    int l = sh * light >> 7, R = pc[id][0] * l >> 7, G = pc[id][1] * l >> 7, Bl = pc[id][2] * l >> 7;
    setRGB0(q, R + ((fogr - R) * fog >> 8), G + ((fogg - G) * fog >> 8), Bl + ((fogb - Bl) * fog >> 8));
    addPrim(ot + otz_of((z[0] + z[1] + z[2] + z[3]) >> 2), q);
}
/* columna simplificada: tapa y las dos paredes que miran a la camara */
static void column(int x, int z, int y, int low, int id, int idw, int fog) {
    int X = x * B, Z = z * B, Y = (y + 1) * B - (id == WATER ? 40 : 0);
    int zf = camz < Z ? Z : Z + B, xf = camx < X ? X : X + B;
    if (camy > Y) quad((V3){X, Y, Z + B}, (V3){X + B, Y, Z + B}, (V3){X, Y, Z}, (V3){X + B, Y, Z}, id, 128, fog);
    if (id == WATER) return;
    int nz = camz < Z ? z - 1 : z + 1, nx = camx < X ? x - 1 : x + 1;
    int a = low >= 0 ? low : nz >= 0 && nz < WZ ? hg_[x][nz] : y - 1, b = low >= 0 ? low : nx >= 0 && nx < WX ? hg_[nx][z] : y - 1;
    if ((camz < Z || camz > Z + B) && a < y) quad((V3){X, Y, zf}, (V3){X + B, Y, zf}, (V3){X, (a + 1) * B, zf}, (V3){X + B, (a + 1) * B, zf}, idw, 104, fog);
    if ((camx < X || camx > X + B) && b < y) quad((V3){xf, Y, Z}, (V3){xf, Y, Z + B}, (V3){xf, (b + 1) * B, Z}, (V3){xf, (b + 1) * B, Z + B}, idw, 84, fog);
}
static void far_column(int x, int z, int near, int far) {
    int dx = x * B + 128 - camx, dz = z * B + 128 - camz;
    int z1 = (dx * csy + dz * ccy) >> 12, side = (dx * ccy - dz * csy) >> 12;
    if (z1 < 0 || (side < 0 ? -side : side) > z1 + 600) return;
    int ax = dx < 0 ? -dx : dx, az = dz < 0 ? -dz : dz, d = ax > az ? ax + az * 3 / 8 : az + ax * 3 / 8;
    int fog = (d - near * B) * 190 / ((far - near) * B);
    fog = fog < 0 ? 0 : fog > 200 ? 200 : fog;
    int g = hg_[x][z], t = hi_[x][z], id = world[x][g][z];
    column(x, z, g, -1, id, id == GRASS ? DIRT : id, fog);
    if (t > g) { int u = world[x][t][z]; column(x, z, t, u == LEAVES ? t - 2 : g, u, u, fog); }
}
static void scene(int view, int top, int h) {
    Player *p = &pl[view];
    gte_SetGeomOffset(160, top + h / 2); ofy = top + h / 2;
    if (state == 0) {
        int a = ticks * 4;
        camera(24 * B - (isin(a) * 2400 >> 12), 15 * B, 24 * B - (icos(a) * 2400 >> 12), a, 420);
    } else camera(p->x, p->y + 400, p->z, p->yaw, p->pitch);
    int R = state == 0 ? 7 : nplayers == 2 ? 5 : 7;
    int cx = state == 0 ? 24 : p->x / B, cz = state == 0 ? 24 : p->z / B;
    int F = state == 0 ? 20 : nplayers == 2 ? 11 : 19;
    for (int x = cx - F; x <= cx + F; x++) for (int z = cz - F; z <= cz + F; z++) {
        if (x < 0 || z < 0 || x >= WX || z >= WZ) continue;
        int d2 = (x - cx) * (x - cx) + (z - cz) * (z - cz);
        if (d2 > R * R + R) { if (d2 <= F * F) far_column(x, z, R, F); continue; }
        for (int y = 0; y < WY; y++) if (world[x][y][z] && !(solid(get(x, y + 1, z)) && solid(get(x - 1, y, z)) && solid(get(x + 1, y, z)) && solid(get(x, y, z - 1)) && solid(get(x, y, z + 1)) && solid(get(x, y - 1, z)))) block(x, y, z, world[x][y][z]);
    }
    if (state && p->hit) outline(p->tx, p->ty, p->tz);
    /* nubes, sol, luna y estrellas */
    for (int i = 0; i < 6; i++) {
        int32_t q[4]; int z, ok = 1, X = (i * 2900 + ticks * 4) % 16000 - 2000, Z = (i * 4700) % 12000;
        for (int k = 0; k < 4; k++) ok &= project((V3){X + (k & 1) * 1500, 24 * B, Z + (k >> 1) * 800}, &q[k], &z);
        if (!ok || offscreen((int16_t *)q, 4)) continue;
        POLY_F4 *c = alloc(sizeof(POLY_F4)); if (!c) break;
        setPolyF4(c); *(int32_t *)&c->x0 = q[0]; *(int32_t *)&c->x1 = q[1]; *(int32_t *)&c->x2 = q[2]; *(int32_t *)&c->x3 = q[3];
        setRGB0(c, light + 100, light + 100, light + 120); addPrim(ot + OTN - 3, c);
    }
    for (int i = night ? 24 : 0; i >= 0; i--) {
        int a = i ? i * 733 : 500, up = i ? 800 + (i * 977) % 2400 : 1500; int32_t q; int z;
        if (!project((V3){camx + (isin(a) * 3000 >> 12), camy + up, camz + (icos(a) * 3000 >> 12)}, &q, &z)) continue;
        int sx = (int16_t)q, sy = q >> 16, d = i ? 2 : 18;
        if (sx >= 0 && sx < 320 - d && sy >= top && sy < top + h - d) rect(OTN - 2, sx, sy, d, d, 255, night ? 255 : 230, night ? 240 : 100, 0);
    }
    for (int i = 0; i < NMOB; i++) {
        Animal *a = &an[i];
        if (!a->hp) continue;
        if (a->sheep == 2) {
            int fx = a->dir == 1 ? 1 : a->dir == 3 ? -1 : 0, fz = fx ? 0 : a->dir == 2 ? -1 : 1;
            box(a->x - 30, a->y, a->z, 25, 150, 25, 50, 50, 130); box(a->x + 30, a->y, a->z, 25, 150, 25, 50, 50, 130);
            box(a->x, a->y + 150, a->z, 60, 150, 50, 40, 140, 130);
            box(a->x + fx * 100, a->y + 240, a->z + fz * 100, fx ? 80 : 60, 35, fz ? 80 : 60, 90, 170, 90);
            box(a->x, a->y + 300, a->z, 60, 110, 60, 90, 180, 80);
            box(a->x + fx * 62, a->y + 345, a->z + fz * 62, 22, 22, 22, 230, 30, 30);
            continue;
        }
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
    for (int i = 0; i < 32; i++) {
        int32_t s; int z;
        if (!pt[i].life || !project((V3){pt[i].x, pt[i].y, pt[i].z}, &s, &z)) continue;
        int sx = (int16_t)s, sy = s >> 16;
        if (sx >= 0 && sx < 316 && sy >= top && sy < top + h - 4)
            rect(otz_of(z), sx, sy, 4, 4, pc[pt[i].c][0], pc[pt[i].c][1], pc[pt[i].c][2], 0);
    }
}
static void hud(int view, int top, int h) {
    static const char *names[12] = {"", "CESPED", "TIERRA", "PIEDRA", "ARENA", "MADERA", "HOJAS", "TABLONES", "LADRILLO", "", "", "LAMPARA"};
    Player *p = &pl[view];
    int cy = top + h / 2, by = top + h - 22;
    rect(0, 156, cy, 9, 1, 255, 255, 255, 0); rect(0, 160, cy - 4, 1, 9, 255, 255, 255, 0);
    text(names[p->sel], 160, by - 11, 1, 128, 128, 128);
    for (int k = 0; k < p->hp; k++) { rect(1, 8 + k * 11, top + 8, 8, 7, 230, 40, 60, 0); rect(0, 9 + k * 11, top + 9, 2, 2, 255, 180, 190, 0); }
    char gs[] = "CRISTALES 0 DE 8"; gs[10] = '0' + (gems > 8 ? 8 : gems);
    text(gems >= 8 ? "VICTORIA" : gs, 258, top + 8, 1, 70, 128, 128);
    for (int k = 0; k < 9; k++) {
        int i = k < 8 ? k + 1 : LAMP, x = 70 + k * 20;
        POLY_FT4 *q = alloc(sizeof(POLY_FT4)); if (!q) return;
        int u = (i == GRASS ? 1 : i) * 16;
        setPolyFT4(q); setXYWH(q, x + 2, by + 2, 16, 16); setUVWH(q, u, 0, 15, 15);
        q->tpage = tpg; q->clut = 0; setRGB0(q, 128, 128, 128); addPrim(ot + 1, q);
        if (i == p->sel) rect(2, x, by, 20, 20, 255, 255, 255, 0);
        else rect(2, x + 1, by + 1, 18, 18, 30, 30, 30, 0);
    }
    /* bloque en la mano: cubo falso en primera persona */
    int bob = (isin(p->walk) * 3 >> 12) + p->swing * 3, s = h == 240 ? 36 : 24, x = 320 - s * 2, y = top + h - s - 4 + bob;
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
    sounds();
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
        night = day < 1200;

        {
            int dusk = 70 - (day > 2048 ? day - 2048 : 2048 - day) / 24; if (dusk < 0) dusk = 0;
            fogr = 30 + (150 * day >> 12) + dusk * 2; if (fogr > 255) fogr = 255;
            fogg = 30 + (190 * day >> 12) + dusk / 2; fogb = 60 + (190 * day >> 12);
        }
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
            POLY_G4 *sk = alloc(sizeof(POLY_G4));
            if (sk) {
                setPolyG4(sk); int hz = h / 2 - (ccp > 300 ? csp * 160 / ccp : 0); hz = hz < 8 ? 8 : hz > h ? h : hz;
                setXYWH(sk, 0, top, 320, hz);
                rect(OTN - 1, 0, top + hz, 320, h - hz, fogr, fogg, fogb, 0);
                int R = 12 + (60 * day >> 12), G = 14 + (120 * day >> 12), Bl = 40 + (190 * day >> 12);
                setRGB0(sk, R, G, Bl); setRGB1(sk, R, G, Bl); setRGB2(sk, fogr, fogg, fogb); setRGB3(sk, fogr, fogg, fogb); addPrim(ot + OTN - 1, sk);
            }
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
