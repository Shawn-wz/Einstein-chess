#include "gui_crystal.h"

#include <raymath.h>
#include <rlgl.h>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace crystal {
namespace {
#include "gui_shaders.inc"

constexpr Rectangle VIEW{474, 22, 84, 40}, RESET{568, 22, 78, 40};
constexpr Rectangle STAGE{19, 93, 630, 573};
struct Orbit {
    float az = -.205f, alt = .89f, zoom = 1;
} orbit, startOrbit;
std::optional<Vector2> pressedAt;
bool dragging = false;

constexpr float DISTANCE = 14;
struct Camera {
    Vector3 right, up, direction;
    float x, y, focal;

    // Fit the bounding volume, including the base and the tops of the pieces.
    explicit Camera(BoardLayout layout) {
        const bool preview = layout.left != GAME_BOARD.left;
        const auto [a, e, zoom] = preview ? Orbit{} : orbit;
        right = {cosf(a), 0, -sinf(a)};
        up = {-sinf(a)*sinf(e), cosf(e), -cosf(a)*sinf(e)};
        direction = {sinf(a)*cosf(e), sinf(e), cosf(a)*cosf(e)};
        float w = 0, top = -1, bottom = 1;
        for (float i : {-2.805f, 2.805f})
            for (float j : {-2.805f, 2.805f})
                for (float h : {-.42f, .35f}) {
                    const Vector3 p{i, h, j};
                    const float d = DISTANCE - Vector3DotProduct(p, direction);
                    const float v = Vector3DotProduct(p, up)/d;
                    w = std::max(w, fabsf(Vector3DotProduct(p, right)/d));
                    top = std::max(top, v);
                    bottom = std::min(bottom, v);
                }
        const Rectangle area = preview ? Rectangle{float(layout.left)-54, 102, 538, 476} : STAGE;
        // Keep the outermost square centers reachable even at maximum zoom.
        focal = zoom*std::min((area.width-18)/(2*w), (area.height-12)/(top-bottom));
        x = area.x + area.width/2;
        y = area.y + area.height/2 + (top+bottom)*focal/2;
    }

