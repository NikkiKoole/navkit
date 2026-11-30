// widetrack_draw.c - placeholder drawing for the 2-wide track spike (entities/widetrack.h)
//
// Track pieces use the wtrack_* tiles where they exist (straights, radius-1 corners); the rest
// is placeholder: coloured cells, lines and rectangles. The two places art goes:
//   WtDrawPiece - one track piece. A straight is a 1x2 tile across the line, a curve of radius R
//                 a (R+1)x(R+1) block of the cells WideTrackPieceCells gives; dir / turn say
//                 how to rotate and flip it.
//   WtDrawCar   - one car body from the car-frame-2x2 tiles: centre and size in cells, heading
//                 in radians (0 = east).
// Only the viewed level is drawn.
#include "../entities/widetrack.h"

#define WT_BALLAST   (Color){ 120, 108, 96, 150 }
#define WT_SLEEPER   (Color){ 92, 64, 40, 255 }
#define WT_RAIL      (Color){ 200, 205, 215, 255 }
#define WT_CAR_FILL  (Color){ 196, 72, 48, 255 }
#define WT_PLATFORM  (Color){ 200, 196, 180, 110 }   // a stop's platform cells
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
static bool WtDrawPieceTile(const WtPiece* p, const int16_t* xs, const int16_t* ys, int n, Color tint) {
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
        // a crossing: this piece's half of wtrack_nesw (its column / row of the 2x2 block)
        src = SpriteGetRect(p->crossing ? SPRITE_wtrack_nesw : ew ? SPRITE_wtrack_ew : SPRITE_wtrack_ns);
        int offX = p->crossing ? minX - p->crossX : (minX & 1), offY = p->crossing ? minY - p->crossY : (minY & 1);
        if (ew) { src.x += offX * 8; src.width = 8; dest = (Rectangle){ a.x, a.y, cell, 2 * cell }; }
        else    { src.y += offY * 8; src.height = 8; dest = (Rectangle){ a.x, a.y, 2 * cell, cell }; }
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
    DrawTexturePro(atlas, src, dest, (Vector2){ 0, 0 }, 0, tint);
    return true;
}

// One piece of line L (line = its index, or -1 for a route preview: no sleepers), tinted
static void WtDrawPieceOf(const WtLine* L, int line, const WtPiece* p, Color tint) {
    float cell = CELL_SIZE * zoom;
    int16_t xs[64], ys[64];
    int n = WideTrackPieceCells(p, xs, ys, 64);
    if (WtDrawPieceTile(p, xs, ys, n, tint)) return;
    for (int i = 0; i < n; i++) {
        Vector2 a = WtScreen(xs[i], ys[i]);
        DrawRectangle((int)a.x, (int)a.y, (int)ceilf(cell), (int)ceilf(cell), ColorTint(WT_BALLAST, tint));
    }
    float thick = fmaxf(1.0f, cell * 0.12f);
    for (float s = L->ptS[p->p0] + WT_SLEEPER_STEP * 0.5f; line >= 0 && s < L->ptS[p->p1]; s += WT_SLEEPER_STEP) {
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
                       WtScreen(L->ptX[k + 1] + side * nx, L->ptY[k + 1] + side * ny), thick, ColorTint(WT_RAIL, tint));
    }
}

static void WtDrawPiece(int line, const WtPiece* p) {
    WtDrawPieceOf(&wtLines[line], line, p, WHITE);
}

// The Wide track tool (input.c): the route being dragged, in the tiles, green when it can be laid
// (with its open ends marked), red with the reason when not
void DrawWideTrackRoute(const WtRoute* r) {
    if (!r->shape) {
        if (r->why[0]) {
            Vector2 m = GetMousePosition();
            DrawTextShadow(r->why, (int)m.x + 14, (int)m.y + 14, 14, (Color){ 255, 140, 120, 255 });
        }
        return;
    }
    Color tint = r->ok ? (Color){ 170, 255, 170, 210 } : (Color){ 255, 110, 100, 200 };
    for (int i = 0; i < r->shape->pieceCount; i++) WtDrawPieceOf(r->shape, -1, &r->shape->pieces[i], tint);
    Vector2 m = GetMousePosition();
    const char* say = !r->ok ? r->why : r->closes ? "closes the loop" : r->line >= 0 ? "extends the line" : NULL;
    if (say) DrawTextShadow(say, (int)m.x + 14, (int)m.y + 14, 14, r->ok ? (Color){ 190, 255, 190, 255 } : (Color){ 255, 140, 120, 255 });
}

// The Wide track tool's cursor: the grid corner a route starts or ends on; open line ends ringed
void DrawWideTrackCursor(int vx, int vy) {
    float cell = CELL_SIZE * zoom;
    Vector2 c = WtScreen((float)vx, (float)vy);
    float r = fmaxf(3.0f, cell * 0.22f);
    for (int li = 0; li < WT_MAX_LINES; li++) {   // every open end on this level
        const WtLine* L = &wtLines[li];
        if (!L->active || L->closed || L->z != currentViewZ || L->pieceCount == 0) continue;
        Vector2 a = WtScreen(L->pieces[0].x, L->pieces[0].y);
        Vector2 b = WtScreen(L->ptX[L->pointCount - 1], L->ptY[L->pointCount - 1]);
        DrawCircleLinesV(a, r * 1.3f, (Color){ 250, 220, 90, 220 });
        DrawCircleLinesV(b, r * 1.3f, (Color){ 250, 220, 90, 220 });
    }
    bool end = WideTrackOpenEndAt(vx, vy, currentViewZ);
    DrawCircleV(c, r, end ? (Color){ 250, 220, 90, 230 } : (Color){ 255, 255, 255, 200 });
}

