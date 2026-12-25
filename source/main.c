// The Last Elevator - 3DS, version final: con sonido.
// Hay que rescatar a 15 personas. Algunas vienen perseguidas, otras solo llega un monstruo,
// y algunas "personas" son imitadores: si suben, pierdes.
// A: empezar / cerrar puertas   Pantalla tactil: botones   SELECT: mostrar FPS   START: salir
#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <sys/stat.h>
#include <string.h>
#include <stdbool.h>
#include "humans.h"
#include "monsters.h"

#define SCR_W 400
#define SCR_H 240
#define IMG_H 225
#define OFFY ((SCR_H - IMG_H) / 2)
#define SLIDE 102.0f
#define PITCH 292.0f
#define FLOORS_PER_SEC 1.42f
#define FLOORS_PER_SEC_NEAR 1.05f
#define DEPART_SECONDS 1.35f
#define ARRIVE_HOLD 0.6f
#define SOLO_HOLD 0.25f
#define OPEN_SECONDS 1.95f
#define OPEN_RELEASE 0.27f
#define CLOSE_SECONDS 1.45f
#define ENCOUNTER_GAP 0.46f
#define EXIT_WAIT 0.8f
#define DOOR_OPEN_SPEED 0.7f
#define DOOR_GAP 0.32f
#define MAX_RESCUES 15
#define END_DEPTH 1.3f
#define HUMAN_START_DEPTH 4.8f
#define MON_START_DEPTH 13.0f
#define SOLO_DURATION 3.2f
#define MAX_VIS 4
#define MAX_STOPS 36
#define MON_COLS 16
#define MON_ROWS 13
#define MON_CELL_H 136.0f
#define ATTACK_TOTAL 1.85f

enum { L_LEAF_L = 0, L_LEAF_R, L_FRAME, L_COUNT };
enum { H_OFFICE = 0, H_WARD, H_SERVICE, H_APARTMENT, H_ARCHIVE, H_HOTEL, H_PLANT, H_EXIT, H_COUNT };
enum { ST_TITLE, ST_DEPART, ST_TRAVEL, ST_ARRIVE, ST_OPENING, ST_OPEN, ST_CLOSING,
       ST_ATTACK, ST_LOST, ST_EXIT, ST_DONE, ST_HELP, ST_ACH };
enum { V_HUMAN, V_MONSTER, V_MIMIC, V_GIANT, V_BREACH };

static const unsigned char HALLWAYS[49] = {
	H_PLANT, H_HOTEL, H_WARD, H_APARTMENT, H_OFFICE, H_OFFICE,
	H_ARCHIVE, H_ARCHIVE, H_ARCHIVE, H_APARTMENT, H_WARD, H_WARD,
	H_HOTEL, H_HOTEL, H_HOTEL, H_APARTMENT, H_PLANT, H_PLANT,
	H_SERVICE, H_SERVICE, H_SERVICE, H_APARTMENT, H_ARCHIVE, H_OFFICE,
	H_OFFICE, H_OFFICE, H_OFFICE, H_APARTMENT, H_ARCHIVE, H_ARCHIVE,
	H_WARD, H_WARD, H_WARD, H_APARTMENT, H_HOTEL, H_HOTEL,
	H_PLANT, H_PLANT, H_APARTMENT, H_OFFICE, H_SERVICE, H_SERVICE,
	H_PLANT, H_APARTMENT, H_APARTMENT, H_OFFICE, H_OFFICE, H_OFFICE, H_ARCHIVE
};

typedef struct { float hx, hy, fl, fr, scale; } Space;
static const Space SPACES[H_COUNT] = {
	[H_OFFICE]    = {.524f, .382f, .232f, .666f, 1.48f},
	[H_WARD]      = {.516f, .370f, .230f, .666f, 1.48f},
	[H_SERVICE]   = {.505f, .374f, .235f, .663f, 1.42f},
	[H_APARTMENT] = {.518f, .376f, .232f, .666f, 1.48f},
	[H_ARCHIVE]   = {.520f, .379f, .232f, .666f, 1.48f},
	[H_HOTEL]     = {.520f, .377f, .232f, .666f, 1.48f},
	[H_PLANT]     = {.520f, .374f, .232f, .666f, 1.48f},
	[H_EXIT]      = {.505f, .370f, .235f, .660f, 1.48f},
};

static const char *DIGITS[10] = {
	"111101101101111", "010110010010111", "111001111100111", "111001111001111",
	"101101111001001", "111100111001111", "111100111101111", "111001001001001",
	"111101111101111", "111101111001111"
};

typedef struct {
	int kind, look, slot, mon, cycles;
	float delay, duration, start, lane, progress, board, steps;
	int entered, rejected, blocked;
	int sf, last_beat, pursuing;
} Visitor;

typedef struct { float x, foot, height; } Pose;

// una parada del elevador
typedef struct { int floor, n_humans, looks[3], monster, mon, late, solo, mim, mim_mode, mim_look, special; } Stop;

typedef struct {
	int look;
	C2D_SpriteSheet a, b;
	C2D_Image img[40];
} HumanSlot;

static void free_special(void);

// ---- 3D estereoscopico: cada capa se desplaza un poco distinto en cada ojo ----
#define P_HALL   (-4.0f)    // el pasillo queda "detras" de las puertas
#define P_LEAF   0.5f
#define P_FRAME  1.5f
#define P_LOGO   3.0f
#define P_ATTACK 6.0f       // el susto "salta" fuera de la pantalla
static float par_scale = 0.0f;       // +deslizador en el ojo izquierdo, -deslizador en el derecho, 0 = 2D
static float cam_x = 0.0f, cam_y = 0.0f;
static void set_view(float p)
{
	C2D_ViewReset();
	C2D_ViewTranslate(cam_x + par_scale * p, cam_y);
}

static C2D_Image layers[L_COUNT];
static C2D_Image halls[H_COUNT];
#define N_LOGOS 5
static C2D_Image logos[N_LOGOS];
static int logo_idx = 0;
static const char *LOGO_NAMES[N_LOGOS] = {"English", "Japanese", "Korean", "Chinese (Simplified)", "Chinese (Traditional)"};
static HumanSlot hslot[3] = {{-1, NULL, NULL, {{0}}}, {-1, NULL, NULL, {{0}}}, {-1, NULL, NULL, {{0}}}};

// el monstruo cargado en memoria (solo uno a la vez)
static int mon_loaded = -1;
static C2D_SpriteSheet mon_sheet[MON_ROWS];
static C2D_Image mon_img[MON_ROWS][MON_COLS];

// el imitador cargado en memoria (9 variantes: espiral, cerebro, cuello, boca x2 y el guardia)
#define MIM_CELL_W 72.0f
#define MIM_SPAN_H 136.0f
#define MIM_VEIL 4
static int mim_loaded = -1;
static C2D_SpriteSheet mim_sheet[12];
static C2D_Image mim_img[12][12];

static Stop route[MAX_STOPS];
static int n_route = 0;

// estado del juego
static int state = ST_TITLE;
static float position = 50.0f;
static int top_floor = 50;
static float door = 0.0f;
static float timer = 0.0f;
static int rescued = 0;
static int encounter = 0;
static int cur_solo = 0;
static float open_time = 0.0f;
static float impact = 0.0f;
static float atk_timer = 0.0f;
static int atk_idx = -1;
static Visitor vis[MAX_VIS];
static int n_vis = 0;
static int load_failed = 0;
static int exit_open_snd = 0;
static char load_fail_msg[160] = "";

// Anota que archivo no se pudo cargar y por que
static void note_fail(const char *path)
{
	FILE *f = fopen(path, "rb");
	snprintf(load_fail_msg, sizeof load_fail_msg, "%s\n%s", path, f ? "Not enough memory?" : "File is missing");
	if (f) fclose(f);
}

static u32 rng_state = 12345;
static float rnd(void)
{
	rng_state ^= rng_state << 13;
	rng_state ^= rng_state >> 17;
	rng_state ^= rng_state << 5;
	return (rng_state & 0xFFFFFF) / 16777216.0f;
}

static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
static float smooth(float v) { v = clamp01(v); return v * v * (3.0f - 2.0f * v); }
static float fclampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

static int route_index(int floor)
{
	for (int i = 0; i < n_route; i++) if (route[i].floor == floor) return i;
	return -1;
}
static int is_route(int floor) { return route_index(floor) >= 0; }

static int hall_for(int floor)
{
	if (floor <= 1) return H_EXIT;
	if (floor > 50) floor = 50;
	int h = HALLWAYS[floor - 2];
	if (h == H_SERVICE && is_route(floor)) h = H_PLANT;
	return h;
}

static float opening_amount(float s)
{
	if (s < 0.16f) return 0.06f * clamp01(s / 0.16f);
	if (s < OPEN_RELEASE) return 0.06f;
	return 0.06f + 0.94f * smooth((s - OPEN_RELEASE) / (OPEN_SECONDS - OPEN_RELEASE));
}

// ---------- curvas de movimiento del juego original ----------
static float slope(const Pt *p, int i, int j) { return (p[j].b - p[i].b) / (p[j].a - p[i].a); }
static float tangent(const Pt *p, int n, int i)
{
	int last = n - 1;
	float left = i == 0 ? slope(p, last - 1, last) : slope(p, i - 1, i);
	float right = i == last ? slope(p, 0, 1) : slope(p, i, i + 1);
	return left * right > 0.0f ? 2.0f * left * right / (left + right) : 0.0f;
}
static float motion_track(const Pt *p, int n, float t, int linear)
{
	t = clamp01(t);
	for (int i = 1; i < n; i++) {
		float a = p[i - 1].a, x = p[i - 1].b, b = p[i].a, y = p[i].b;
		if (t > b) continue;
		float q = (t - a) / (b - a);
		if (linear) return x + (y - x) * q;
		if (x == y) return x;
		return x + (y - x) * smooth(q) + (b - a) * q * (1.0f - q) *
		       ((1.0f - q) * tangent(p, n, i - 1) - q * tangent(p, n, i));
	}
	return 1.0f;
}

static float step_phase(float distance, float steps)
{
	float end = ((int)steps % 2) ? 2.5f : 1.5f;
	if (distance < 0.5f) return distance * 2.0f;
	if (distance >= steps - end) return 5.0f + (distance - steps + end) * 2.0f / end;
	return 1.0f + 2.0f * fmodf(distance - 0.5f, 2.0f);
}

// ---------- monstruos ----------
static const MonType *mt(const Visitor *v) { return &MONS[v->mon]; }

static float entity_travel(const Visitor *v, float progress)
{
	const MonType *m = mt(v);
	float total = clamp01(progress) * v->cycles;
	int index = (int)floorf(total);
	if (index > v->cycles - 1) index = v->cycles - 1;
	float local = total - index;
	return (index + motion_track(m->travel, m->n_travel, local, m->linear)) / v->cycles;
}

// fraccion del camino recorrida (la gente camina en linea recta)
static float approach_fraction(const Visitor *v, float progress)
{
	if (v->kind != V_MONSTER) return clamp01(progress);
	if (mt(v)->is_runner) return powf(clamp01(progress), 1.15f);
	return entity_travel(v, progress);
}