    Vector2 project(Vector3 p) const {
        float s = focal/(DISTANCE-Vector3DotProduct(p, direction));
        return {x + s*Vector3DotProduct(p, right), y - s*Vector3DotProduct(p, up)};
    }
};

// Horizontal contours of the slab, tiles and faceted stones. Each band
// supplies a material ID through attribute 1 of the shared vertex shader.
struct Band { float r, y, material = 0, shift = 0; };
struct Geometry { unsigned vao = 0, vbo = 0; int count = 0; };
Geometry table, base, tile, stone;
Geometry mesh(int steps, std::initializer_list<Band> bands) {
    std::vector<Vector4> data;
    auto point = [steps](Band b, int i, float mat) -> Vector4 {
        if (steps == 4)
            return {i == 0 || i == 3 ? b.r : -b.r, b.y, i < 2 ? b.r : -b.r, mat};
        const float a = (i+b.shift)*2*PI/steps;
        return {cosf(a)*b.r, b.y, sinf(a)*b.r, mat};
    };
    for (auto next = bands.begin()+1; next != bands.end(); ++next) {
        const auto m = next->material;
        for (int i = 0; i < steps; ++i) {
            const int j = (i+1)%steps;
            const auto a = point(next[-1], i, m), b = point(*next, i, m);
            const auto c = point(*next, j, m), d = point(next[-1], j, m);
            data.insert(data.end(), {a,b,c,a,c,d});
        }
    }
    unsigned vao = rlLoadVertexArray();
    rlEnableVertexArray(vao);
    unsigned vbo = rlLoadVertexBuffer(data.data(), int(data.size()*sizeof(Vector4)), false);
    rlEnableVertexBuffer(vbo);
    rlSetVertexAttribute(0, 3, RL_FLOAT, false, sizeof(Vector4), 0);
    rlSetVertexAttribute(1, 1, RL_FLOAT, false, sizeof(Vector4), 3*sizeof(float));
    rlEnableVertexAttribute(0);
    rlEnableVertexAttribute(1);
    rlDisableVertexArray();
    rlDisableVertexBuffer();
    return {vao, vbo, int(data.size())};
}

Texture2D digits{}, grain{};
RenderTexture2D surface{};
Shader shader{};
unsigned program = 0;
struct Locations { int eye, right, up, lens, pieces, origin, params, marks, labels, noise; } loc;

Texture2D makeDigits(const char* file) {
    int codes[] = {'1','2','3','4','5','6'};
    Font font = LoadFontEx(file, 212, codes, 6);
    Image atlas = GenImageColor(1536, 256, BLANK);
    for (int i = 0; i < 6; ++i) {
        Image glyph = GetGlyphInfo(font, codes[i]).image;
        Rectangle src{0, 0, float(glyph.width), float(glyph.height)};
        const float h = 146, w = h*glyph.width/glyph.height;
        const Rectangle dst{256*i+(256-w)/2, (256-h)/2, w, h};
#if RAYLIB_VERSION_MAJOR >= 6
        ImageDrawImagePro(&atlas, glyph, src, dst, {}, 0, WHITE);
#else
        ImageDraw(&atlas, glyph, src, dst, WHITE);
#endif
    }
    if (font.texture.id != GetFontDefault().texture.id) UnloadFont(font);
    auto result = LoadTextureFromImage(atlas);
    UnloadImage(atlas);
    GenTextureMipmaps(&result);
    SetTextureFilter(result, TEXTURE_FILTER_TRILINEAR);
    return result;
}

struct Animation {
    Board before;
    Move move;
    double start;
};
std::optional<Animation> flight;
struct Scene {
    Board board{};
    std::array<int, 25> status{}, marks{};
    bool preview = false;
};
std::optional<Scene> cached;
void uniform3(int location, Vector3 v) { rlSetUniform(location, &v, RL_SHADER_UNIFORM_VEC3, 1); }

void drawMesh(Geometry g, Vector3 origin = {}, float id = 0, float status = 0, float scale = 1) {
    uniform3(loc.origin, origin);
    uniform3(loc.params, {id, status, scale});
    rlEnableVertexArray(g.vao);
    rlDrawVertexArray(0, g.count);
}

void render(const Camera& cam, const Scene& scene, float progress) {
    std::array<Vector4, 12> pieces{};
    std::array<float, 12> scales{};
    const auto& board = progress < 1 ? flight->before : scene.board;
    int count = 0;
    for (int r = 0; r < BOARD_SIZE; ++r)
        for (int c = 0; c < BOARD_SIZE; ++c) {
            if (!board[r][c]) continue;
            Vector4 p{c-2.f, r-2.f, float(board[r][c]), 0};
            float scale = 1;
            if (progress < 1) {
                const auto [from, to] = flight->move;
                const float a = progress*progress*(3-2*progress);
                if (sameSquare(from, {r,c})) {
                    p.x += (to.col-c)*a;
                    p.y += (to.row-r)*a;
                    p.w = .52f*sinf(PI*progress);
                } else if (sameSquare(to, {r,c}))
                    scale = 1-1.7f*a;
            }
            if (scale > 0) {
                pieces[count] = p;
                scales[count++] = scale;
            }
        }

    BeginTextureMode(surface);
    ClearBackground(BACKGROUND);
    rlEnableDepthTest();
    rlDisableBackfaceCulling();
    rlEnableShader(program);
    rlActiveTextureSlot(0);
    rlEnableTexture(digits.id);
    rlActiveTextureSlot(1);
    rlEnableTexture(grain.id);
    const int zero = 0, one = 1;
    rlSetUniform(loc.labels, &zero, RL_SHADER_UNIFORM_INT, 1);
    rlSetUniform(loc.noise, &one, RL_SHADER_UNIFORM_INT, 1);
    uniform3(loc.eye, Vector3Scale(cam.direction, DISTANCE));
    uniform3(loc.right, cam.right);
    uniform3(loc.up, cam.up);
    Vector4 lens{2*cam.focal/WIDTH, 2*cam.focal/HEIGHT, 2*cam.x/WIDTH-1, 1-2*cam.y/HEIGHT};
    rlSetUniform(loc.lens, &lens, RL_SHADER_UNIFORM_VEC4, 1);
    rlSetUniform(loc.pieces, pieces.data(), RL_SHADER_UNIFORM_VEC4, 12);
    drawMesh(table);
    drawMesh(base);
    for (int i = 0; i < 25; ++i) {
        rlSetUniform(loc.marks, &scene.marks[i], RL_SHADER_UNIFORM_INT, 1);
        drawMesh(tile, {i%5-2.f,0,i/5-2.f}, float(i), float(scene.status[i]));
    }
    for (int i = 0; i < count; ++i) {
        auto p = pieces[i];
        drawMesh(stone, {p.x,p.w,p.y}, p.z, 0, scales[i]);
    }
    rlDisableVertexArray();
    rlDisableTexture();
    rlActiveTextureSlot(0);
    rlDisableTexture();
    rlDisableShader();
    rlEnableBackfaceCulling();
    rlDisableDepthTest();
    EndTextureMode();
}
} // namespace

