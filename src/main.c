/*
 * NumGTA : Chinatown Wars — Jeu 2.5D vue du dessus natif en C pour NumWorks
 * - Carte complete de Liberty City (Algonquin, Chinatown, Broker, Dukes, Bohan, Aeroport, 4 Ponts)
 * - Conduite arcade fluide, vol de voitures, circulation, police LCPD (1-5 etoiles)
 * - 3 missions Chinatown Wars + GPS + Mini-carte temps reel
 */

#include <eadk.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "map_liberty.h"

const char eadk_app_name[] __attribute__((section(".rodata.eadk_app_name"))) = "NumGTA CW";
const uint32_t eadk_api_level __attribute__((section(".rodata.eadk_api_level"))) = 0;

/* Framebuffer 320x216 (138 Ko RAM) -> zero scintillement, 60 FPS */
#define VIEW_W 320
#define VIEW_H 216
static uint16_t fb[VIEW_W * VIEW_H];

/* Palette RGB565 */
#define C_WATER   0x1A96
#define C_WATER2  0x2338
#define C_GRASS   0x2C64
#define C_SAND    0xDE6C
#define C_ROAD    0x31A6
#define C_LINE    0xFD80
#define C_BRIDGE  0x5AEB
#define C_RUNWAY  0x2104
#define C_SHADOW  0x1082
#define C_GRAY_T  0x9492
#define C_GRAY_W  0x528A
#define C_RED_T   0xB186
#define C_RED_W   0x6882
#define C_BLUE_T  0x4B95
#define C_BLUE_W  0x29CC
#define C_GOLD_T  0xFEA0
#define C_GOLD_W  0x9B40
#define C_HUD     0x0861
#define C_WHITE   0xFFFF
#define C_YELLOW  0xFFE0
#define C_RED     0xF800
#define C_BLUE    0x001F
#define C_GREEN   0x3FE6

typedef struct {
    float x, y, ang, spd;
    uint16_t color;
    bool is_police;
    bool active;
} car_t;

#define MAX_CARS 16
static car_t cars[MAX_CARS];

static float px, py, pang;
static int in_car = -1;
static int wanted = 0;
static int mission = 0; /* 0: Oncle Kenny, 1: Fuite LCPD Algonquin, 2: Livraison Bohan, 3: Libre */
static int cash = 250;
static uint32_t frame_tick = 0;

typedef struct { const char *name; float gx, gy; int reward; } mission_t;
static const mission_t MISSIONS[3] = {
    {"M1: Resto Oncle Kenny (Broker)", 73.0f * TILE_SZ, 90.0f * TILE_SZ, 500},
    {"M2: Planque Chinatown (Algonquin)", 34.0f * TILE_SZ, 96.0f * TILE_SZ, 1200},
    {"M3: Livraison Triades (Bohan)", 86.0f * TILE_SZ, 28.0f * TILE_SZ, 2500},
};

static inline void put_px(int x, int y, uint16_t c) {
    if ((unsigned)x < VIEW_W && (unsigned)y < VIEW_H) fb[y * VIEW_W + x] = c;
}

static void fill_box(int x0, int y0, int w, int h, uint16_t c) {
    int x1 = x0 + w, y1 = y0 + h;
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 > VIEW_W) x1 = VIEW_W; if (y1 > VIEW_H) y1 = VIEW_H;
    for (int y = y0; y < y1; y++) {
        uint16_t *row = fb + y * VIEW_W;
        for (int x = x0; x < x1; x++) row[x] = c;
    }
}