static float monster_phase(const Visitor *v, float progress)
{
	const MonType *m = mt(v);
	if (m->is_runner) return step_phase(approach_fraction(v, progress) * v->steps, v->steps);
	if (m->stride > 0.0f) return step_phase(v->steps * entity_travel(v, progress), v->steps);
	if (v->mon == 6) return clamp01(progress) * 7.0f;       // mirror-face
	float total = clamp01(progress) * v->cycles;
	int index = (int)floorf(total);
	if (index > v->cycles - 1) index = v->cycles - 1;
	float t = total - index;
	if (index == v->cycles - 1) return 8.0f * t - powf(t, 8.0f);
	return fminf(7.99999f, 8.0f * t);
}

static C2D_Image monster_image(int type, float phase)
{
	const MonType *m = &MONS[type];
	if (phase < 0.0f) phase = 0.0f;
	if (phase > 12.0f) phase = 12.0f;
	int idx = (int)floorf(phase * m->cols);
	if (phase >= 8.0f && phase < 9.0f) {
		if (type == 3 || type == 1) idx = idx < 102 ? 95 - (idx - 96) * 2 : 97 + (idx - 102) * 2;
		else if (type == 2) {
			static const int T[12] = {95, 94, 93, 92, 91, 90, 102, 103, 104, 105, 106, 107};
			int k = idx - 96;
			if (k >= 0 && k < 12) idx = T[k];
		}
	}
	if (idx < 0) idx = 0;
	int row = idx / m->cols, col = idx % m->cols;
	if (row >= MON_ROWS) { row = MON_ROWS - 1; col = m->cols - 1; }
	return mon_img[row][col];
}

static void free_monster(void)
{
	for (int r = 0; r < MON_ROWS; r++) {
		if (mon_sheet[r]) C2D_SpriteSheetFree(mon_sheet[r]);
		mon_sheet[r] = NULL;
	}
	mon_loaded = -1;
}

static int load_monster(int type)
{
	if (mon_loaded == type) return 1;
	free_special();
	free_monster();
	for (int r = 0; r < MON_ROWS; r++) {
		char path[64];
		snprintf(path, sizeof path, "romfs:/gfx/m%d_r%02d.t3x", type, r);
		mon_sheet[r] = C2D_SpriteSheetLoad(path);
		if (!mon_sheet[r] || C2D_SpriteSheetCount(mon_sheet[r]) < (unsigned)MONS[type].cols) {
			note_fail(path);
			free_monster();
			return 0;
		}
		for (int c = 0; c < MONS[type].cols; c++) mon_img[r][c] = C2D_SpriteSheetGetImage(mon_sheet[r], c);
	}
	mon_loaded = type;
	return 1;
}

static void free_mimic(void)
{
	for (int r = 0; r < 12; r++) {
		if (mim_sheet[r]) C2D_SpriteSheetFree(mim_sheet[r]);
		mim_sheet[r] = NULL;
	}
	mim_loaded = -1;
}

static int load_mimic(int set)
{
	if (mim_loaded == set) return 1;
	free_special();
	free_mimic();
	for (int r = 0; r < 12; r++) {
		char path[64];
		snprintf(path, sizeof path, "romfs:/gfx/x%d_r%02d.t3x", set, r);
		mim_sheet[r] = C2D_SpriteSheetLoad(path);
		if (!mim_sheet[r] || C2D_SpriteSheetCount(mim_sheet[r]) < 12) { note_fail(path); free_mimic(); return 0; }
		for (int c = 0; c < 12; c++) mim_img[r][c] = C2D_SpriteSheetGetImage(mim_sheet[r], c);
	}
	mim_loaded = set;
	return 1;
}

// ---- eventos especiales: el gigante con motosierra (cae del techo) y el que rompe la puerta ----
#define SPEC_FALL 0.43f
#define SPEC_RUSH 1.5f
#define SPEC_ASSAULT 1.14f
#define BREAK_RUSH 1.60f
#define BREAK_GRAB 1.16f
#define GIANT_GAP 0.52f
static int spec_loaded = -1;
static C2D_SpriteSheet spec_sheet[12];
static C2D_Image spec_img[12][12];
static float kick = 0.0f;
static float arr_t = 0.0f;
static float cur_reveal = 0.0f;

static void free_special(void)
{
	for (int r = 0; r < 12; r++) {
		if (spec_sheet[r]) C2D_SpriteSheetFree(spec_sheet[r]);
		spec_sheet[r] = NULL;
	}
	spec_loaded = -1;
}

static int load_special(int id)
{
	if (spec_loaded == id) return 1;
	free_special();
	for (int r = 0; r < 12; r++) {
		char path[64];
		snprintf(path, sizeof path, "romfs:/gfx/s%d_r%02d.t3x", id, r);
		spec_sheet[r] = C2D_SpriteSheetLoad(path);
		if (!spec_sheet[r] || C2D_SpriteSheetCount(spec_sheet[r]) < 12) { note_fail(path); free_special(); return 0; }
		for (int c = 0; c < 12; c++) spec_img[r][c] = C2D_SpriteSheetGetImage(spec_sheet[r], c);
	}
	spec_loaded = id;
	return 1;
}

// Trayectoria curva del que rompe la puerta (copiada del juego original)
static void breach_path(float q, float *px, float *pz)
{
	const float rs_x = 2.26f, rs_z = 10.53f, angle = 1.20f, ex = 0.09f;
	float dx = rs_x + 0.17f, dz = rs_z - 1.57f;
	float radius = (dx * cosf(ex) - dz * sinf(ex)) / (1.0f - cosf(angle - ex));
	float arc = radius * (angle - ex);
	float length = arc + dx * sinf(ex) + dz * cosf(ex) - radius * sinf(angle - ex);
	float d = q * length;
	float curve = fminf(arc, d), tail = d - curve;
	float turn = angle - curve / radius;
	*px = rs_x - radius * (cosf(turn) - cosf(angle)) - tail * sinf(ex);
	*pz = rs_z - radius * (sinf(angle) - sinf(turn)) - tail * cosf(ex);
}

// numero de cuadro de la carrera, o -1 si todavia no aparece
static int spec_frame(const Visitor *v)
{
	float age = open_time - v->delay;
	if (v->kind == V_GIANT) {
		if (age < -SPEC_FALL) return -1;
		return (int)floorf(95.0f * clamp01((age + SPEC_FALL) / (SPEC_RUSH + SPEC_FALL)) + 0.5f);
	}
	if (age < 0.0f) return -1;
	return (int)floorf(95.0f * clamp01(age / BREAK_RUSH) + 0.5f);
}

static void draw_special(const Visitor *v, float yoff)
{
	int id = (v->kind == V_GIANT) ? 0 : 1;
	int n = spec_frame(v);
	if (n < 0 || spec_loaded != id) return;
	if (n > 95) n = 95;
	set_view(-3.0f + 6.0f * clamp01(v->progress));
	float age = open_time - v->delay;
	u32 shade = C2D_Color32(2, 5, 8, 0x88);
	if (v->kind == V_GIANT && age >= 0.0f) {
		float t = clamp01((age - 0.09f) / (SPEC_RUSH - 0.09f)) * 6.0f;
		float st = t < 1.0f ? 0.5f * t * t : t - 0.5f;
		float f = st / 5.5f;
		float scale = 310.0f / (6.45f - (6.45f - 1.57f) * f);
		float x = (328.0f + (-0.31f + 0.112f * f) * scale) * 0.625f;
		float y = OFFY + yoff + (134.0f + 1.57f * scale) * 0.625f;
		float r = scale * 2.18f * 0.32f * 0.625f;
		C2D_DrawEllipseSolid(x - r, y - r * 0.19f, 0.0f, 2.0f * r, r * 0.38f, shade);
	} else if (v->kind == V_BREACH) {
		float q = clamp01(age / BREAK_RUSH);
		float px, pz;
		breach_path(q * (0.85f + 0.15f * q * q), &px, &pz);
		float x = (328.0f + 310.0f * px / pz) * 0.625f;
		float y = OFFY + yoff + (134.0f + 310.0f * 1.57f / pz) * 0.625f;
		float w = 310.0f * 0.88f / pz * 0.625f;
		C2D_DrawEllipseSolid(x - w * 0.5f, y - w * 0.12f, 0.0f, w, w * 0.24f, shade);
	}
	C2D_DrawImageAt(spec_img[n / 12][n % 12], 77.5f, OFFY + yoff, 0.0f, NULL, 1.25f, 1.25f);
}

// El imitador camina como persona y su cuerpo se va deformando: 3 ciclos de 48 cuadros
static C2D_Image mimic_image(int set, float progress)
{
	(void)set;
	float stride = 6.0f * clamp01(progress);
	float phase = stride >= 6.0f ? 4.0f - 1.0f / 24.0f : fmodf(stride * 2.0f, 4.0f);
	int cycle = (int)floorf(stride / 2.0f);
	if (cycle > 2) cycle = 2;
	int idx = cycle * 48 + (int)floorf(phase * 12.0f);
	if (idx > 143) idx = 143;
	if (idx < 0) idx = 0;
	return mim_img[idx / 12][idx % 12];
}

// ---------- posiciones ----------
static void project(int hall, float depth, float lane, Pose *out)
{
	const Space *sp = &SPACES[hall];
	float height = sp->scale / depth;
	float foot = sp->hy + 0.95f * height;
	float t = fmaxf(0.0f, (foot - sp->hy) / (1.0f - sp->hy));
	float left = sp->hx + (sp->fl - sp->hx) * t;
	float right = sp->hx + (sp->fr - sp->hx) * t;
	if (hall == H_WARD && foot >= 0.485f && foot <= 0.585f) left = fmaxf(left, 0.453f);
	if (hall == H_SERVICE && foot >= 0.50f && foot <= 0.68f) {
		left = fmaxf(left, 0.425f); right = fminf(right, 0.565f);
	}
	float margin = height * 0.062f + 0.004f;
	float x = sp->hx + lane / 1.7f * height * (360.0f / 640.0f);
	out->x = fclampf(x, left + margin, right - margin);
	out->foot = foot;
	out->height = height;
}

static void visitor_pose(int hall, const Visitor *v, float progress, Pose *out)
{
	float q = approach_fraction(v, progress);
	float depth = v->start - (v->start - END_DEPTH) * q;
	float entry = fclampf(v->lane, -0.14f, 0.14f);
	project(hall, depth, v->lane + (entry - v->lane) * q, out);
}

static float human_steps(const Visitor *v)
{
	float len = (v->look == 3 || v->look == 4) ? 0.51f : (v->look == 5 ? 0.62f : 0.665f);
	return floorf((v->start - 1.57f) / len + 0.5f);
}

// ---------- dibujo ----------
static float vis_parallax(int hall, const Pose *p)
{
	float depth = SPACES[hall].scale / p->height;
	return -4.0f + 5.5f * powf(clamp01(1.3f / depth), 0.7f);
}

static void draw_shadow(float x_px, float foot_y, float h_px, float alpha)
{
	float radius = h_px * 0.13f;
	C2D_DrawEllipseSolid(x_px - radius, foot_y - radius * 0.25f, 0.0f, 2.0f * radius, radius * 0.5f,
	                     C2D_Color32(2, 5, 8, (u8)(0x70 * alpha)));
}

static void draw_sprite(C2D_Image img, float cell_w, float cell_h, float x_px, float foot_y,
                        float h_px, float alpha)
{
	float scale = h_px / cell_h;
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	float dx = floorf(x_px - cell_w * scale * 0.5f + 0.5f);
	float dy = floorf(foot_y - h_px + 0.5f);
	C2D_DrawImageAt(img, dx, dy, 0.0f, &tint, scale, scale);
}