bool init(const char* digitFont) {
    shader = LoadShaderFromMemory(vertexSource, fragmentSource);
    program = shader.id;
    if (!program || program == rlGetShaderIdDefault()) {
        program = 0;
        return false;
    }
    auto u = [](const char* name) { return rlGetLocationUniform(program, name); };
    loc = {u("eye"),u("right"),u("up"),u("lens"),u("pieces[0]"),u("origin"),u("params"),
           u("marks"),u("labels"),u("grain")};
    table = mesh(4, {{60,-.42f},{0,-.42f,0}});
    base = mesh(4, {
        {2.69f,-.42f},{2.79f,-.35f,1},{2.79f,-.30f,1},{2.8f,-.284f,2},{2.8f,-.26f,2},
        {2.77f,-.24f,2},{2.77f,-.135f,1},{2.805f,-.109f,1},{2.805f,-.058f,1},
        {2.765f,-.018f,1},{2.74f,-.018f,2},{2.55f,-.018f,1},{2.525f,-.018f,2},{0,-.018f,1}});
    tile = mesh(4, {{.497f,-.018f},{.497f,-.011f,3},{.487f,0,3},{0,0,3}});
    stone = mesh(24, {
        {.314f,0},{.364f,.029f,4},{.379f,.051f,2},{.379f,.064f,2},{.368f,.073f,2},
        {.393f,.104f,4,.5f},{.401f,.131f,4,.5f},{.401f,.217f,4},{.397f,.242f,4},
        {.385f,.26f,4},{.316f,.333f,4,.5f},{.293f,.348f,4},{0,.348f,5}});
    digits = makeDigits(digitFont);
    std::vector<unsigned char> data(256*256);
    uint32_t seed = 431;
    for (auto& pixel : data) {
        seed = seed*1664525u+1013904223u;
        pixel = static_cast<unsigned char>(seed>>24);
    }
    grain = LoadTextureFromImage({data.data(),256,256,1,PIXELFORMAT_UNCOMPRESSED_GRAYSCALE});
    SetTextureWrap(grain, TEXTURE_WRAP_REPEAT);
    SetTextureFilter(grain, TEXTURE_FILTER_BILINEAR);
    surface = LoadRenderTexture(WIDTH*2, HEIGHT*2);
    SetTextureFilter(surface.texture, TEXTURE_FILTER_BILINEAR);
    return true;
}

void shutdown() {
    if (!program) return;
    for (auto g : {table,base,tile,stone}) {
        rlUnloadVertexArray(g.vao);
        rlUnloadVertexBuffer(g.vbo);
    }
    UnloadTexture(grain);
    UnloadTexture(digits);
    UnloadRenderTexture(surface);
    UnloadShader(shader);
    program = 0;
    cached.reset();
}
bool available() { return program != 0; }
void animate(const Board& before, Move move) { flight = Animation{before, move, GetTime()}; }
void stopAnimation() { flight.reset(); }

Vector2 project(BoardLayout layout, Position p, float elevation) {
    if (!available()) return {layout.left+(p.col+.5f)*layout.cellSize, layout.top+(p.row+.5f)*layout.cellSize};
    return Camera(layout).project({p.col-2.f,elevation,p.row-2.f});
}

std::optional<Position> pick(BoardLayout layout, const Board& board, Vector2 mouse) {
    if (!CheckCollisionPointRec(mouse, STAGE)) return {};
    Camera cam(layout);
    auto ray = Vector3Subtract(Vector3Add(Vector3Scale(cam.right, (mouse.x-cam.x)/cam.focal),
                                         Vector3Scale(cam.up, (cam.y-mouse.y)/cam.focal)), cam.direction);
    if (ray.y >= 0) return {};
    const auto eye = Vector3Scale(cam.direction, DISTANCE);
    // Intersect the visible tops and sides first, then the underlying tile.
    for (float h : {.348f,.29f,.23f,.17f,.11f,.05f,0.f}) {
        Vector3 pt = Vector3Add(eye,Vector3Scale(ray,(h-eye.y)/ray.y));
        Position p{int(floorf(pt.z+2.5f)),int(floorf(pt.x+2.5f))};
        if (p.row<0 || p.row>=5 || p.col<0 || p.col>=5) continue;
        if (!h || (board[p.row][p.col] &&
                   hypotf(pt.x-p.col+2,pt.z-p.row+2) < (h>.32f?.31f:.4f))) return p;
    }
    return {};
}

void controls() {
    if (!available()) return;
    drawButton(VIEW, orbit.alt == PI/2 ? tr("3D view", "斜视") : tr("Top view", "俯视"), true, SOFT);
    drawButton(RESET, tr("Reset", "复位"), true, SOFT);
}