/* Dessine un sprite de voiture oriente (carrosserie + pare-brise + gyrophare) */
static void draw_car(const car_t *c, int camx, int camy) {
    float ca = cosf(c->ang), sa = sinf(c->ang);
    int sx = (int)c->x - camx, sy = (int)c->y - camy;
    if (sx < -24 || sx > VIEW_W + 24 || sy < -24 || sy > VIEW_H + 24) return;
    for (int ly = -5; ly <= 5; ly++) {
        for (int lx = -9; lx <= 9; lx++) {
            int rx = sx + (int)(lx * ca - ly * sa);
            int ry = sy + (int)(lx * sa + ly * ca);
            uint16_t col = c->color;
            if (lx >= 2 && lx <= 5 && ly >= -3 && ly <= 3) col = 0x2189; /* Pare-brise */
            else if (lx == 9 && (ly == -4 || ly == 4)) col = C_YELLOW;   /* Phares */
            else if (c->is_police && lx >= -1 && lx <= 1 && ly >= -2 && ly <= 2) {
                col = ((frame_tick >> 3) & 1) ? C_RED : C_BLUE;          /* Gyrophare */
            }
            put_px(rx, ry, col);
        }
    }
}

static void init_world(void) {
    build_liberty_city();
    /* Spawn Huang Lee sur le pont de Broker */
    px = 78.0f * TILE_SZ + 12.0f;
    py = 96.0f * TILE_SZ + 12.0f;
    pang = 0.0f;
    in_car = -1;

    /* Spawn voitures sur les routes de Liberty City */
    const uint16_t palette[6] = {0xD8A2, 0x2B9D, 0xFEA0, 0x3D46, 0xE71C, 0xB239};
    const float spawns[16][2] = {
        {78, 94}, {66, 82}, {90, 68}, {78, 56}, {55, 96},
        {44, 96}, {34, 82}, {24, 66}, {16, 48}, {34, 32},
        {55, 68}, {55, 28}, {70, 28}, {86, 16}, {78, 44}, {90, 96}
    };
    for (int i = 0; i < MAX_CARS; i++) {
        cars[i].x = spawns[i][0] * TILE_SZ + 12.0f;
        cars[i].y = spawns[i][1] * TILE_SZ + 12.0f;
        cars[i].ang = 0.0f;
        cars[i].spd = 0.0f;
        cars[i].is_police = (i >= 12);
        cars[i].color = cars[i].is_police ? 0xFFFF : palette[i % 6];
        cars[i].active = true;
    }
}