static void draw_floor(int floor, float yoff)
{
	float y = OFFY + yoff;
	C2D_DrawImageAt(halls[hall_for(floor)], 0.0f, y, 0.0f, NULL, 1.0f, 1.0f);
	if (floor % 4 == 0)
		C2D_DrawRectSolid(0.0f, y, 0.0f, SCR_W, IMG_H, C2D_Color32(7, 11, 13, 0x35));
	if (floor % 5 == 0)
		C2D_DrawRectSolid(0.0f, y, 0.0f, SCR_W, IMG_H, C2D_Color32(0x5b, 0x4c, 0x31, 0x15));
}

static void draw_one_visitor(const Visitor *v, int hall, float yoff)
{
	float alpha = smooth(open_time / 0.18f);
	Pose p;
	if (v->entered) {
		if (v->kind != V_HUMAN || v->board >= 0.3f) return;
		alpha = 1.0f - smooth(v->board / 0.3f);
	}
	if (v->kind == V_GIANT || v->kind == V_BREACH) { draw_special(v, yoff); return; }
	if (v->kind == V_MONSTER && open_time < fmaxf(0.0f, v->delay - 0.12f)) return;
	float foot_y, x_px, h_px;
	if (v->kind == V_HUMAN) {
		float prog = v->entered ? 1.0f : v->progress;
		visitor_pose(hall, v, prog, &p);
		float stride = human_steps(v) * clamp01(prog);
		float bob = fabsf(sinf(stride * (float)M_PI)) * p.height * 0.005f;
		int frame = (int)floorf(fmodf(stride * 2.0f, 4.0f) * 10.0f);
		if (frame < 0) frame = 0;
		if (frame > 39) frame = 39;
		h_px = IMG_H * p.height;
		foot_y = OFFY + yoff + IMG_H * (p.foot - bob);
		x_px = SCR_W * p.x;
		set_view(vis_parallax(hall, &p));
		draw_shadow(x_px, foot_y, h_px, alpha);
		draw_sprite(hslot[v->slot].img[frame], HUMAN_W[v->look], HUMAN_CELL_H, x_px, foot_y, h_px, alpha);
	} else if (v->kind == V_MIMIC) {
		if (mim_loaded != v->mon) return;
		visitor_pose(hall, v, v->progress, &p);
		h_px = IMG_H * p.height;
		foot_y = OFFY + yoff + IMG_H * p.foot;
		x_px = SCR_W * p.x;
		set_view(vis_parallax(hall, &p));
		draw_shadow(x_px, foot_y, h_px, alpha);
		draw_sprite(mimic_image(v->mon, v->progress), MIM_CELL_W, MIM_SPAN_H, x_px, foot_y, h_px, alpha);
	} else {
		const MonType *m = mt(v);
		if (mon_loaded != v->mon) return;
		visitor_pose(hall, v, v->progress, &p);
		float scale = m->is_runner ? 1.0f : m->height;
		h_px = IMG_H * p.height * scale;
		foot_y = OFFY + yoff + IMG_H * p.foot;
		x_px = SCR_W * p.x;
		set_view(vis_parallax(hall, &p));
		draw_shadow(x_px, foot_y, IMG_H * p.height, alpha);
		draw_sprite(monster_image(v->mon, monster_phase(v, v->progress)), m->cell_w, MON_CELL_H,
		            x_px, foot_y, h_px, alpha);
	}
}

// Dibuja primero al que esta mas lejos
static void draw_visitors(int floor, float yoff)
{
	int hall = hall_for(floor);
	float hgt[MAX_VIS];
	int order[MAX_VIS];
	for (int i = 0; i < n_vis; i++) {
		Pose p;
		visitor_pose(hall, &vis[i], vis[i].entered ? 1.0f : vis[i].progress, &p);
		hgt[i] = p.height;
		order[i] = i;
	}
	for (int i = 1; i < n_vis; i++) {
		int k = order[i], j = i - 1;
		while (j >= 0 && hgt[order[j]] > hgt[k]) { order[j + 1] = order[j]; j--; }
		order[j + 1] = k;
	}
	for (int i = 0; i < n_vis; i++) draw_one_visitor(&vis[order[i]], hall, yoff);
}

// El imitador se abalanza con su ultimo cuadro (ya transformado)
static void draw_mimic_attack(const Visitor *v)
{
	if (mim_loaded != v->mon) return;
	int hall = hall_for(top_floor);
	const Space *sp = &SPACES[hall];
	Pose start;
	visitor_pose(hall, v, 1.0f, &start);
	float amount = smooth(atk_timer / 0.72f);
	float base_height = start.height * (1.0f + 2.2f * amount);
	float foot = sp->hy + base_height * 0.95f;
	draw_sprite(mimic_image(v->mon, 1.0f), MIM_CELL_W, MIM_SPAN_H, SCR_W * start.x, OFFY + IMG_H * foot,
	            IMG_H * base_height, 1.0f);
}

// El monstruo salta hacia ti (se dibuja encima de todo)
static void draw_attack(void)
{
	set_view(P_ATTACK);
	if (atk_idx < 0 || atk_idx >= n_vis) return;
	const Visitor *v = &vis[atk_idx];
	if (v->kind == V_MIMIC) { draw_mimic_attack(v); return; }
	if (v->kind == V_GIANT || v->kind == V_BREACH) {
		int id = (v->kind == V_GIANT) ? 0 : 1;
		if (spec_loaded != id) return;
		float dur = (v->kind == V_GIANT) ? SPEC_ASSAULT : BREAK_GRAB;
		int n = (int)floorf(47.0f * clamp01(atk_timer / dur) + 0.5f);
		if (n > 47) n = 47;
		C2D_DrawImageAt(spec_img[8 + n / 12][n % 12], 0.0f, OFFY, 0.0f, NULL, 400.0f / 240.0f, 225.0f / 135.0f);
		return;
	}
	if (mon_loaded != v->mon) return;
	const MonType *m = mt(v);
	int hall = hall_for(top_floor);
	const Space *sp = &SPACES[hall];
	Pose start;
	visitor_pose(hall, v, 1.0f, &start);

	float amount, phase;
	if (m->is_runner) {
		amount = smooth(atk_timer / 0.72f);
		phase = 8.0f + 4.0f * clamp01(atk_timer / 0.64f);
	} else {
		float t = clamp01(atk_timer / m->attack_time);
		amount = motion_track(m->attack, m->n_attack, t, 0);
		phase = 8.0f + 4.0f * t;
	}
	float zoom = 1.0f + 2.2f * amount;
	float base_height = start.height * zoom;
	int has_focus = m->focus > NO_FOCUS + 1.0f;
	float lift = has_focus ? m->focus : m->attack_lift;
	float x = has_focus ? start.x + (0.45f - start.x) * amount : start.x;
	float foot = sp->hy + base_height * (0.95f - lift * smooth(atk_timer / 0.45f));
	float scale = m->is_runner ? 1.0f : m->height;
	draw_sprite(monster_image(v->mon, phase), m->cell_w, MON_CELL_H, SCR_W * x, OFFY + IMG_H * foot,
	            IMG_H * base_height * scale, 1.0f);
}

static void draw_number(int n)
{
	const float px = 292.8f, py = OFFY + 39.8f, u = 1.875f, dot = 1.6f;
	u32 color = C2D_Color32(0xc8, 0xa3, 0x69, 255);
	char buf[8];
	if (n < 0) n = 0;
	snprintf(buf, sizeof buf, "%02d", n % 100);
	for (int i = 0; i < 2; i++) {
		const char *d = DIGITS[buf[i] - '0'];
		for (int row = 0; row < 5; row++)
			for (int col = 0; col < 3; col++)
				if (d[row * 3 + col] == '1')
					C2D_DrawRectSolid(px + (i * 4 + col) * u, py + row * u, 0.0f, dot, dot, color);
	}
}

// ---------- personas: se cargan de la tarjeta SD solo cuando hacen falta ----------
static void free_human(HumanSlot *s)
{
	if (s->a) C2D_SpriteSheetFree(s->a);
	if (s->b) C2D_SpriteSheetFree(s->b);
	s->a = s->b = NULL;
	s->look = -1;
}

static int load_human(HumanSlot *s, int look)
{
	if (s->look == look && s->a && s->b) return 1;
	free_human(s);
	char path[64];
	snprintf(path, sizeof path, "romfs:/gfx/hum%da.t3x", look);
	s->a = C2D_SpriteSheetLoad(path);
	snprintf(path, sizeof path, "romfs:/gfx/hum%db.t3x", look);
	s->b = C2D_SpriteSheetLoad(path);
	if (!s->a || !s->b || C2D_SpriteSheetCount(s->a) < 20 || C2D_SpriteSheetCount(s->b) < 20) {
		note_fail(path);
		free_human(s);
		return 0;
	}
	for (int i = 0; i < 20; i++) {
		s->img[i] = C2D_SpriteSheetGetImage(s->a, i);
		s->img[20 + i] = C2D_SpriteSheetGetImage(s->b, i);
	}
	s->look = look;
	return 1;
}

// ---------- ruta al azar ----------
static void shuffle_ints(int *a, int n)
{
	for (int i = n - 1; i > 0; i--) {
		int j = (int)(rnd() * (i + 1));
		if (j > i) j = i;
		int t = a[i]; a[i] = a[j]; a[j] = t;
	}
}

static int deck[30], nd = 0, person = 0;

static void take_looks(Stop *st, int n)
{
	st->n_humans = n;
	for (int h = 0; h < n; h++) st->looks[h] = deck[person++ % nd];
}