bool processInput(Vector2 mouse, bool pressed, bool hasBoard) {
    if (!available() || !hasBoard) {
        pressedAt.reset();
        return pressed;
    }
    const bool over = CheckCollisionPointRec(mouse, STAGE);
    const bool toggle = (pressed && CheckCollisionPointRec(mouse, VIEW)) || IsKeyPressed(KEY_V);
    if (toggle || (pressed && CheckCollisionPointRec(mouse, RESET)) || IsKeyPressed(KEY_R)) {
        orbit = toggle && orbit.alt != PI/2 ? Orbit{0, PI/2, 1} : Orbit{};
        pressedAt.reset();
        cached.reset();
        return false;
    }
    if (over && GetMouseWheelMove()) {
        orbit.zoom = std::clamp(orbit.zoom*expf(.09f*GetMouseWheelMove()), .72f, 1.085f);
        cached.reset();
    }
    if (pressed && over) {
        startOrbit = orbit;
        pressedAt = mouse;
        dragging = false;
    }
    if (!pressedAt) return pressed;
    const Vector2 delta = Vector2Subtract(mouse, *pressedAt);
    if (dragging || Vector2Length(delta) > 4) {
        dragging = true;
        const float az = startOrbit.az-delta.x*.006f;
        const float alt = std::clamp(startOrbit.alt+delta.y*.006f, .42f, PI/2);
        if (az != orbit.az || alt != orbit.alt) cached.reset();
        orbit.az = az;
        orbit.alt = alt;
    }
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) return false;
    pressedAt.reset();
    return !dragging && over && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
}

void draw(BoardLayout layout, const Board& board, const std::optional<Position>& selected,
          const std::vector<Move>& moves, const std::optional<Move>& marked,
          const std::optional<Move>& previous) {
    Scene next;
    next.preview = layout.left != GAME_BOARD.left;
    next.board = board;
    const auto hover = next.preview ? std::optional<Position>{} : pick(layout, board, uiMouse());
    for (int i = 0; i < 25; ++i) {
        Position p{i/5,i%5};
        const auto at = [p](Position pos) { return sameSquare(p,pos); };
        const auto end = [&](Move m) { return at(m.from) || at(m.to); };
        int& s = next.status[i];
        for (auto m : moves) {
            if (at(m.from) && !s) s = 2;
            if (selected && sameSquare(*selected,m.from) && at(m.to)) {
                s = 1;
                if (board[p.row][p.col]*board[m.from.row][m.from.col]>0) next.marks[i] |= 4;
            }
        }
        if (selected && at(*selected)) s = 3;
        if (s && hover && at(*hover)) s += 4;
        if (!board[p.row][p.col] && (i == 0 || i == 24)) next.marks[i] |= 8;
        if (previous && end(*previous)) next.marks[i] |= 1;
        if (marked && end(*marked)) next.marks[i] |= 2;
    }
    // Status bits 5 to 7 mean the hovered tile is selectable or a legal destination.
    if (hover && next.status[hover->row * BOARD_SIZE + hover->col] >= 5)
        SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
    float t = 1;
    if (flight && previous && sameSquare(flight->move.from,previous->from) &&
        sameSquare(flight->move.to,previous->to))
        t = std::min(1.f, float((GetTime()-flight->start)/.31));
    if (t >= 1) flight.reset();

    // Cache the expensive supersampled pass independently of the 2D controls.
    const Camera cam(layout);
    if (!cached || cached->preview != next.preview || cached->board != board ||
        cached->status != next.status || cached->marks != next.marks || flight) {
        EndMode2D();
        render(cam, next, t);
        BeginMode2D(uiCamera());
        if (flight) cached.reset();
        else cached = next;
    }
    DrawTexturePro(surface.texture, {0,0,float(surface.texture.width),-float(surface.texture.height)},
                   {0,0,WIDTH,HEIGHT}, {}, 0, WHITE);
    if (!next.preview) {
        // Keep the coordinate labels outside the frame, even when the
        // nearest edge shows the full thickness of the plinth.
        for (int i = 0; i < BOARD_SIZE; ++i) {
            for (Vector3 pos : {Vector3{i-2.f,0,-2.81f},Vector3{-2.81f,0,i-2.f}}) {
                const bool column = pos.z < -2.5f;
                const float axis = column ? cam.direction.z : cam.direction.x;
                pos.y = axis < -.2f ? -.42f : 0.f;
                const auto p = cam.project(pos);
                const auto inside = cam.project(column ? Vector3{pos.x,pos.y,-2} : Vector3{-2,pos.y,pos.z});
                const auto outward = Vector2Normalize(Vector2Subtract(p,inside));
                auto out = Vector2Add(p,Vector2Scale(outward,16));
                out.x = std::clamp(out.x, 12.f, 647.f);
                out.y = std::clamp(out.y, 98.f, 660.f);
                drawCenteredText(TextFormat("%d",i+1), int(out.x), int(out.y), 17, MUTED, true);
            }
        }
    }
}
} // namespace crystal