static void render_scene(int camx, int camy) {
    int tx0 = camx / TILE_SZ - 1, ty0 = camy / TILE_SZ - 1;
    int tx1 = (camx + VIEW_W) / TILE_SZ + 1, ty1 = (camy + VIEW_H) / TILE_SZ + 1;

    for (int ty = ty0; ty <= ty1; ty++) {
        for (int tx = tx0; tx <= tx1; tx++) {
            uint8_t t = (tx >= 0 && ty >= 0 && tx < MAP_W && ty < MAP_H) ? lc_map[ty][tx] : T_WATER;
            int sx = tx * TILE_SZ - camx, sy = ty * TILE_SZ - camy;

            if (t == T_WATER) {
                uint16_t wc = (((tx + ty + (frame_tick >> 4)) & 3) == 0) ? C_WATER2 : C_WATER;
                fill_box(sx, sy, TILE_SZ, TILE_SZ, wc);
            } else if (t == T_GRASS) {
                fill_box(sx, sy, TILE_SZ, TILE_SZ, C_GRASS);
            } else if (t == T_SAND) {
                fill_box(sx, sy, TILE_SZ, TILE_SZ, C_SAND);
            } else if (t == T_ROAD_H || t == T_ROAD_V || t == T_ROAD_X) {
                fill_box(sx, sy, TILE_SZ, TILE_SZ, C_ROAD);
                if (t == T_ROAD_H) fill_box(sx + 6, sy + 11, 12, 2, C_LINE);
                if (t == T_ROAD_V) fill_box(sx + 11, sy + 6, 2, 12, C_LINE);
            } else if (t == T_BRIDGE) {
                fill_box(sx, sy, TILE_SZ, TILE_SZ, C_BRIDGE);
                fill_box(sx, sy, TILE_SZ, 2, C_GRAY_T);
                fill_box(sx, sy + TILE_SZ - 2, TILE_SZ, 2, C_GRAY_T);
            } else if (t == T_RUNWAY) {
                fill_box(sx, sy, TILE_SZ, TILE_SZ, C_RUNWAY);
                fill_box(sx + 10, sy + 4, 4, 14, C_WHITE);
            } else {
                /* Batiment 2.5D : ombre + mur + toit decale */
                uint16_t top = C_GRAY_T, wall = C_GRAY_W;
                if (t == T_BLDG_RED) { top = C_RED_T; wall = C_RED_W; }
                else if (t == T_BLDG_BLUE) { top = C_BLUE_T; wall = C_BLUE_W; }
                else if (t == T_BLDG_GOLD) { top = C_GOLD_T; wall = C_GOLD_W; }
                fill_box(sx + 3, sy + 3, TILE_SZ, TILE_SZ, C_SHADOW);
                fill_box(sx, sy, TILE_SZ, TILE_SZ, wall);
                fill_box(sx - 2, sy - 4, TILE_SZ, TILE_SZ - 2, top);
            }
        }
    }

    /* Marqueur de mission jaune clignotant */
    if (mission < 3) {
        int mx = (int)MISSIONS[mission].gx - camx;
        int my = (int)MISSIONS[mission].gy - camy;
        uint16_t mc = ((frame_tick >> 3) & 1) ? C_YELLOW : C_RED;
        fill_box(mx - 6, my - 6, 12, 12, mc);
    }

    /* Voitures */
    for (int i = 0; i < MAX_CARS; i++) {
        if (cars[i].active) draw_car(&cars[i], camx, camy);
    }

    /* Joueur a pied (Huang Lee) */
    if (in_car < 0) {
        int sx = (int)px - camx, sy = (int)py - camy;
        fill_box(sx - 3, sy - 3, 7, 7, 0xFBE0);
        fill_box(sx - 2, sy - 2, 5, 5, 0x2104);
    }

    /* Mini-carte Liberty City (en bas a droite : 64x64) */
    int mmx = VIEW_W - 68, mmy = VIEW_H - 68;
    fill_box(mmx - 2, mmy - 2, 68, 68, 0x0000);
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 64; x++) {
            uint8_t t = lc_map[y * 2][x * 2];
            uint16_t c = (t == T_WATER) ? C_WATER : (t == T_ROAD_H || t == T_ROAD_V || t == T_ROAD_X || t == T_BRIDGE) ? C_ROAD : C_GRASS;
            if (t >= T_BLDG_GRAY) c = C_GRAY_T;
            put_px(mmx + x, mmy + y, c);
        }
    }
    if (mission < 3) {
        fill_box(mmx + (int)(MISSIONS[mission].gx / (TILE_SZ * 2)) - 1,
                 mmy + (int)(MISSIONS[mission].gy / (TILE_SZ * 2)) - 1, 3, 3, C_YELLOW);
    }
    fill_box(mmx + (int)(px / (TILE_SZ * 2)) - 1, mmy + (int)(py / (TILE_SZ * 2)) - 1, 3, 3, C_GREEN);

    eadk_display_push_rect((eadk_rect_t){0, 24, VIEW_W, VIEW_H}, fb);
}

static void draw_hud(void) {
    eadk_display_push_rect_uniform((eadk_rect_t){0, 0, 320, 24}, C_HUD);
    const char *mtxt = (mission < 3) ? MISSIONS[mission].name : "Liberty City - Mode Libre";
    eadk_display_draw_string(mtxt, (eadk_point_t){4, 4}, false, C_YELLOW, C_HUD);
    char stars[8] = "     ";
    for (int i = 0; i < wanted && i < 5; i++) stars[i] = '*';
    eadk_display_draw_string(stars, (eadk_point_t){275, 4}, false, C_RED, C_HUD);
}