static void make_route(void)
{
	// mazo de caras: la primera es el hombre de oficina, el resto mezclado
	int rest[9];
	nd = 0; person = 0;
	for (int i = 0; i < 9; i++) rest[i] = i + 1;
	shuffle_ints(rest, 9);
	deck[nd++] = 0;
	for (int i = 0; i < 9; i++) deck[nd++] = rest[i];
	int again[10];
	for (int i = 0; i < 10; i++) again[i] = deck[i];
	shuffle_ints(again, 10);
	for (int i = 0; i < 10; i++) deck[nd++] = again[i];

	// monstruos de esta partida: los 4 basicos y entre 5 y 8 de los otros 8
	int newm[8] = {4, 5, 6, 7, 8, 9, 10, 11};
	shuffle_ints(newm, 8);
	int ents[16], ne = 0;
	for (int i = 0; i < 4; i++) ents[ne++] = i;
	int extra = 5 + (int)(rnd() * 4.0f);
	if (extra > 8) extra = 8;
	for (int i = 0; i < extra; i++) ents[ne++] = newm[i];
	shuffle_ints(ents, ne);

	// imitadores "pintados": espiral, cerebro, cuello, boca (cada uno una sola vez)
	int paint[4] = {0, 1, 2, 3};
	shuffle_ints(paint, 4);
	int pp = 0;

	Stop pend[32];
	int npend = 0;
	int seats = MAX_RESCUES - 1;                 // la primera persona (piso 48) ya cuenta

	// grupos de gente, cada uno con su perseguidor
	int groups[12], ng = 0;
	groups[ng++] = 2; groups[ng++] = 3;
	int singles = 4 + (int)(rnd() * 3.0f);
	for (int i = 0; i < singles; i++) groups[ng++] = 1;
	shuffle_ints(groups, ng);
	for (int i = 0; i < ng; i++) seats -= groups[i];

	// primero el tutorial: la persona del piso 48 y el imitador del piso 45
	n_route = 0;
	{
		Stop t = {48, 0, {0, 0, 0}, 0, 0, 0, 0, -1, 0, 0};
		take_looks(&t, 1);
		route[n_route++] = t;
		Stop m = {45, 0, {0, 0, 0}, 0, 0, 0, 0, paint[pp++], 1, (int)(rnd() * 2.0f) & 1};
		route[n_route++] = m;
	}

	for (int i = 0; i < ng; i++) {
		Stop st = {0, 0, {0, 0, 0}, 1, (i == 0) ? MON_RUNNER : ents[--ne], 0, 0, -1, 0, 0};
		st.late = (i == 1) || (i > 1 && rnd() < 0.35f);
		take_looks(&st, groups[i]);
		pend[npend++] = st;
	}
	// los monstruos que sobran llegan solos
	for (int i = 0; i < ne; i++) {
		Stop st = {0, 0, {0, 0, 0}, 0, ents[i], 0, 1, -1, 0, 0};
		pend[npend++] = st;
	}
	// impostores: a veces entran con una persona verdadera, a veces llegan solos
	int impostors = 1 + (int)(rnd() * 3.0f);
	for (int i = 0; i < impostors && pp < 4; i++) {
		Stop st = {0, 0, {0, 0, 0}, 0, 0, 0, 0, paint[pp++], 1, (int)(rnd() * 2.0f) & 1};
		if (seats > 1 && rnd() < 0.45f) { st.mim_mode = 2; take_looks(&st, 1); seats--; }
		pend[npend++] = st;
	}
	// el resto de las personas, en grupos de 1 o 2
	while (seats > 0 && npend < 30) {
		int c = (seats > 1 && rnd() < 0.5f) ? 2 : 1;
		Stop st = {0, 0, {0, 0, 0}, 0, 0, 0, 0, -1, 0, 0};
		take_looks(&st, c);
		pend[npend++] = st;
		seats -= c;
	}
	int empties = (int)(rnd() * 3.0f);
	for (int i = 0; i < empties && npend < 30; i++) {
		Stop st = {0, 0, {0, 0, 0}, 0, 0, 0, 0, -1, 0, 0};
		pend[npend++] = st;
	}

	// el gigante con motosierra llega en un piso al azar, solo
	{
		Stop st = {0, 0, {0, 0, 0}, 0, 0, 0, 1, -1, 0, 0, 1};
		pend[npend++] = st;
	}

	// el guardia falso toma uno de los imitadores; el senuelo va delante de un perseguidor
	int slots[32], nslots = 0;
	for (int i = 0; i < npend; i++) {
		if (pend[i].mim_mode == 1 || pend[i].mim_mode == 2) {
			if (pend[i].mim_mode == 2 && pend[i].looks[0] == 8) continue;
			slots[nslots++] = i;
		}
	}
	int pick = (int)(rnd() * (nslots + 1));
	int left[5], nl = 0;
	for (int i = pp; i < 4; i++) left[nl++] = paint[i];
	int decoy_anom, decoy_look;
	if (pick < nslots) {
		int i = slots[pick];
		left[nl++] = pend[i].mim;
		pend[i].mim = MIM_VEIL; pend[i].mim_look = 8;
		decoy_anom = left[(int)(rnd() * nl) % nl];
		decoy_look = (int)(rnd() * 2.0f) & 1;
	} else {
		decoy_anom = MIM_VEIL; decoy_look = 8;
	}
	int solo_idx[32], nsolo = 0;
	for (int i = 0; i < npend; i++) if (pend[i].solo) solo_idx[nsolo++] = i;
	if (nsolo > 0) {
		int i = solo_idx[(int)(rnd() * nsolo) % nsolo];
		pend[i].solo = 0; pend[i].mim_mode = 3; pend[i].mim = decoy_anom; pend[i].mim_look = decoy_look;
	}

	// pisos libres, mezclados (el 48 y el 45 ya estan ocupados)
	int floors[48], nf = 0;
	for (int f = 2; f <= 47; f++) if (f != 45) floors[nf++] = f;
	shuffle_ints(floors, nf);
	int taken[52] = {0};
	taken[48] = 1; taken[45] = 1;
	// el que rompe la puerta solo aparece en un piso de apartamentos
	{
		int cand[48], nc = 0;
		for (int f = 2; f <= 47; f++)
			if (f != 45 && HALLWAYS[f - 2] == H_APARTMENT && !taken[f]) cand[nc++] = f;
		if (nc > 0) {
			Stop st = {cand[(int)(rnd() * nc) % nc], 0, {0, 0, 0}, 0, 0, 0, 1, -1, 0, 0, 2};
			taken[st.floor] = 1;
			route[n_route++] = st;
		}
	}
	int order[32];
	for (int i = 0; i < npend; i++) order[i] = i;
	shuffle_ints(order, npend);
	for (int e = 0; e < npend && n_route < MAX_STOPS; e++) {
		int pk = -1;
		if (rnd() < 0.75f) {
			for (int i = 0; i < nf; i++) {
				int f = floors[i];
				if (!taken[f] && !taken[f + 1] && !taken[f - 1]) { pk = i; break; }
			}
		}
		if (pk < 0) for (int i = 0; i < nf; i++) if (!taken[floors[i]]) { pk = i; break; }
		if (pk < 0) break;
		taken[floors[pk]] = 1;
		Stop st = pend[order[e]];
		st.floor = floors[pk];
		route[n_route++] = st;
	}
}

static void init_monster_visitor(Visitor *v, int type, int look, int pursuing)
{
	const MonType *m = &MONS[type];
	int side = (look % 2) ? 1 : -1;
	v->kind = V_MONSTER; v->slot = 0; v->mon = type; v->look = look; v->pursuing = pursuing;
	v->cycles = m->cycles;
	v->progress = 0.0f; v->board = 0.0f;
	v->entered = v->rejected = v->blocked = 0;
	if (m->wide) v->lane = 0.0f;
	else if (pursuing) v->lane = side * 0.46f;
	else v->lane = side * 0.38f;
	if (m->is_runner) v->lane = side * 0.46f;
}

static float monster_steps(int type, float start)
{
	const MonType *m = &MONS[type];
	if (m->is_runner) return 15.0f;
	if (m->stride > 0.0f) {
		float s = 2.0f * floorf((start - 1.57f) / (2.0f * m->stride) + 0.5f);
		return s < 4.0f ? 4.0f : s;
	}
	return 0.0f;
}

static void init_mimic_visitor(Visitor *v, int anomaly, int look)
{
	int side = (look % 2) ? 1 : -1;
	v->kind = V_MIMIC; v->slot = 0; v->look = look;
	v->mon = (anomaly == MIM_VEIL) ? 8 : anomaly * 2 + (look % 2);   // cual hoja de imagenes
	v->progress = 0.0f; v->board = 0.0f;
	v->entered = v->rejected = v->blocked = 0;
	v->start = HUMAN_START_DEPTH;
	v->lane = side * 0.38f;
}

static void free_stop_assets(void)
{
	for (int i = 0; i < 3; i++) free_human(&hslot[i]);
	free_monster();
	free_mimic();
	free_special();
}

static void setup_stop(int floor)
{
	free_stop_assets();
	const Stop *s = &route[route_index(floor)];
	encounter = 0; open_time = 0.0f; door = 0.0f; n_vis = 0;
	cur_solo = s->solo;
	cur_reveal = 0.0f;
	arr_t = 0.0f;
	if (s->special) {                                          // gigante con motosierra o el que rompe la puerta
		free_monster(); free_mimic();
		Visitor *v = &vis[n_vis++];
		*v = (Visitor){0};
		v->start = HUMAN_START_DEPTH;
		v->lane = 0.0f;
		if (s->special == 1) {
			v->kind = V_GIANT; v->mon = 0;
			v->delay = 2.0f; v->duration = SPEC_RUSH;
			cur_reveal = 0.5f;
		} else {
			v->kind = V_BREACH; v->mon = 1;
			v->delay = 1.6f; v->duration = BREAK_RUSH;
			cur_reveal = 0.8f;
		}
		cur_solo = 1;
		if (!load_special(v->mon)) load_failed = 1;
		return;
	}
	free_special();
	float finish = 0.0f;
	for (int i = 0; i < s->n_humans; i++) {
		Visitor *v = &vis[n_vis++];
		*v = (Visitor){0};
		v->kind = V_HUMAN; v->look = s->looks[i]; v->slot = i;
		v->delay = 0.08f + i * 0.22f;
		v->duration = ((v->look == 3 || v->look == 4) ? 3.05f : 2.65f) + rnd() * 0.16f + i * 0.12f;
		v->start = HUMAN_START_DEPTH + i * 1.25f;
		v->lane = s->n_humans > 1 ? (i % 2 ? 0.25f : -0.30f) : (v->look % 2 ? 0.38f : -0.38f);
		if (v->delay + v->duration > finish) finish = v->delay + v->duration;
		if (!load_human(&hslot[i], v->look)) load_failed = 1;
	}
	if (s->mim_mode == 1) {                                   // imitador solo
		Visitor *v = &vis[n_vis++];
		*v = (Visitor){0};
		init_mimic_visitor(v, s->mim, s->mim_look);
		v->delay = 0.12f; v->duration = 3.35f;
		if (!load_mimic(v->mon)) load_failed = 1;
	} else if (s->mim_mode == 2) {                           // imitador que entra con una persona
		Visitor *v = &vis[n_vis++];
		*v = (Visitor){0};
		int last_look = s->looks[s->n_humans - 1];
		init_mimic_visitor(v, s->mim, (last_look % 2) ? 0 : 1);
		v->delay = 0.4f; v->duration = finish + 1.97f - v->delay;
		if (!load_mimic(v->mon)) load_failed = 1;
	} else if (s->mim_mode == 3) {                           // senuelo delante de un perseguidor
		Visitor *d = &vis[n_vis++];
		*d = (Visitor){0};
		init_mimic_visitor(d, s->mim, s->mim_look);
		int side = (s->mim_look % 2) ? 1 : -1;
		d->delay = 0.60f; d->duration = 3.2f; d->lane = side * 0.47f;
		Visitor *h = &vis[n_vis++];
		*h = (Visitor){0};
		init_monster_visitor(h, s->mon, side > 0 ? 0 : 1, 1);
		if (!MONS[s->mon].wide) h->lane = -side * 0.64f;
		h->delay = 0.4f; h->duration = 4.0f; h->start = MON_START_DEPTH;
		h->steps = monster_steps(s->mon, h->start);
		if (!load_mimic(d->mon) || !load_monster(s->mon)) load_failed = 1;
	} else if (s->monster && s->n_humans > 0) {
		int last_look = s->looks[s->n_humans - 1];
		Visitor *v = &vis[n_vis++];
		*v = (Visitor){0};
		init_monster_visitor(v, s->mon, (last_look % 2) ? 0 : 1, 1);
		v->delay = s->late ? 1.35f : 0.4f;
		v->duration = finish + 1.97f - v->delay;
		v->start = MON_START_DEPTH;
		v->steps = monster_steps(s->mon, v->start);
		if (!load_monster(s->mon)) load_failed = 1;
	} else if (s->solo) {
		Visitor *v = &vis[n_vis++];
		*v = (Visitor){0};
		init_monster_visitor(v, s->mon, rnd() < 0.5f ? 0 : 1, 0);
		float speed = (s->mon == 7) ? 2.4f : 2.87f;
		v->delay = 0.0f;
		v->duration = SOLO_DURATION;
		v->start = 1.57f + speed * SOLO_DURATION;
		float cyc = roundf(MONS[s->mon].cycles * SOLO_DURATION / 4.0f);
		v->cycles = cyc < 1.0f ? 1 : (int)cyc;
		if (MONS[s->mon].is_runner) v->cycles = 1;
		v->steps = monster_steps(s->mon, v->start);
		if (!load_monster(s->mon)) load_failed = 1;
	}
}