void DrawWideTrack(void) {
    if (!WideTrackAny()) return;
    float cell = CELL_SIZE * zoom;
    for (int st = 0; st < WT_MAX_STOPS; st++) {
        if (!wtStops[st].active || wtLines[wtStops[st].line].z != currentViewZ) continue;
        int16_t px[64], py[64];
        int n = WideStopPlatform(st, px, py, 64);
        for (int i = 0; i < n; i++) {
            Vector2 a = WtScreen(px[i], py[i]);
            DrawRectangle((int)a.x, (int)a.y, (int)ceilf(cell), (int)ceilf(cell), WT_PLATFORM);
        }
    }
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

// One tile of a car, rotated with it: (u, v) cells forward / to the right of travel from the
// car's centre, lu x lv cells
static void WtCarTile(float cx, float cy, float heading, int sprite, float u, float v, float lu, float lv, Color tint) {
    float cell = CELL_SIZE * zoom;
    float ch = cosf(heading), sh = sinf(heading);
    Vector2 p = WtScreen(cx + ch * u - sh * v, cy + sh * u + ch * v);
    DrawTexturePro(atlas, SpriteGetRect(sprite), (Rectangle){ p.x, p.y, lu * cell, lv * cell },
                   (Vector2){ lu * cell * 0.5f, lv * cell * 0.5f }, heading * RAD2DEG, tint);
}

// A car from the car-frame-2x2 tiles (worksheet8x8.ase), facing the way the cart runs: a front
// column, one middle column per cell of length past two, a back column; left / right halves
// across. Tinted the car colour (the frames are white with a dark rim).
static void WtDrawCar(float cx, float cy, float heading, float length, float width, int dirSign) {
    if (dirSign < 0) heading += PI;
    int cols = (int)lroundf(length);
    if (cols < 2) cols = 2;
    float lu = length / cols, lv = width * 0.5f;
    for (int i = 0; i < cols; i++) {
        float u = length * 0.5f - lu * (i + 0.5f);   // i = 0 is the front column
        int left  = i == 0 ? SPRITE_car_frame_2x2_front_left  : i == cols - 1 ? SPRITE_car_frame_2x2_back_left  : SPRITE_car_frame_2x2_middle_left;
        int right = i == 0 ? SPRITE_car_frame_2x2_front_right : i == cols - 1 ? SPRITE_car_frame_2x2_back_right : SPRITE_car_frame_2x2_middle_right;
        WtCarTile(cx, cy, heading, left,  u, -lv * 0.5f, lu, lv, WT_CAR_FILL);   // left = -v: the sprite's top row at heading 0
        WtCarTile(cx, cy, heading, right, u,  lv * 0.5f, lu, lv, WT_CAR_FILL);
    }
}

// A rider on its seat: the head as DrawMovers draws it (face, light), drawn after the cart
static void WtDrawRider(int mi) {
    const Mover* m = &movers[mi];
    float size = CELL_SIZE * zoom * MOVER_SIZE;
    float sx = offset.x + m->x * zoom, sy = offset.y + m->y * zoom;
    Color col = MultiplyColor(WHITE, GetLightColor((int)(m->x / CELL_SIZE), (int)(m->y / CELL_SIZE), (int)m->z, forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay)));
    Rectangle dest = { sx - size * 0.5f, sy - size * 0.5f, size, size };
    if (moverFaces) DrawMoverFace(dest, MoverFaceView(mi, m), MoverMouth(mi, m), col);
    else DrawTexturePro(atlas, SpriteGetRect(SPRITE_head), dest, (Vector2){ 0, 0 }, 0, col);
    DrawCarriedItem(m, sx, sy, currentViewZ, forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));   // a hauler's load
}

void DrawWideCarts(void) {
    int seats = WideCarSeats();
    float cell = CELL_SIZE * zoom;
    for (int i = 0; i < WT_MAX_CARTS; i++) {
        const WtCart* c = &wtCarts[i];
        if (!c->active || wtLines[c->line].z != currentViewZ) continue;
        for (int k = 0; k < c->cars; k++) {
            float cx, cy, h;
            WideCarPose(i, k, &cx, &cy, &h);
            WtDrawCar(cx, cy, h, wideCarLength, wideCarWidth, c->dirSign);
            float face = c->dirSign < 0 ? h + PI : h;   // seats face the way the cart runs
            int cols = (int)lroundf(wideCarLength);
            if (cols < 2) cols = 2;
            float lu = wideCarLength / cols, lv = wideCarWidth * 0.5f;
            for (int s = 0; s < seats; s++) {
                float sx, sy, sh;
                WideSeatPose(i, k, s, &sx, &sy, &sh);
                Vector2 p = WtScreen(sx, sy);
                DrawTexturePro(atlas, SpriteGetRect(SPRITE_car_seat), (Rectangle){ p.x, p.y, lu * cell, lv * cell },
                               (Vector2){ lu * cell * 0.5f, lv * cell * 0.5f }, face * RAD2DEG, WHITE);
            }
            for (int s = 0; s < seats; s++)
                if (c->seat[k][s] >= 0) WtDrawRider(c->seat[k][s]);
        }
    }
}
