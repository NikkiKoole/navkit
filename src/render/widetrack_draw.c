// widetrack_draw.c - placeholder drawing for the 2-wide track spike (entities/widetrack.h)
//
// Track pieces use the wtrack_* tiles where they exist (straights, radius-1 corners); the rest
// is placeholder: coloured cells, lines and rectangles. The two places art goes:
//   WtDrawPiece - one track piece. A straight is a 1x2 tile across the line, a curve of radius R
//                 a (R+1)x(R+1) block of the cells WideTrackPieceCells gives; dir / turn say
//                 how to rotate and flip it.
//   WtDrawCar   - one car body: centre and size in cells, heading in radians (0 = east).
// Only the viewed level is drawn.
#include "../entities/widetrack.h"

#define WT_BALLAST   (Color){ 120, 108, 96, 150 }
#define WT_SLEEPER   (Color){ 92, 64, 40, 255 }
#define WT_RAIL      (Color){ 200, 205, 215, 255 }
#define WT_CAR_FILL  (Color){ 196, 72, 48, 255 }
#define WT_CAR_EDGE  (Color){ 60, 24, 16, 255 }
#define WT_CAR_NOSE  (Color){ 250, 220, 90, 255 }
#define WT_ENV_TOUCH (Color){ 240, 150, 40, 90 }    // a body corner clips the cell
#define WT_ENV_COVER (Color){ 230, 40, 40, 130 }    // a body covers the cell's centre
#define WT_RAIL_OFF  0.6f    // cells from the centre line to each rail
#define WT_SLEEPER_STEP 0.5f

static Vector2 WtScreen(float cx, float cy) {
    return (Vector2){ offset.x + cx * CELL_SIZE * zoom, offset.y + cy * CELL_SIZE * zoom };
}

// The side of a 2x2 block a heading leaves through, as a bit: N 1, E 2, S 4, W 8
static int WtSideBit(int heading) {
    static const int bit[4] = { 2, 4, 8, 1 };   // e, s, w, n
    return bit[heading & 3];
}

// The user's 16x16 tiles (wtrack_*): a straight (1 cell long, 2 across) takes the 8px half of
// wtrack_ns / wtrack_ew that matches its cell's parity, so a run repeats the tile seamlessly;
// a radius-1 corner is one whole tile, named after the two sides it joins. Curves of a bigger
// radius have no tile yet: false, and the placeholder draws them.
static bool WtDrawPieceTile(const WtPiece* p, const int16_t* xs, const int16_t* ys, int n) {
    if (n <= 0) return false;
    float cell = CELL_SIZE * zoom;
    int minX = xs[0], minY = ys[0];
    for (int i = 1; i < n; i++) {
        if (xs[i] < minX) minX = xs[i];
        if (ys[i] < minY) minY = ys[i];
    }
    Vector2 a = WtScreen(minX, minY);
    Rectangle src, dest;
    if (p->kind == WT_STRAIGHT) {
        bool ew = (p->dir & 1) == 0;
        src = SpriteGetRect(ew ? SPRITE_wtrack_ew : SPRITE_wtrack_ns);
        if (ew) { src.x += (minX & 1) * 8; src.width = 8; dest = (Rectangle){ a.x, a.y, cell, 2 * cell }; }
        else    { src.y += (minY & 1) * 8; src.height = 8; dest = (Rectangle){ a.x, a.y, 2 * cell, cell }; }
    } else {
        if (p->radius != 1) return false;
        int sides = WtSideBit(p->dir + 2) | WtSideBit(p->dir + p->turn + 4);   // came in, goes out
        int sprite;
        switch (sides) {
            case 1 | 2: sprite = SPRITE_wtrack_ne; break;
            case 4 | 2: sprite = SPRITE_wtrack_se; break;
            case 4 | 8: sprite = SPRITE_wtrack_sw; break;
            case 1 | 8: sprite = SPRITE_wtrack_nw; break;
            default: return false;
        }
        src = SpriteGetRect(sprite);
        dest = (Rectangle){ a.x, a.y, 2 * cell, 2 * cell };
    }
    DrawTexturePro(atlas, src, dest, (Vector2){ 0, 0 }, 0, WHITE);
    return true;
}