// ---------- reglas ----------
static unsigned total_rescued;
static int save_pending;
static int audio_ok = 0, sound_on = 1;
static int atk_crash = 0;
enum { S_ARRIVE, S_ATTACK, S_BELL, S_BGM, S_BLOCKED, S_BOARD, S_BREACH, S_BUTTON, S_CEILING, S_CRASH,
       S_DOORCLOSE, S_DOOROPEN, S_DOORSLAM, S_LATCH, S_MOTOR, S_SAW, S_SEAL,
       S_STEP0, S_STEP1, S_STEP2, S_STEP3, S_STOMP0, S_STOMP1, S_STOMP2, S_STOMP3, N_SND };
static void sfx(int id, float vol);
static void door_snd(int id, float vol);
static void ach_unlock(int i);
static void on_block(const Visitor *v, float margin);

static void advance_visitors(float dt)
{
	open_time += dt;
	for (int i = 0; i < n_vis; i++) {
		Visitor *v = &vis[i];
		if (v->entered && v->kind == V_HUMAN) v->board += dt;
		if (v->entered || v->rejected) continue;
		v->progress = clamp01((open_time - v->delay) / v->duration);
		if (v->progress < 1.0f) continue;
		int space = v->kind != V_HUMAN || rescued < MAX_RESCUES;
		float gap = (v->kind == V_GIANT) ? GIANT_GAP : DOOR_GAP;
		if (door > gap && space) {
			v->entered = 1;
			if (v->kind == V_HUMAN) {
				rescued++; v->board = 0.0f;
				sfx(S_BOARD, 0.45f);
				ach_unlock(0);
				total_rescued++; save_pending = 1;
				if (total_rescued >= 50) ach_unlock(11);
				if (total_rescued >= 100) ach_unlock(12);
				if (rescued >= 8) ach_unlock(8);
				if (rescued >= MAX_RESCUES) ach_unlock(9);
			}
			else {
				state = ST_ATTACK; atk_timer = 0.0f; atk_idx = i; atk_crash = 0;
				if (v->kind != V_GIANT) sfx(S_ATTACK, 1.0f);
				return;
			}
		} else {
			v->rejected = 1; v->blocked = 1;
			if (v->kind != V_HUMAN) {
				impact = 0.18f; on_block(v, gap - door);
				if (v->kind == V_BREACH || v->kind == V_GIANT) kick = 0.44f;
			}
		}
	}
}

static void advance_rejected(float dt)
{
	int any = 0;
	for (int i = 0; i < n_vis; i++)
		if (vis[i].rejected && !vis[i].blocked && !vis[i].entered) any = 1;
	if (!any) return;
	open_time += dt;
	for (int i = 0; i < n_vis; i++) {
		Visitor *v = &vis[i];
		if (!(v->rejected && !v->blocked && !v->entered)) continue;
		v->progress = clamp01((open_time - v->delay) / v->duration);
		if (v->progress >= 1.0f) {
			v->blocked = 1;
			if (v->kind != V_HUMAN) on_block(v, 1.0f);
			if (v->kind != V_HUMAN && state != ST_TRAVEL) impact = 0.18f;
			if ((v->kind == V_BREACH || v->kind == V_GIANT) && state != ST_TRAVEL) kick = 0.44f;
		}
	}
}

// ====================== interfaz de la pantalla tactil ======================
typedef struct { float x, y, w, h; } Rect;
enum { U_START = 0, U_GUIDE, U_ACH, U_LOGO, U_BACK, U_NEXT, U_CLOSE, U_RETRY, U_TITLE, U_SND_ON, U_SND_OFF, U_SND_NA, U_COUNT };
static C2D_Image ui[U_COUNT];
static C2D_TextBuf textbuf;
static int show_fps = 1, fps_value = 0;

static const Rect R_START = {50, 30, 220, 40};
static const Rect R_GUIDE = {50, 76, 220, 40};
static const Rect R_ACH   = {50, 122, 220, 40};
static const Rect R_LOGO  = {50, 168, 220, 40};
static const Rect R_BACK  = {10, 196, 110, 36};
static const Rect R_NEXT  = {200, 196, 110, 36};
static const Rect R_CLOSE = {40, 100, 240, 84};
static const Rect R_RETRY = {15, 150, 140, 40};
static const Rect R_TITLE = {165, 150, 140, 40};
static const Rect R_SND   = {222, 2, 94, 24};

static int hit(const Rect *r, int tx, int ty)
{
	return tx >= r->x && tx < r->x + r->w && ty >= r->y && ty < r->y + r->h;
}

static void draw_button(int id, const Rect *r, float alpha)
{
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	C2D_DrawImageAt(ui[id], r->x, r->y, 0.0f, &tint, 1.0f, 1.0f);
}

static void draw_text(const char *str, float x, float y, float scale, u32 color)
{
	C2D_Text t;
	C2D_TextParse(&t, textbuf, str);
	C2D_TextOptimize(&t);
	C2D_DrawText(&t, C2D_WithColor, x, y, 0.0f, scale, scale, color);
}

static void draw_text_center(const char *str, float y, float scale, u32 color)
{
	C2D_Text t;
	float w, h;
	C2D_TextParse(&t, textbuf, str);
	C2D_TextOptimize(&t);
	C2D_TextGetDimensions(&t, scale, scale, &w, &h);
	C2D_DrawText(&t, C2D_WithColor, (320.0f - w) * 0.5f, y, 0.0f, scale, scale, color);
}

// ====================== logros y partida guardada ======================
#define N_ACH 13
static const char *ACH_NAME[N_ACH] = {
	"First Rescue", "Welcome Aboard", "Not Today", "Fake Smile", "Cutting It Close",
	"Speed Demon", "Night Watch", "Ground Floor", "Half Saved", "Everyone Survived",
	"Elevator Veteran", "Lifeguard", "Guardian Angel"
};
static const char *ACH_DESC[N_ACH] = {
	"Rescue your first person.",
	"Get caught for the first time.",
	"Seal a monster out of the elevator.",
	"Seal a mimic out of the elevator.",
	"Seal a threat out with almost no time left.",
	"Seal the runner out.",
	"Seal out the fake security guard.",
	"Reach floor 1.",
	"Rescue 8 people in a single run.",
	"Rescue all 15 people.",
	"Play for a total of 1 hour.",
	"Rescue 50 people in total.",
	"Rescue 100 people in total."
};
#define SAVE_DIR "sdmc:/3ds/LastElevator3DS"
#define SAVE_FILE "sdmc:/3ds/LastElevator3DS/save.txt"
static unsigned ach_mask = 0;
static int save_pending = 0;
static unsigned total_rescued = 0;
static double play_seconds = 0.0;
static int ach_page = 0;
static int toast_q[16], toast_n = 0, toast_cur = -1;
static float toast_t = 0.0f;

static void save_game(void)
{
	mkdir("sdmc:/3ds", 0777);
	mkdir(SAVE_DIR, 0777);
	FILE *f = fopen(SAVE_FILE, "w");
	if (f) { fprintf(f, "%u %u %u %d\n", ach_mask, total_rescued, (unsigned)play_seconds, sound_on); fclose(f); }
}

static void load_game(void)
{
	FILE *f = fopen(SAVE_FILE, "r");
	if (!f) return;
	unsigned m = 0, tr = 0, ps = 0;
	int so = 1;
	int n = fscanf(f, "%u %u %u %d", &m, &tr, &ps, &so);
	if (n >= 1) ach_mask = m & ((1u << N_ACH) - 1u);
	if (n >= 2) total_rescued = tr;
	if (n >= 3) play_seconds = ps;
	if (n >= 4) sound_on = so ? 1 : 0;
	fclose(f);
}

static void ach_unlock(int i)
{
	if (i < 0 || i >= N_ACH || (ach_mask & (1u << i))) return;
	ach_mask |= 1u << i;
	save_pending = 1;          // se guarda despues, en un momento tranquilo
	if (toast_n < 16) toast_q[toast_n++] = i;
}

static int ach_count(void)
{
	int n = 0;
	for (int i = 0; i < N_ACH; i++) if (ach_mask & (1u << i)) n++;
	return n;
}

// El juego avisa cuando algo que quiso entrar se queda afuera
static void on_block(const Visitor *v, float margin)
{
	if (v->kind == V_GIANT || v->kind == V_BREACH) sfx(S_DOORSLAM, 1.0f); else if (v->kind != V_HUMAN) sfx(S_BLOCKED, 0.85f);
	if (v->kind == V_MONSTER) {
		if (mt(v)->is_runner) ach_unlock(5); else ach_unlock(2);
	} else if (v->kind == V_MIMIC) {
		if (v->mon == 8) ach_unlock(6); else ach_unlock(3);
	} else if (v->kind == V_GIANT || v->kind == V_BREACH) {
		ach_unlock(2);
	}
	if (margin >= 0.0f && margin < 0.12f) ach_unlock(4);
}

// ====================== temblor de pantalla ======================
// Retumbo mientras el gigante o el de las tres caras corren hacia el elevador,
// golpe al aterrizar y sacudida fuerte durante el ataque (todo en pixeles de la pantalla de arriba).
static void camera_shake(float *vx, float *vy)
{
	*vx = 0.0f; *vy = 0.0f;
	if (kick > 0.0f) {                                   // golpe contra la puerta
		float tk = 0.44f - kick;
		float fr = fminf(1.0f, (0.44f - tk) / 0.12f);
		float force = 1.32f * (1.0f - expf(-120.0f * tk)) * expf(-8.8f * tk) * fr * fr;
		*vx += -6.8f * force * sinf(40.0f * tk + 0.27f) * 0.625f * 1.6f;
		*vy += -10.6f * force * cosf(59.0f * (tk - 0.018f)) * 0.625f * 1.6f;
	}
	if (state == ST_ATTACK && atk_idx >= 0 && atk_idx < n_vis) {   // sacudida durante el ataque
		const Visitor *a = &vis[atk_idx];
		float big = (a->kind == V_GIANT || a->kind == V_BREACH) ? 1.0f : 0.45f;
		float t = atk_timer;
		float amp = 7.0f * big * (1.0f - 0.5f * clamp01(t / 1.2f));
		if (t < 1.4f) {
			*vx += amp * sinf(t * 83.0f);
			*vy += amp * cosf(t * 71.0f);
		}
	}
	if (encounter && (state == ST_OPENING || state == ST_OPEN || state == ST_CLOSING)) {
		for (int i = 0; i < n_vis; i++) {
			const Visitor *v = &vis[i];
			if (v->entered || v->blocked) continue;
			if (v->kind != V_GIANT && v->kind != V_BREACH) continue;
			float age = open_time - v->delay;
			if (v->kind == V_GIANT) {
				if (age >= 0.0f && age < 0.4f)                    // aterrizaje
					*vy += 9.0f * expf(-age * 13.0f) * sinf(54.0f * age);
				if (age >= 0.0f && age < SPEC_RUSH) {            // pasos pesados
					float q = age / SPEC_RUSH;
					float amp = 0.5f + 3.2f * q * q;
					*vy += amp * sinf(age * 38.0f);
					*vx += amp * 0.5f * sinf(age * 27.0f);
				}
			} else if (age >= 0.0f && age < BREAK_RUSH) {       // 7 pasos que se hacen mas fuertes
				float beat = age / BREAK_RUSH * 7.0f;
				float local = (beat - floorf(beat)) * (BREAK_RUSH / 7.0f);
				float amp = (0.65f + 2.15f * powf(beat / 7.0f, 1.35f)) * 1.0f;
				if (local < 0.136f) *vy += amp * 1.6f * sinf(3.14159f * local / 0.068f) * expf(-16.0f * local) * 4.0f;
			}
		}
	}
}