int main(int argc, char *argv[]) {
    (void)argc; (void)argv;
    init_world();
    draw_hud();

    eadk_keyboard_state_t prev = eadk_keyboard_scan();
    while (true) {
        eadk_keyboard_state_t k = eadk_keyboard_scan();
        if (eadk_keyboard_key_down(k, eadk_key_back) && !eadk_keyboard_key_down(prev, eadk_key_back)) break;

        /* Entrer / Sortir d'une voiture (OK) */
        if (eadk_keyboard_key_down(k, eadk_key_ok) && !eadk_keyboard_key_down(prev, eadk_key_ok)) {
            if (in_car >= 0) {
                px = cars[in_car].x + 14.0f;
                py = cars[in_car].y;
                cars[in_car].spd *= 0.2f;
                in_car = -1;
            } else {
                int best = -1; float bd = 34.0f * 34.0f;
                for (int i = 0; i < MAX_CARS; i++) {
                    float dx = cars[i].x - px, dy = cars[i].y - py;
                    float d2 = dx * dx + dy * dy;
                    if (d2 < bd) { bd = d2; best = i; }
                }
                if (best >= 0) {
                    in_car = best;
                    if (cars[best].is_police && wanted < 2) { wanted = 2; draw_hud(); }
                }
            }
        }

        if (in_car >= 0) {
            car_t *c = &cars[in_car];
            if (eadk_keyboard_key_down(k, eadk_key_up)) c->spd += 0.25f;
            else if (eadk_keyboard_key_down(k, eadk_key_down)) c->spd -= 0.22f;
            else c->spd *= 0.94f;
            if (c->spd > 5.2f) c->spd = 5.2f;
            if (c->spd < -2.2f) c->spd = -2.2f;
            float turn = (c->spd >= 0 ? 0.08f : -0.08f) * (fabsf(c->spd) > 0.3f ? 1.0f : 0.0f);
            if (eadk_keyboard_key_down(k, eadk_key_left)) c->ang -= turn;
            if (eadk_keyboard_key_down(k, eadk_key_right)) c->ang += turn;

            float nx = c->x + cosf(c->ang) * c->spd;
            float ny = c->y + sinf(c->ang) * c->spd;
            if (!is_solid_tile((int)(nx / TILE_SZ), (int)(c->y / TILE_SZ))) c->x = nx; else c->spd *= -0.3f;
            if (!is_solid_tile((int)(c->x / TILE_SZ), (int)(ny / TILE_SZ))) c->y = ny; else c->spd *= -0.3f;
            px = c->x; py = c->y;
        } else {
            float vx = 0, vy = 0;
            if (eadk_keyboard_key_down(k, eadk_key_up)) vy -= 2.2f;
            if (eadk_keyboard_key_down(k, eadk_key_down)) vy += 2.2f;
            if (eadk_keyboard_key_down(k, eadk_key_left)) vx -= 2.2f;
            if (eadk_keyboard_key_down(k, eadk_key_right)) vx += 2.2f;
            if (!is_solid_tile((int)((px + vx) / TILE_SZ), (int)(py / TILE_SZ))) px += vx;
            if (!is_solid_tile((int)(px / TILE_SZ), (int)((py + vy) / TILE_SZ))) py += vy;
        }

        /* IA Police LCPD quand wanted > 0 */
        if (wanted > 0) {
            for (int i = 12; i < MAX_CARS; i++) {
                if (i == in_car) continue;
                float dx = px - cars[i].x, dy = py - cars[i].y;
                float d = sqrtf(dx * dx + dy * dy);
                if (d > 16.0f && d < 600.0f) {
                    cars[i].ang = atan2f(dy, dx);
                    float nx = cars[i].x + (dx / d) * 2.4f;
                    float ny = cars[i].y + (dy / d) * 2.4f;
                    if (!is_solid_tile((int)(nx / TILE_SZ), (int)(ny / TILE_SZ))) {
                        cars[i].x = nx; cars[i].y = ny;
                    }
                }
            }
        }

        /* Validation de mission */
        if (mission < 3) {
            float dx = px - MISSIONS[mission].gx, dy = py - MISSIONS[mission].gy;
            if (dx * dx + dy * dy < 32.0f * 32.0f) {
                cash += MISSIONS[mission].reward;
                mission++;
                wanted = (mission == 1) ? 2 : 0;
                draw_hud();
            }
        }

        int camx = (int)px - VIEW_W / 2;
        int camy = (int)py - VIEW_H / 2;
        render_scene(camx, camy);
        prev = k;
        frame_tick++;
        eadk_timing_msleep(16);
    }
    return 0;
}