static void WtDrawPiece(int line, const WtPiece* p) {
    const WtLine* L = &wtLines[line];
    float cell = CELL_SIZE * zoom;
    int16_t xs[64], ys[64];
    int n = WideTrackPieceCells(p, xs, ys, 64);
    if (WtDrawPieceTile(p, xs, ys, n)) return;
    for (int i = 0; i < n; i++) {
        Vector2 a = WtScreen(xs[i], ys[i]);
        DrawRectangle((int)a.x, (int)a.y, (int)ceilf(cell), (int)ceilf(cell), WT_BALLAST);
    }
    float thick = fmaxf(1.0f, cell * 0.12f);
    for (float s = L->ptS[p->p0] + WT_SLEEPER_STEP * 0.5f; s < L->ptS[p->p1]; s += WT_SLEEPER_STEP) {
        float x, y, h;
        WideTrackPointAt(line, s, &x, &y, &h);
        float nx = -sinf(h), ny = cosf(h);
        DrawLineEx(WtScreen(x - nx * 0.85f, y - ny * 0.85f), WtScreen(x + nx * 0.85f, y + ny * 0.85f), thick * 1.5f, WT_SLEEPER);
    }
    for (int k = p->p0; k < p->p1; k++) {
        float dx = L->ptX[k + 1] - L->ptX[k], dy = L->ptY[k + 1] - L->ptY[k];
        float len = sqrtf(dx * dx + dy * dy);
        if (len <= 0.0f) continue;
        float nx = -dy / len * WT_RAIL_OFF, ny = dx / len * WT_RAIL_OFF;
        for (int side = -1; side <= 1; side += 2)
            DrawLineEx(WtScreen(L->ptX[k] + side * nx, L->ptY[k] + side * ny),
                       WtScreen(L->ptX[k + 1] + side * nx, L->ptY[k + 1] + side * ny), thick, WT_RAIL);
    }
}

void DrawWideTrack(void) {
    if (!WideTrackAny()) return;
    float cell = CELL_SIZE * zoom;
    for (int li = 0; li < WT_MAX_LINES; li++) {
        const WtLine* L = &wtLines[li];
        if (!L->active || L->z != currentViewZ) continue;
        for (int i = 0; i < L->pieceCount; i++) WtDrawPiece(li, &L->pieces[i]);
        if (wideTrackEnvelope) {
            const int16_t *xs, *ys;
            const uint8_t* off;
            int n = WideTrackEnvelopeCells(li, &xs, &ys, &off);
            for (int i = 0; i < n; i++) {
                if (!off[i]) continue;
                Vector2 a = WtScreen(xs[i], ys[i]);
                DrawRectangle((int)a.x, (int)a.y, (int)ceilf(cell), (int)ceilf(cell), off[i] == 2 ? WT_ENV_COVER : WT_ENV_TOUCH);
            }
        }
    }
}

static void WtDrawCar(float cx, float cy, float heading, float length, float width, bool lead, int dirSign) {
    float cell = CELL_SIZE * zoom;
    Vector2 c = WtScreen(cx, cy);
    float deg = heading * RAD2DEG;
    float edge = fmaxf(1.0f, cell * 0.1f);
    DrawRectanglePro((Rectangle){ c.x, c.y, length * cell, width * cell },
                     (Vector2){ length * cell * 0.5f, width * cell * 0.5f }, deg, WT_CAR_EDGE);
    float il = length * cell - 2 * edge, iw = width * cell - 2 * edge;
    DrawRectanglePro((Rectangle){ c.x, c.y, il, iw }, (Vector2){ il * 0.5f, iw * 0.5f }, deg, WT_CAR_FILL);
    if (!lead) return;
    // the nose: a triangle at the end that runs first
    float hx = cosf(heading) * dirSign, hy = sinf(heading) * dirSign, nx = -hy, ny = hx;
    float tip = length * 0.5f - 0.15f, base = length * 0.5f - 0.9f, half = width * 0.3f;
    Vector2 t = WtScreen(cx + hx * tip, cy + hy * tip);
    Vector2 b1 = WtScreen(cx + hx * base + nx * half, cy + hy * base + ny * half);
    Vector2 b2 = WtScreen(cx + hx * base - nx * half, cy + hy * base - ny * half);
    DrawTriangle(t, b1, b2, WT_CAR_NOSE);   // raylib draws one winding only: try both
    DrawTriangle(t, b2, b1, WT_CAR_NOSE);
}

void DrawWideCarts(void) {
    for (int i = 0; i < WT_MAX_CARTS; i++) {
        const WtCart* c = &wtCarts[i];
        if (!c->active || wtLines[c->line].z != currentViewZ) continue;
        for (int k = 0; k < c->cars; k++) {
            float cx, cy, h;
            WideCarPose(i, k, &cx, &cy, &h);
            WtDrawCar(cx, cy, h, wideCarLength, wideCarWidth, k == 0, c->dirSign);
        }
    }
}