// ====================== sonido (ndsp) ======================
static const char *SND_FILE[N_SND] = {
	"arrive", "attack", "bell", "bgm", "blocked", "board", "breach", "button", "ceiling", "crash",
	"door-close", "door-open", "door-slam", "latch", "motor", "saw", "seal",
	"step-0", "step-1", "step-2", "step-3", "stomp-0", "stomp-1", "stomp-2", "stomp-3"
};
typedef struct { s16 *buf; u32 frames; } Snd;
static Snd snd[N_SND];
static ndspWaveBuf wbuf[24];
enum { CH_BGM = 0, CH_MOTOR = 1, CH_SAW = 2, CH_DOOR = 3, CH_SFX0 = 4, N_SFX_CH = 8 };
static int sfx_next = 0, step_idx = 0;
static int bgm_playing = 0, motor_playing = 0, saw_playing = 0;
static float music_vol = 0.3f, motor_vol = 0.0f;

static int load_snd(int id)
{
	char path[64];
	snprintf(path, sizeof path, "romfs:/audio/%s.bin", SND_FILE[id]);
	FILE *f = fopen(path, "rb");
	if (!f) return 0;
	fseek(f, 0, SEEK_END);
	long sz = ftell(f);
	fseek(f, 0, SEEK_SET);
	s16 *b = (s16 *)linearAlloc(sz);
	if (!b) { fclose(f); return 0; }
	size_t got = fread(b, 1, sz, f);
	fclose(f);
	if ((long)got != sz) { linearFree(b); return 0; }
	DSP_FlushDataCache(b, sz);
	snd[id].buf = b;
	snd[id].frames = (u32)(sz / 2);
	return 1;
}

static void audio_init(void)
{
	if (R_FAILED(ndspInit())) { audio_ok = 0; return; }
	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	for (int i = 0; i < N_SND; i++) load_snd(i);
	audio_ok = 1;
}

static void chan_vol(int ch, float vol)
{
	float mix[12];
	memset(mix, 0, sizeof mix);
	mix[0] = mix[1] = vol;
	ndspChnSetMix(ch, mix);
}

static void chan_stop(int ch)
{
	ndspChnWaveBufClear(ch);
	ndspChnReset(ch);
}

static void chan_play_r(int ch, int id, float vol, int loop, float rate)
{
	if (!audio_ok || !sound_on || !snd[id].buf) return;
	ndspChnWaveBufClear(ch);
	ndspChnReset(ch);
	ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
	ndspChnSetRate(ch, 24000.0f * rate);
	ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
	chan_vol(ch, vol);
	memset(&wbuf[ch], 0, sizeof wbuf[ch]);
	wbuf[ch].data_vaddr = snd[id].buf;
	wbuf[ch].nsamples = snd[id].frames;
	wbuf[ch].looping = loop ? 1 : 0;
	wbuf[ch].status = NDSP_WBUF_DONE;
	ndspChnWaveBufAdd(ch, &wbuf[ch]);
}

static void chan_play(int ch, int id, float vol, int loop) { chan_play_r(ch, id, vol, loop, 1.0f); }

static void sfx_r(int id, float vol, float rate)
{
	if (vol > 1.0f) vol = 1.0f;
	chan_play_r(CH_SFX0 + (sfx_next++ % N_SFX_CH), id, vol, 0, rate);
}

static void sfx(int id, float vol) { sfx_r(id, vol, 1.0f); }

static void door_snd(int id, float vol) { chan_play(CH_DOOR, id, vol, 0); }

static void audio_stop_all(void)
{
	if (!audio_ok) return;
	for (int c = 0; c < CH_SFX0 + N_SFX_CH; c++) chan_stop(c);
	bgm_playing = motor_playing = saw_playing = 0;
}

static void audio_shutdown(void)
{
	if (!audio_ok) return;
	audio_stop_all();
	ndspExit();
	for (int i = 0; i < N_SND; i++) if (snd[i].buf) { linearFree(snd[i].buf); snd[i].buf = NULL; }
	audio_ok = 0;
}

static const float STEP_GAIN[13] = {1.0f, 1.0f, 1.0f, 1.0f, 1.08f, 1.0f, 1.0f, 0.8f, 1.05f, 0.75f, 0.4f, 0.7f, 1.0f};

static int walker_beat(const Visitor *v)
{
	float p = clamp01(v->progress);
	if (v->kind == V_HUMAN) return (int)floorf(human_steps(v) * p);
	if (v->kind == V_MIMIC) return (int)floorf(6.0f * p + 0.5f);
	if (v->kind == V_MONSTER) {
		float st = v->steps > 0.0f ? v->steps : (float)(v->cycles * 4);
		return (int)floorf(st * approach_fraction(v, p));
	}
	return 0;
}

// Se llama una vez por cuadro: musica, motor, pasos y sonidos de los dos gigantes
static void audio_update(float dt)
{
	if (!audio_ok) return;
	if (!sound_on) {
		if (bgm_playing || motor_playing || saw_playing) audio_stop_all();
		return;
	}

	// musica de fondo: mas baja cuando hay tension
	float target = 0.42f;
	if (state == ST_TITLE || state == ST_HELP || state == ST_ACH) target = 0.30f;
	else if (state == ST_ATTACK || state == ST_LOST) target = 0.035f;
	else if (state == ST_EXIT || state == ST_DONE) target = 0.28f;
	else if (state == ST_ARRIVE || state == ST_OPENING || state == ST_OPEN || state == ST_CLOSING) target = 0.12f;
	music_vol += (target - music_vol) * fminf(1.0f, dt * 5.5f);
	if (!bgm_playing) { chan_play(CH_BGM, S_BGM, music_vol, 1); bgm_playing = 1; }
	else chan_vol(CH_BGM, music_vol);

	// motor del elevador mientras baja
	float mtarget = (state == ST_TRAVEL) ? 0.4f : 0.0f;
	motor_vol += (mtarget - motor_vol) * fminf(1.0f, dt * (mtarget > 0.0f ? 3.3f : 13.0f));
	if (motor_vol > 0.01f) {
		if (!motor_playing) { chan_play(CH_MOTOR, S_MOTOR, motor_vol, 1); motor_playing = 1; }
		else chan_vol(CH_MOTOR, motor_vol);
	} else if (motor_playing) { chan_stop(CH_MOTOR); motor_playing = 0; }

	// golpe de impacto un instante despues de que salta el monstruo
	if (state == ST_ATTACK && !atk_crash && atk_timer >= 0.30f) { atk_crash = 1; sfx(S_CRASH, 0.62f); }

	// sonidos propios de cada visitante
	int saw_want = 0;
	float saw_level = 0.0f;
	if (encounter && (state == ST_OPENING || state == ST_OPEN || state == ST_CLOSING ||
	                  state == ST_DEPART || state == ST_TRAVEL || state == ST_ATTACK)) {
		for (int i = 0; i < n_vis; i++) {
			Visitor *v = &vis[i];
			float age = open_time - v->delay;
			if (v->kind == V_GIANT) {
				if (age >= -SPEC_FALL && !(v->sf & 1)) { v->sf |= 1; sfx(S_CEILING, 0.57f); }
				if (age >= 0.0f && !(v->sf & 2)) { v->sf |= 2; sfx(S_CRASH, 0.76f); }
				if (age >= 0.0f && age < SPEC_RUSH && !v->entered) {      // pasos pesados del gigante
					float gt = clamp01((age - 0.09f) / (SPEC_RUSH - 0.09f)) * 6.0f;
					int gb = (int)floorf(gt);
					if (gb > v->last_beat) {
						v->last_beat = gb;
						float gn = clamp01(age / SPEC_RUSH);
						float glvl = 0.68f * (0.07f + 0.93f * gn * gn) * (0.25f + 0.75f * sqrtf(door)) * 1.32f;
						sfx_r(S_STEP0 + (step_idx++ & 3), glvl, 0.9f);
					}
				}
				if (age >= 0.0f && age < 2.19f && !v->entered) {
					float open = door;
					saw_want = 1;
					saw_level = (0.19f + 0.58f * v->progress * v->progress) * (0.31f + 0.69f * open);
				}
				if (v->entered) { saw_want = 1; saw_level = 0.77f; }
			} else if (v->kind == V_BREACH) {
				if (age >= 0.0f && !(v->sf & 1)) { v->sf |= 1; sfx(S_BREACH, 0.87f); }
				if (age >= 0.0f && age < BREAK_RUSH && !v->entered) {
					int b = (int)floorf(age / BREAK_RUSH * 7.0f) + 1;
					if (b > v->last_beat) {
						v->last_beat = b;
						float near = (float)(b - 1) / 6.0f;
						float lvl = 0.18f * powf(5.5f, near) * (0.45f + 0.55f * sqrtf(door));
						sfx(S_STOMP0 + ((b - 1) % 4), lvl);
					}
				}
			} else if (!v->entered && v->progress > 0.0f && v->progress < 1.0f &&
			           (v->kind == V_HUMAN || v->kind == V_MIMIC || v->kind == V_MONSTER)) {
				int b = walker_beat(v);
				if (b > v->last_beat) {
					v->last_beat = b;
					float near = (v->kind == V_MONSTER) ? approach_fraction(v, v->progress) : clamp01(v->progress);
					int runner = (v->kind == V_MONSTER && (mt(v)->is_runner || v->pursuing));
					float weight = (v->kind == V_MONSTER) ? STEP_GAIN[v->mon] : 1.0f;
					float lvl = (runner ? 0.68f : 0.36f) * (0.07f + 0.93f * near * near) *
					            (0.25f + 0.75f * sqrtf(door)) * weight;
					sfx_r(S_STEP0 + (step_idx++ & 3), lvl, runner ? 0.9f : 1.0f);
				}
			}
		}
	}
	if (saw_want) {
		if (!saw_playing) { chan_play(CH_SAW, S_SAW, saw_level, 1); saw_playing = 1; }
		else chan_vol(CH_SAW, saw_level);
	} else if (saw_playing) { chan_stop(CH_SAW); saw_playing = 0; }
}

// ====================== luces que se apagan ======================
static float ramp(float u, float fade_in, float hold, float fade_out)
{
	if (u < 0.0f) return 0.0f;
	if (u < fade_in) return u / fade_in;
	u -= fade_in;
	if (u < hold) return 1.0f;
	u -= hold;
	if (u < fade_out) return 1.0f - u / fade_out;
	return 0.0f;
}

// Parpadeo muy rapido (0.1 segundos), justo cuando aparece el monstruo:
// Gigante: la luz se va UNA vez cuando empieza a caer del techo.
// Tres caras: la luz se va DOS veces, la primera cuando aparece y la segunda 0.25 s despues.
static float blackout_level(void)
{
	if (!encounter) return 0.0f;
	if (state != ST_OPENING && state != ST_OPEN && state != ST_CLOSING) return 0.0f;
	float d = 0.0f;
	for (int i = 0; i < n_vis; i++) {
		const Visitor *v = &vis[i];
		float age = open_time - v->delay;
		if (v->kind == V_GIANT) {
			d = fmaxf(d, ramp(age + SPEC_FALL, 0.015f, 0.07f, 0.015f));
		} else if (v->kind == V_BREACH) {
			d = fmaxf(d, ramp(age, 0.015f, 0.07f, 0.015f));
			d = fmaxf(d, ramp(age - 0.25f, 0.015f, 0.07f, 0.015f));
		}
	}
	return d;
}

// ====================== partida ======================
static void toggle_sound(void)
{
	if (!audio_ok) return;
	sound_on = !sound_on;
	if (!sound_on) audio_stop_all();
	save_pending = 1;
}

static void new_game(void)
{
	exit_open_snd = 0;
	state = ST_TITLE; position = 50.0f; top_floor = 50; door = 0.0f;
	rescued = 0; encounter = 0; n_vis = 0; impact = 0.0f; atk_idx = -1; cur_solo = 0;
	make_route();
}

static void start_run(void)
{
	new_game();
	state = ST_DEPART; timer = 0.0f;
}

static const u32 COL_TEXT = 0xFFC8DFE6;   // se arma abajo con C2D_Color32
#define TXT C2D_Color32(0xe6, 0xdf, 0xc8, 255)
#define TXT_DIM C2D_Color32(0x8a, 0x86, 0x78, 255)
#define TXT_ACC C2D_Color32(0xc8, 0xa3, 0x69, 255)

static void draw_bottom(int floor_shown)
{
	(void)COL_TEXT;
	if (show_fps) {
		char b[24];
		snprintf(b, sizeof b, "FPS: %d", fps_value);
		draw_text(b, 4.0f, 2.0f, 0.45f, TXT_ACC);
	}

	switch (state) {
	case ST_TITLE:
		draw_button(!audio_ok ? U_SND_NA : (sound_on ? U_SND_ON : U_SND_OFF), &R_SND, 1.0f);
		draw_button(U_START, &R_START, 1.0f);
		draw_button(U_GUIDE, &R_GUIDE, 1.0f);
		draw_button(U_ACH, &R_ACH, 1.0f);
		draw_button(U_LOGO, &R_LOGO, 1.0f);
		{
			char b[64];
			snprintf(b, sizeof b, "Logo: %s", LOGO_NAMES[logo_idx]);
			draw_text_center(b, 211.0f, 0.4f, TXT_DIM);
		}
		draw_text_center("3DS port: ThedarknessZs  |  Original: tesaguridesu", 224.0f, 0.36f, TXT_DIM);
		break;
	case ST_HELP:
		draw_text_center("HOW TO PLAY", 6.0f, 0.6f, TXT_ACC);
		{
			static const char *L[] = {
				"You ride the elevator down from floor 50 to",
				"floor 1. It stops on some floors and the",
				"doors open.",
				"",
				"Let in the people who run toward you.",
				"Rescue all 15 of them.",
				"",
				"Press CLOSE (or A) before whatever is chasing",
				"them reaches the doors. They need almost 1.5",
				"seconds to shut.",
				"",
				"If a monster or a mimic gets in, you lose.",
				"Mimics look like people: watch their faces",
				"and the way they walk.",
			};
			float y = 30.0f;
			for (unsigned i = 0; i < sizeof L / sizeof L[0]; i++) {
				if (L[i][0]) draw_text(L[i], 10.0f, y, 0.4f, TXT);
				y += L[i][0] ? 12.5f : 6.0f;
			}
		}
		draw_button(U_BACK, &R_BACK, 1.0f);
		break;
	case ST_ACH: {
		char b[48];
		snprintf(b, sizeof b, "ACHIEVEMENTS  %d / %d", ach_count(), N_ACH);
		draw_text_center(b, 4.0f, 0.55f, TXT_ACC);
		for (int k = 0; k < 4; k++) {
			int i = ach_page * 4 + k;
			if (i >= N_ACH) break;
			int got = (ach_mask >> i) & 1u;
			float y = 28.0f + k * 40.0f;
			snprintf(b, sizeof b, "%s %s", got ? "[X]" : "[  ]", ACH_NAME[i]);
			draw_text(b, 10.0f, y, 0.5f, got ? TXT_ACC : TXT_DIM);
			draw_text(ACH_DESC[i], 30.0f, y + 18.0f, 0.38f, got ? TXT : TXT_DIM);
		}
		snprintf(b, sizeof b, "Rescued in total: %u   Play time: %uh %02um", total_rescued,
		         (unsigned)(play_seconds / 3600.0), (unsigned)(fmod(play_seconds, 3600.0) / 60.0));
		draw_text_center(b, 180.0f, 0.36f, TXT_DIM);
		snprintf(b, sizeof b, "Page %d / %d", ach_page + 1, (N_ACH + 3) / 4);
		draw_text_center(b, 208.0f, 0.4f, TXT_DIM);
		draw_button(U_BACK, &R_BACK, 1.0f);
		draw_button(U_NEXT, &R_NEXT, 1.0f);
		break;
	}
	case ST_LOST:
	case ST_DONE: {
		char b[64];
		if (state == ST_LOST) {
			draw_text_center("YOU WERE CAUGHT", 40.0f, 0.65f, C2D_Color32(0xc8, 0x50, 0x40, 255));
			draw_text_center("It got into the elevator.", 78.0f, 0.45f, TXT);
		} else if (rescued >= MAX_RESCUES) {
			draw_text_center("EVERYONE SURVIVED", 40.0f, 0.65f, TXT_ACC);
		} else {
			draw_text_center("YOU REACHED FLOOR 1", 40.0f, 0.6f, TXT_ACC);
		}
		snprintf(b, sizeof b, "Rescued: %d / %d", rescued, MAX_RESCUES);
		draw_text_center(b, 104.0f, 0.55f, TXT);
		draw_button(U_RETRY, &R_RETRY, 1.0f);
		draw_button(U_TITLE, &R_TITLE, 1.0f);
		break;
	}
	default: {
		char b[48];
		snprintf(b, sizeof b, "Floor %d", floor_shown);
		draw_text(b, 8.0f, 22.0f, 0.65f, TXT);
		snprintf(b, sizeof b, "Rescued %d / %d", rescued, MAX_RESCUES);
		draw_text(b, 8.0f, 48.0f, 0.55f, TXT_ACC);
		int can = (state == ST_OPEN && door >= 1.0f);
		draw_button(U_CLOSE, &R_CLOSE, can ? 1.0f : 0.3f);
		if (can) draw_text_center("Close the doors in time!", 192.0f, 0.4f, TXT_DIM);
		break;
	}
	}

	// aviso de logro desbloqueado
	if (toast_cur >= 0) {
		C2D_DrawRectSolid(0.0f, 200.0f, 0.0f, 320.0f, 40.0f, C2D_Color32(10, 10, 12, 235));
		draw_text_center("Achievement unlocked!", 202.0f, 0.4f, TXT_ACC);
		draw_text_center(ACH_NAME[toast_cur], 216.0f, 0.55f, TXT);
	}
}

static void draw_top_scene(int floor_shown, float yoff, float t, float shift, float shake, float dark)
{
	const u32 black = C2D_Color32(0, 0, 0, 255);
	set_view(P_HALL);
	draw_floor(top_floor, yoff);
	if (top_floor > 1 && t > 0.0f) draw_floor(top_floor - 1, yoff + PITCH);
	if (encounter && n_vis > 0) draw_visitors(top_floor, yoff);

	if (dark > 0.0f) {                                      // se va la luz del pasillo
		set_view(P_HALL);
		C2D_DrawRectSolid(-30.0f, OFFY, 0.0f, SCR_W + 60.0f, IMG_H, C2D_Color32(0, 0, 0, (u8)(250.0f * dark)));
	}

	set_view(P_LEAF);
	C2D_DrawImageAt(layers[L_LEAF_L], -shift + shake, OFFY, 0.0f, NULL, 1.0f, 1.0f);
	C2D_DrawImageAt(layers[L_LEAF_R],  shift + shake, OFFY, 0.0f, NULL, 1.0f, 1.0f);
	set_view(P_FRAME);
	C2D_DrawImageAt(layers[L_FRAME], 0.0f, OFFY, 0.0f, NULL, 1.0f, 1.0f);
	draw_number(floor_shown);
	if (dark > 0.0f)                                        // la cabina tambien se oscurece un poco
		C2D_DrawRectSolid(-30.0f, OFFY, 0.0f, SCR_W + 60.0f, IMG_H, C2D_Color32(0, 0, 0, (u8)(120.0f * dark)));

	if (state == ST_TITLE || state == ST_HELP || state == ST_ACH) {
		set_view(0.0f);
		if (state != ST_TITLE) C2D_DrawRectSolid(-30.0f, 0.0f, 0.0f, SCR_W + 60.0f, SCR_H, C2D_Color32(0, 0, 0, 150));
		set_view(P_LOGO);
		C2D_DrawImageAt(logos[logo_idx], 50.0f, 40.0f, 0.0f, NULL, 1.0f, 1.0f);
	}

	if (state == ST_ATTACK || state == ST_LOST) {
		if (state == ST_ATTACK) draw_attack();
		set_view(0.0f);
		float fade = state == ST_LOST ? 1.0f : clamp01((atk_timer - 0.82f) / 0.85f);
		C2D_DrawRectSolid(-30.0f, -30.0f, 0.0f, SCR_W + 60.0f, SCR_H + 60.0f, C2D_Color32(4, 5, 6, (u8)(255.0f * fade)));
	} else {
		set_view(0.0f);
		C2D_DrawRectSolid(-30.0f, -30.0f, 0.0f, SCR_W + 60.0f, OFFY + 30.0f, black);
		C2D_DrawRectSolid(-30.0f, OFFY + IMG_H, 0.0f, SCR_W + 60.0f, SCR_H - OFFY - IMG_H + 30.0f, black);
	}
}

static void fatal_screen(C3D_RenderTarget *top, C3D_RenderTarget *bottom, const char *msg)
{
	while (aptMainLoop()) {
		hidScanInput();
		if (hidKeysDown() & KEY_START) break;
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		C2D_TextBufClear(textbuf);
		C2D_TargetClear(top, C2D_Color32(0, 0, 0, 255));
		C2D_TargetClear(bottom, C2D_Color32(16, 18, 20, 255));
		C2D_SceneBegin(bottom);
		draw_text(msg, 10.0f, 40.0f, 0.45f, TXT);
		draw_text("Press START to exit.", 10.0f, 120.0f, 0.45f, TXT_DIM);
		C3D_FrameEnd(0);
	}
}

int main(void)
{
	romfsInit();
	gfxInitDefault();
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
	C2D_Prepare();
	rng_state = (u32)osGetTime() | 1u;

	C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	C3D_RenderTarget *topR = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
	int stereo_on = 0;
	C3D_RenderTarget *bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	textbuf = C2D_TextBufNew(4096);

	C2D_SpriteSheet sLayers = C2D_SpriteSheetLoad("romfs:/gfx/layers.t3x");
	C2D_SpriteSheet sHalls1 = C2D_SpriteSheetLoad("romfs:/gfx/halls1.t3x");
	C2D_SpriteSheet sHalls2 = C2D_SpriteSheetLoad("romfs:/gfx/halls2.t3x");
	C2D_SpriteSheet sLogos = C2D_SpriteSheetLoad("romfs:/gfx/logos.t3x");
	C2D_SpriteSheet sUI = C2D_SpriteSheetLoad("romfs:/gfx/ui.t3x");
	int ok = sLayers && sHalls1 && sHalls2 && sLogos && sUI;
	if (ok && (C2D_SpriteSheetCount(sLayers) < L_COUNT ||
	    C2D_SpriteSheetCount(sHalls1) < 4 || C2D_SpriteSheetCount(sHalls2) < 4 ||
	    C2D_SpriteSheetCount(sLogos) < N_LOGOS || C2D_SpriteSheetCount(sUI) < U_COUNT)) ok = 0;

	if (!ok) {
		fatal_screen(top, bottom, "Could not load the game images (romfs:/gfx).");
		C2D_TextBufDelete(textbuf);
		C2D_Fini(); C3D_Fini(); gfxExit(); romfsExit();
		return 1;
	}

	for (int i = 0; i < L_COUNT; i++) layers[i] = C2D_SpriteSheetGetImage(sLayers, i);
	for (int i = 0; i < 4; i++) halls[i] = C2D_SpriteSheetGetImage(sHalls1, i);
	for (int i = 0; i < 4; i++) halls[4 + i] = C2D_SpriteSheetGetImage(sHalls2, i);
	for (int i = 0; i < N_LOGOS; i++) logos[i] = C2D_SpriteSheetGetImage(sLogos, i);
	for (int i = 0; i < U_COUNT; i++) ui[i] = C2D_SpriteSheetGetImage(sUI, i);

	const u32 black = C2D_Color32(0, 0, 0, 255);
	const u32 panel = C2D_Color32(16, 18, 20, 255);
	u64 last = osGetTime(), fps_last = last;
	int fps_count = 0;
	load_game();
	audio_init();
	new_game();

	while (aptMainLoop()) {
		hidScanInput();
		u32 down = hidKeysDown();
		if (down & KEY_START) break;
		if (down & KEY_SELECT) show_fps = !show_fps;
		if (down & KEY_L) toggle_sound();

		int tx = -1, ty = -1;
		if (down & KEY_TOUCH) {
			touchPosition tp;
			hidTouchRead(&tp);
			tx = tp.px; ty = tp.py;
		}

		u64 now = osGetTime();
		float dt = (now - last) / 1000.0f;
		last = now;
		if (dt > 0.1f) dt = 0.1f;
		impact = fmaxf(0.0f, impact - dt);
		kick = fmaxf(0.0f, kick - dt);
		if (save_pending && (state == ST_TITLE || state == ST_HELP || state == ST_ACH || state == ST_LOST || state == ST_DONE)) {
			save_game(); save_pending = 0;
		}

		if (state != ST_TITLE && state != ST_HELP && state != ST_ACH && !load_failed) {
			play_seconds += dt;
			if (play_seconds >= 3600.0) ach_unlock(10);
		}

		fps_count++;
		if (now - fps_last >= 1000) { fps_value = fps_count; fps_count = 0; fps_last = now; }

		// avisos de logros, uno por uno
		if (toast_cur >= 0) {
			toast_t -= dt;
			if (toast_t <= 0.0f) toast_cur = -1;
		}
		if (toast_cur < 0 && toast_n > 0) {
			toast_cur = toast_q[0];
			for (int i = 1; i < toast_n; i++) toast_q[i - 1] = toast_q[i];
			toast_n--;
			toast_t = 3.5f;
		}

		if (!load_failed) {
			switch (state) {
			case ST_TITLE:
				if ((down & KEY_A) || hit(&R_START, tx, ty)) { state = ST_DEPART; timer = 0.0f; }
				else if ((down & KEY_X) || hit(&R_GUIDE, tx, ty)) state = ST_HELP;
				else if (hit(&R_ACH, tx, ty)) { state = ST_ACH; ach_page = 0; }
				else if ((down & KEY_Y) || hit(&R_LOGO, tx, ty)) logo_idx = (logo_idx + 1) % N_LOGOS;
				else if (hit(&R_SND, tx, ty)) toggle_sound();
				break;
			case ST_HELP:
				if ((down & (KEY_A | KEY_B)) || hit(&R_BACK, tx, ty)) state = ST_TITLE;
				break;
			case ST_ACH:
				if ((down & KEY_B) || hit(&R_BACK, tx, ty)) state = ST_TITLE;
				else if (hit(&R_NEXT, tx, ty)) ach_page = (ach_page + 1) % ((N_ACH + 3) / 4);
				break;
			case ST_DEPART:
				timer += dt;
				advance_rejected(dt);
				if (timer >= DEPART_SECONDS) state = ST_TRAVEL;
				break;
			case ST_TRAVEL: {
				advance_rejected(dt);
				int tgt = (int)ceilf(position - 0.000001f) - 1;
				if (tgt < 1) tgt = 1;
				float speed = (is_route(tgt) || tgt == 1) ? FLOORS_PER_SEC_NEAR : FLOORS_PER_SEC;
				position -= speed * dt;
				while (top_floor > 1 && position <= top_floor - 1) {
					top_floor--;
					if (encounter || n_vis) free_stop_assets();
					encounter = 0; n_vis = 0;
					if (top_floor == 1) break;
					if (is_route(top_floor)) {
						position = (float)top_floor;
						setup_stop(top_floor);
						state = ST_ARRIVE; timer = 0.0f;
						sfx(S_ARRIVE, 0.55f); sfx(S_BELL, 0.72f);
						break;
					}
				}
				if (state == ST_TRAVEL && position <= 1.0f) {
					position = 1.0f; top_floor = 1;
					state = ST_EXIT; timer = 0.0f; exit_open_snd = 0;
					ach_unlock(7); save_pending = 1;
					sfx(S_ARRIVE, 0.55f); sfx(S_BELL, 0.72f);
				}
				break;
			}
			case ST_ARRIVE:
				timer += dt; arr_t += dt;
				if (timer >= (cur_solo ? SOLO_HOLD : ARRIVE_HOLD)) { state = ST_OPENING; timer = 0.0f; door_snd(S_DOOROPEN, 0.65f); }
				break;
			case ST_OPENING:
				timer += dt; arr_t += dt;
				door = opening_amount(timer * (cur_solo ? OPEN_SECONDS / 1.02f : 1.0f));
				if (door >= 1.0f) { door = 1.0f; state = ST_OPEN; }
				if (!encounter) {
					if (cur_reveal > 0.0f) {
						if (arr_t >= cur_reveal) { encounter = 1; open_time = arr_t - cur_reveal; }
					} else if (door >= ENCOUNTER_GAP) { encounter = 1; open_time = 0.0f; }
				}
				if (encounter) advance_visitors(dt);
				break;
			case ST_OPEN:
				if (door >= 1.0f && ((down & KEY_A) || hit(&R_CLOSE, tx, ty))) {
					state = ST_CLOSING; sfx(S_BUTTON, 0.76f); door_snd(S_DOORCLOSE, 0.72f);
					break;
				}
				advance_visitors(dt);
				break;
			case ST_CLOSING:
				advance_visitors(dt);
				if (state != ST_CLOSING) break;
				door -= dt / CLOSE_SECONDS;
				if (door <= 0.0f) {
					door = 0.0f;
					int outside = 0;
					for (int i = 0; i < n_vis; i++) if (!vis[i].entered) { vis[i].rejected = 1; if (vis[i].kind != V_HUMAN) outside = 1; }
					state = ST_DEPART; timer = 0.0f;
					sfx(S_LATCH, 0.62f);
					if (outside) sfx(S_SEAL, 0.55f);
				}
				break;
			case ST_ATTACK:
				atk_timer += dt;
				if (atk_timer >= ATTACK_TOTAL) { state = ST_LOST; ach_unlock(1); save_pending = 1; }
				break;
			case ST_LOST:
			case ST_DONE:
				if ((down & KEY_A) || hit(&R_RETRY, tx, ty)) start_run();
				else if ((down & KEY_B) || hit(&R_TITLE, tx, ty)) new_game();
				break;
			case ST_EXIT:
				timer += dt;
				if (timer > EXIT_WAIT) {
					if (!exit_open_snd) { exit_open_snd = 1; door_snd(S_DOOROPEN, 0.65f); }
					door += DOOR_OPEN_SPEED * dt;
					if (door >= 1.0f) { door = 1.0f; state = ST_DONE; }
				}
				break;
			}
		}

		audio_update(dt);

		int floor_shown = (int)ceilf(position - 0.0001f);
		if (floor_shown < 1) floor_shown = 1;

		float t = top_floor - position;
		if (t < 0.0f) t = 0.0f;
		float yoff = -t * PITCH;
		float shift = door * SLIDE;
		float shake = impact > 0.0f ? sinf((0.18f - impact) * 74.0f) * 1.4f * impact / 0.18f * 0.625f : 0.0f;

		// 3D estereoscopico: solo se activa si el deslizador de la 3DS esta subido
		float slider = osGet3DSliderState();
		int stereo = slider > 0.03f;
		if (stereo != stereo_on) { gfxSet3D(stereo ? true : false); stereo_on = stereo; }

		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		C2D_TextBufClear(textbuf);

		// ---- pantalla de arriba ----
		camera_shake(&cam_x, &cam_y);
		float dark = blackout_level();
		par_scale = stereo ? slider : 0.0f;
		C2D_TargetClear(top, black);
		C2D_SceneBegin(top);
		draw_top_scene(floor_shown, yoff, t, shift, shake, dark);
		if (stereo) {
			par_scale = -slider;
			C2D_TargetClear(topR, black);
			C2D_SceneBegin(topR);
			draw_top_scene(floor_shown, yoff, t, shift, shake, dark);
		}
		par_scale = 0.0f;

		// ---- pantalla tactil ----
		C2D_TargetClear(bottom, panel);
		C2D_SceneBegin(bottom);
		C2D_ViewReset();
		if (load_failed) {
			draw_text("Could not load an image:", 10.0f, 30.0f, 0.45f, TXT);
			draw_text(load_fail_msg, 10.0f, 50.0f, 0.4f, TXT_ACC);
			draw_text("Press START to exit.", 10.0f, 120.0f, 0.45f, TXT_DIM);
		} else {
			draw_bottom(floor_shown);
		}
		C3D_FrameEnd(0);
	}

	save_game();
	audio_shutdown();
	for (int i = 0; i < 3; i++) free_human(&hslot[i]);
	free_monster();
	free_mimic();
	free_special();
	C2D_SpriteSheetFree(sLayers);
	C2D_SpriteSheetFree(sHalls1);
	C2D_SpriteSheetFree(sHalls2);
	C2D_SpriteSheetFree(sLogos);
	C2D_SpriteSheetFree(sUI);
	C2D_TextBufDelete(textbuf);
	C2D_Fini();
	C3D_Fini();
	gfxExit();
	romfsExit();
	return 0;
}
