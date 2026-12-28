/*
JJAnamorphic Lens
Copyright (C) 2026 hjmeneses

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

// Destellos de lente anamórfica sobre cualquier fuente o escena.
//
// Dos clases de luz:
// - Luces de la imagen: lo que pasa del umbral suelta una raya horizontal larga, resplandor,
//   fantasmas y velo. Se hace en varias pasadas a baja resolución (ver el .effect): una raya que
//   cruza el cuadro cuesta 45 lecturas por píxel en vez de cientos.
// - Luces virtuales: luces que no están en la imagen, como las linternas que se apuntan a la lente
//   desde fuera de cuadro. Su posición e intensidad se calculan aquí cada cuadro y el shader dibuja
//   su raya, fantasmas y velo sin leer la imagen, así que pueden entrar desde fuera del cuadro.

#include <obs-module.h>
#include <util/platform.h>
#include <plugin-support.h>
#include <math.h>

#include "canvas-color.h"
#include "source-color.h"

#define S_THRESHOLD "threshold"
#define S_KNEE "knee"
#define S_STREAK "streak_amount"
#define S_STREAK_LENGTH "streak_length"
#define S_STREAK_SOFT "streak_softness"
#define S_STREAK_COLOR "streak_color"
#define S_SOURCE_TINT "source_tint"
#define S_BLOOM "bloom"
#define S_GHOSTS "ghosts"
#define S_VEIL "veil"
#define S_LIGHTS "lights_mode"
#define S_COUNT "lights_count"
#define S_AUTO_PLAY "auto_play"
#define S_DURATION "duration"
#define S_PROGRESS "progress"
#define S_INTENSITY "light_intensity"
#define S_LIGHT_COLOR "light_color"
#define S_LIGHT_LENGTH "light_length"
#define S_LIGHT_THICK "light_thickness"
#define S_LIGHT_X "light_x"
#define S_LIGHT_Y "light_y"
#define S_TILT "sweep_tilt"
#define S_FLICKER "flicker"
#define S_RATE "flash_rate"

enum lights_mode { LIGHTS_OFF, LIGHTS_SWEEP, LIGHTS_FLASHLIGHTS, LIGHTS_FIXED };

#define MAX_LIGHTS 3

struct jja {
	obs_source_t *context;
	gs_effect_t *effect;
	gs_texrender_t *src, *bright, *streak_a, *streak_b, *glow_a, *glow_b;
	gs_texrender_t *out; // solo con lienzo de 10 bits (canvas-color.h)
	float elapsed;

	float threshold, knee, streak, streak_length, streak_soft, source_tint, bloom, ghosts, veil;
	struct vec4 streak_color;

	int mode, count;
	bool auto_play;
	float duration, progress, intensity, light_length, light_thick, light_x, light_y, tilt, flicker, rate;
	struct vec4 light_color;
	struct vec4 lights[MAX_LIGHTS]; // x, y (uv), intensidad
};

static const char *jja_get_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("JJAnamorphicLens");
}

// ------------------------------------------------------------------------------------ ajustes

static void jja_update(void *data, obs_data_t *settings)
{
	struct jja *f = data;
	f->threshold = (float)obs_data_get_double(settings, S_THRESHOLD);
	f->knee = (float)obs_data_get_double(settings, S_KNEE);
	f->streak = (float)obs_data_get_double(settings, S_STREAK);
	f->streak_length = (float)obs_data_get_double(settings, S_STREAK_LENGTH) * 0.01f;
	f->streak_soft = (float)obs_data_get_double(settings, S_STREAK_SOFT);
	vec4_from_rgba(&f->streak_color, (uint32_t)obs_data_get_int(settings, S_STREAK_COLOR));
	f->source_tint = (float)obs_data_get_double(settings, S_SOURCE_TINT);
	f->bloom = (float)obs_data_get_double(settings, S_BLOOM);
	f->ghosts = (float)obs_data_get_double(settings, S_GHOSTS);
	f->veil = (float)obs_data_get_double(settings, S_VEIL);

	f->mode = (int)obs_data_get_int(settings, S_LIGHTS);
	f->count = (int)obs_data_get_int(settings, S_COUNT);
	f->auto_play = obs_data_get_bool(settings, S_AUTO_PLAY);
	f->duration = (float)obs_data_get_double(settings, S_DURATION);
	f->progress = (float)obs_data_get_double(settings, S_PROGRESS) * 0.01f;
	f->intensity = (float)obs_data_get_double(settings, S_INTENSITY);
	vec4_from_rgba(&f->light_color, (uint32_t)obs_data_get_int(settings, S_LIGHT_COLOR));
	f->light_length = (float)obs_data_get_double(settings, S_LIGHT_LENGTH) * 0.01f;
	f->light_thick = (float)obs_data_get_double(settings, S_LIGHT_THICK);
	f->light_x = (float)obs_data_get_double(settings, S_LIGHT_X) * 0.01f;
	f->light_y = (float)obs_data_get_double(settings, S_LIGHT_Y) * 0.01f;
	f->tilt = (float)obs_data_get_double(settings, S_TILT);
	f->flicker = (float)obs_data_get_double(settings, S_FLICKER);
	f->rate = (float)obs_data_get_double(settings, S_RATE);
}

static void *jja_create(obs_data_t *settings, obs_source_t *source)
{
	struct jja *f = bzalloc(sizeof(*f));
	f->context = source;

	char *path = obs_module_file("effects/jjanamorphic-lens.effect");
	// gs_effect_create en vez de gs_effect_create_from_file: este último guarda el efecto en caché
	// por ruta toda la sesión y un cambio al .effect no se vería hasta reiniciar OBS
	char *text = path ? os_quick_read_utf8_file(path) : NULL;
	obs_enter_graphics();
	char *errors = NULL;
	f->effect = text ? gs_effect_create(text, path, &errors) : NULL;
	if (errors)
		obs_log(LOG_ERROR, "%s", errors);
	bfree(errors);
	bfree(text);
	f->src = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	f->bright = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	f->streak_a = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	f->streak_b = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	f->glow_a = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	f->glow_b = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	obs_leave_graphics();
	if (!f->effect)
		obs_log(LOG_ERROR, "could not load %s", path ? path : "effects/jjanamorphic-lens.effect");
	bfree(path);

	jja_update(f, settings);
	return f;
}

static void jja_destroy(void *data)
{
	struct jja *f = data;
	obs_enter_graphics();
	gs_effect_destroy(f->effect);
	gs_texrender_destroy(f->src);
	gs_texrender_destroy(f->bright);
	gs_texrender_destroy(f->streak_a);
	gs_texrender_destroy(f->streak_b);
	gs_texrender_destroy(f->glow_a);
	gs_texrender_destroy(f->glow_b);
	gs_texrender_destroy(f->out);
	obs_leave_graphics();
	bfree(f);
}

// ----------------------------------------------------------------------------- luces virtuales

static float hashf(float x)
{
	float s = sinf(x * 127.1f + 311.7f) * 43758.5453f;
	return s - floorf(s);
}

// Ruido de valor 1D suave (0–1)
static float noise1(float x)
{
	float i = floorf(x);
	float t = x - i;
	t = t * t * (3.0f - 2.0f * t);
	return hashf(i) * (1.0f - t) + hashf(i + 1.0f) * t;
}

static float clampf(float x, float lo, float hi)
{
	return x < lo ? lo : (x > hi ? hi : x);
}

// Parpadeo de la luz j: 1 = estable; con flicker baja y sube irregular, como una linterna en mano
static float flicker_of(const struct jja *f, int j)
{
	float t = f->elapsed;
	float n = 0.6f * noise1(t * 9.0f + (float)j * 17.3f) + 0.4f * noise1(t * 23.0f + (float)j * 5.1f);
	return 1.0f - f->flicker * 0.7f * n;
}

// Barrido: la luz cruza el cuadro de izquierda a derecha (u 0 → 1), entrando y saliendo desde
// fuera. Con varias luces cada una va un poco detrás de la anterior y a otra altura.
static void sweep_lights(struct jja *f, float u)
{
	float slope = tanf(f->tilt * (float)M_PI / 180.0f);
	for (int j = 0; j < f->count; j++) {
		float uj = clampf(u * (1.0f + 0.25f * (float)(f->count - 1)) - 0.25f * (float)j, 0.0f, 1.0f);
		float x = -0.35f + 1.7f * uj;
		float y = f->light_y + (j == 1 ? 0.18f : (j == 2 ? -0.15f : 0.0f)) + slope * (x - 0.5f);
		float env = sinf((float)M_PI * uj);
		vec4_set(&f->lights[j], x, y, f->intensity * sqrtf(fmaxf(env, 0.0f)) * flicker_of(f, j), 0.0f);
	}
}

// Linternas al azar: cada luz tiene sus propios turnos (rate por minuto). En cada turno entra por
// un lado a una altura al azar, cruza en 0.6–1.6 s hacia el otro lado y se apaga.
static void flashlight_lights(struct jja *f)
{
	float slot = 60.0f / fmaxf(f->rate, 0.5f);
	for (int j = 0; j < f->count; j++) {
		float t = f->elapsed + (float)j * slot * 0.37f;
		float k = floorf(t / slot);
		float seed = k * 3.17f + (float)j * 41.0f;
		float dur = 0.6f + 1.0f * hashf(seed + 1.0f);
		float start = hashf(seed + 2.0f) * fmaxf(slot - dur, 0.0f);
		float u = (t - k * slot - start) / dur;
		if (u < 0.0f || u > 1.0f) {
			vec4_set(&f->lights[j], 0.5f, 0.5f, 0.0f, 0.0f);
			continue;
		}
		bool ltr = hashf(seed + 3.0f) < 0.5f;
		float x0 = ltr ? -0.3f : 1.3f;
		float x1 = ltr ? 1.0f + 0.4f * hashf(seed + 4.0f) : -0.4f * hashf(seed + 4.0f);
		float y0 = 0.1f + 0.8f * hashf(seed + 5.0f);
		float y1 = clampf(y0 + (hashf(seed + 6.0f) - 0.5f) * 0.6f, -0.1f, 1.1f);
		float e = u * u * (3.0f - 2.0f * u);
		float env = sinf((float)M_PI * u);
		vec4_set(&f->lights[j], x0 + (x1 - x0) * e, y0 + (y1 - y0) * e,
			 f->intensity * (0.6f + 0.4f * hashf(seed + 7.0f)) * env * flicker_of(f, j), 0.0f);
	}
}

static void update_lights(struct jja *f)
{
	for (int j = 0; j < MAX_LIGHTS; j++)
		vec4_set(&f->lights[j], 0.5f, 0.5f, 0.0f, 0.0f);
	if (f->count < 1)
		f->count = 1;
	if (f->count > MAX_LIGHTS)
		f->count = MAX_LIGHTS;

	switch (f->mode) {
	case LIGHTS_SWEEP: {
		float u = f->progress;
		if (f->auto_play) {
			// En bucle: el barrido ocupa el 60 % del ciclo y el resto queda sin luz
			float c = fmodf(f->elapsed / fmaxf(f->duration, 0.5f), 1.0f);
			u = c / 0.6f;
			if (u > 1.0f)
				return;
		}
		sweep_lights(f, u);
		break;
	}
	case LIGHTS_FLASHLIGHTS:
		flashlight_lights(f);
		break;
	case LIGHTS_FIXED:
		for (int j = 0; j < f->count; j++) {
			float dx = (float)j * 0.22f;
			vec4_set(&f->lights[j], f->light_x + dx, f->light_y + (float)j * 0.08f,
				 f->intensity * (j ? 0.6f : 1.0f) * flicker_of(f, j), 0.0f);
		}
		break;
	default:
		break;
	}
}

static void jja_tick(void *data, float seconds)
{
	struct jja *f = data;
	f->elapsed += seconds;
	update_lights(f);
}

// ------------------------------------------------------------------------------------- dibujo

static void set_float(gs_effect_t *e, const char *name, float v)
{
	gs_eparam_t *p = gs_effect_get_param_by_name(e, name);
	if (p)
		gs_effect_set_float(p, v);
}

static void set_vec2(gs_effect_t *e, const char *name, float x, float y)
{
	gs_eparam_t *p = gs_effect_get_param_by_name(e, name);
	if (p) {
		struct vec2 v;
		vec2_set(&v, x, y);
		gs_effect_set_vec2(p, &v);
	}
}

static void set_vec4(gs_effect_t *e, const char *name, const struct vec4 *v)
{
	gs_eparam_t *p = gs_effect_get_param_by_name(e, name);
	if (p)
		gs_effect_set_vec4(p, v);
}

static void set_tex(gs_effect_t *e, const char *name, gs_texture_t *t)
{
	gs_eparam_t *p = gs_effect_get_param_by_name(e, name);
	if (p)
		gs_effect_set_texture(p, t);
}

// Dibuja una pasada de pantalla completa de la técnica tech, leyendo in (de iw x ih), en tr
static gs_texture_t *draw_pass(struct jja *f, gs_texrender_t *tr, uint32_t tw, uint32_t th, const char *tech,
			       gs_texture_t *in, uint32_t iw, uint32_t ih)
{
	gs_texrender_reset(tr);
	if (!gs_texrender_begin(tr, tw, th))
		return NULL;
	struct vec4 clear;
	vec4_zero(&clear);
	gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
	gs_ortho(0.0f, (float)tw, 0.0f, (float)th, -100.0f, 100.0f);
	set_tex(f->effect, "image", in);
	set_vec2(f->effect, "texel", 1.0f / (float)iw, 1.0f / (float)ih);
	gs_technique_t *t = gs_effect_get_technique(f->effect, tech);
	size_t passes = gs_technique_begin(t);
	for (size_t i = 0; i < passes; i++) {
		if (gs_technique_begin_pass(t, i)) {
			gs_draw_sprite(in, 0, tw, th);
			gs_technique_end_pass(t);
		}
	}
	gs_technique_end(t);
	gs_texrender_end(tr);
	return gs_texrender_get_texture(tr);
}

// Deja pasar la fuente sin tocarla
static void pass_through(obs_source_t *filter)
{
	const bool previous = source_color_begin(obs_filter_get_target(filter));
	obs_source_skip_video_filter(filter);
	gs_set_linear_srgb(previous);
}

// La fuente (con los filtros de antes) en f->src
static gs_texture_t *render_input(struct jja *f, uint32_t w, uint32_t h)
{
	gs_texrender_reset(f->src);
	if (!gs_texrender_begin(f->src, w, h))
		return NULL;
	struct vec4 clear;
	vec4_zero(&clear);
	gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
	gs_ortho(0.0f, (float)w, 0.0f, (float)h, -100.0f, 100.0f);
	const bool prev_linear = source_color_begin(obs_filter_get_target(f->context));
	bool ok = obs_source_process_filter_begin(f->context, GS_RGBA, OBS_NO_DIRECT_RENDERING);
	gs_set_linear_srgb(prev_linear);
	if (ok) {
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		obs_source_process_filter_end(f->context, obs_get_base_effect(OBS_EFFECT_DEFAULT), w, h);
		gs_blend_state_pop();
	}
	gs_texrender_end(f->src);
	return ok ? gs_texrender_get_texture(f->src) : NULL;
}

static uint32_t at_least_1(uint32_t v)
{
	return v ? v : 1;
}

static void jja_render(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct jja *f = data;
	obs_source_t *target = obs_filter_get_target(f->context);
	uint32_t w = target ? obs_source_get_base_width(target) : 0;
	uint32_t h = target ? obs_source_get_base_height(target) : 0;
	// Lo que está en cero no se calcula: la raya de la imagen, su resplandor (bloom, fantasmas y velo) y las
	// luces virtuales. Si no queda nada, el filtro deja pasar la fuente sin tocarla.
	const bool want_streak = f->streak > 0.0f;
	const bool want_glow = f->bloom > 0.0f || f->ghosts > 0.0f || f->veil > 0.0f;
	bool want_lights = false;
	for (int j = 0; j < MAX_LIGHTS; j++)
		want_lights = want_lights || f->lights[j].z > 0.0f;
	if (!f->effect || !w || !h || (!want_streak && !want_glow && !want_lights)) {
		pass_through(f->context);
		return;
	}

	gs_blend_state_push();
	gs_enable_blending(false);
	gs_texture_t *src = render_input(f, w, h);
	if (!src) {
		gs_blend_state_pop();
		return;
	}
	gs_effect_t *e = f->effect;
	uint32_t bw = at_least_1(w / 2), bh = at_least_1(h / 2);
	uint32_t sw = at_least_1(w / 4), sh = bh;
	uint32_t gw = at_least_1(w / 8), gh = at_least_1(h / 8);

	set_float(e, "threshold", f->threshold);
	set_float(e, "knee", f->knee);
	gs_texture_t *bright = (want_streak || want_glow) ? draw_pass(f, f->bright, bw, bh, "Bright", src, w, h) : NULL;

	// Raya: 5 pasadas de 9 lecturas con paso 1, 3, 9, 27 y 81 texeles: cada pasada cubre de sobra el
	// hueco entre las lecturas de la siguiente, asi la raya sale continua, sin puntos ni franjas, y
	// llega a ~480 texeles
	gs_texture_t *st = want_streak ? bright : NULL;
	uint32_t iw = bw, ih = bh;
	gs_texrender_t *ping[5] = {f->streak_a, f->streak_b, f->streak_a, f->streak_b, f->streak_a};
	float stp = 1.0f;
	for (int i = 0; i < 5 && st; i++) {
		set_float(e, "step_px", stp);
		set_float(e, "len_px", f->streak_length * (float)iw);
		st = draw_pass(f, ping[i], sw, sh, "Streak", st, iw, ih);
		iw = sw;
		ih = sh;
		stp *= 3.0f;
	}

	// Resplandor: a 1/8, dos desenfoques (paso 1 y paso 3) en cada eje
	gs_texture_t *gl = want_glow && bright ? draw_pass(f, f->glow_a, gw, gh, "Down", bright, bw, bh) : NULL;
	for (int i = 0; i < 2 && gl; i++) {
		float k = i ? 3.0f : 1.0f;
		set_vec2(e, "blur_dir", k / (float)gw, 0.0f);
		gl = draw_pass(f, f->glow_b, gw, gh, "Blur", gl, gw, gh);
		if (!gl)
			break;
		set_vec2(e, "blur_dir", 0.0f, k / (float)gh);
		gl = draw_pass(f, f->glow_a, gw, gh, "Blur", gl, gw, gh);
	}
	gs_blend_state_pop();
	if ((want_streak && !st) || (want_glow && !gl)) {
		pass_through(f->context);
		return;
	}

	// Lo que no se calculó no se lee (el shader lo salta con su cantidad en cero), pero queda una
	// textura válida en su lugar
	set_tex(e, "image", src);
	set_tex(e, "streak_tex", st ? st : src);
	set_tex(e, "glow_tex", gl ? gl : src);
	set_vec2(e, "size", (float)w, (float)h);
	set_vec2(e, "streak_texel", 1.0f / (float)sw, 1.0f / (float)sh);
	set_float(e, "streak_amount", want_streak ? f->streak : 0.0f);
	set_float(e, "streak_softness", f->streak_soft);
	set_vec4(e, "streak_color", &f->streak_color);
	set_float(e, "source_tint", f->source_tint);
	set_float(e, "bloom_amount", f->bloom);
	set_float(e, "ghost_amount", f->ghosts);
	set_float(e, "veil_amount", f->veil);
	set_vec4(e, "light0", &f->lights[0]);
	set_vec4(e, "light1", &f->lights[1]);
	set_vec4(e, "light2", &f->lights[2]);
	set_vec4(e, "light_color", &f->light_color);
	set_float(e, "light_length", f->light_length);
	set_float(e, "light_thickness", f->light_thick);

	const bool converted = canvas_begin(&f->out, w, h);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	gs_technique_t *t = gs_effect_get_technique(e, "Composite");
	size_t passes = gs_technique_begin(t);
	for (size_t i = 0; i < passes; i++) {
		if (gs_technique_begin_pass(t, i)) {
			gs_draw_sprite(src, 0, w, h);
			gs_technique_end_pass(t);
		}
	}
	gs_technique_end(t);
	gs_blend_state_pop();
	if (converted)
		canvas_end(f->out);
}

// ---------------------------------------------------------------------------------- propiedades

static void slider(obs_properties_t *props, const char *name, const char *text, double min, double max, double step)
{
	obs_properties_add_float_slider(props, name, obs_module_text(text), min, max, step);
}

static obs_properties_t *jja_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();

	obs_properties_t *img = obs_properties_create();
	slider(img, S_THRESHOLD, "Threshold", 0.3, 1.0, 0.01);
	slider(img, S_KNEE, "Knee", 0.0, 0.5, 0.01);
	slider(img, S_STREAK, "Streak", 0.0, 3.0, 0.01);
	slider(img, S_STREAK_LENGTH, "StreakLength", 5.0, 100.0, 1.0);
	slider(img, S_STREAK_SOFT, "StreakSoftness", 0.0, 1.0, 0.01);
	obs_properties_add_color(img, S_STREAK_COLOR, obs_module_text("StreakColor"));
	slider(img, S_SOURCE_TINT, "SourceTint", 0.0, 1.0, 0.01);
	slider(img, S_BLOOM, "Bloom", 0.0, 2.0, 0.01);
	slider(img, S_GHOSTS, "Ghosts", 0.0, 2.0, 0.01);
	slider(img, S_VEIL, "Veil", 0.0, 2.0, 0.01);
	obs_properties_add_group(props, "image_group", obs_module_text("ImageLights"), OBS_GROUP_NORMAL, img);

	obs_properties_t *vl = obs_properties_create();
	obs_property_t *p = obs_properties_add_list(vl, S_LIGHTS, obs_module_text("LightsMode"), OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("LightsMode.Off"), LIGHTS_OFF);
	obs_property_list_add_int(p, obs_module_text("LightsMode.Sweep"), LIGHTS_SWEEP);
	obs_property_list_add_int(p, obs_module_text("LightsMode.Flashlights"), LIGHTS_FLASHLIGHTS);
	obs_property_list_add_int(p, obs_module_text("LightsMode.Fixed"), LIGHTS_FIXED);
	obs_property_set_long_description(p, obs_module_text("LightsMode.Help"));
	obs_properties_add_int_slider(vl, S_COUNT, obs_module_text("Count"), 1, MAX_LIGHTS, 1);
	obs_properties_add_bool(vl, S_AUTO_PLAY, obs_module_text("AutoPlay"));
	slider(vl, S_DURATION, "Duration", 1.0, 30.0, 0.5);
	slider(vl, S_PROGRESS, "Progress", 0.0, 100.0, 0.1);
	slider(vl, S_RATE, "Rate", 1.0, 60.0, 1.0);
	slider(vl, S_LIGHT_X, "LightX", -50.0, 150.0, 0.5);
	slider(vl, S_LIGHT_Y, "LightY", -20.0, 120.0, 0.5);
	slider(vl, S_TILT, "Tilt", -45.0, 45.0, 1.0);
	slider(vl, S_INTENSITY, "Intensity", 0.0, 3.0, 0.01);
	obs_properties_add_color(vl, S_LIGHT_COLOR, obs_module_text("LightColor"));
	slider(vl, S_LIGHT_LENGTH, "LightLength", 10.0, 150.0, 1.0);
	slider(vl, S_LIGHT_THICK, "LightThickness", 0.5, 20.0, 0.5);
	slider(vl, S_FLICKER, "Flicker", 0.0, 1.0, 0.01);
	obs_properties_add_group(props, "virtual_group", obs_module_text("VirtualLights"), OBS_GROUP_NORMAL, vl);
	return props;
}

static void jja_defaults(obs_data_t *settings)
{
	obs_data_set_default_double(settings, S_THRESHOLD, 0.8);
	obs_data_set_default_double(settings, S_KNEE, 0.1);
	obs_data_set_default_double(settings, S_STREAK, 1.0);
	obs_data_set_default_double(settings, S_STREAK_LENGTH, 40.0);
	obs_data_set_default_double(settings, S_STREAK_SOFT, 0.5);
	obs_data_set_default_int(settings, S_STREAK_COLOR, 0xFFFF8C4D); // ABGR: azul (0.30, 0.55, 1.0)
	obs_data_set_default_double(settings, S_SOURCE_TINT, 0.2);
	obs_data_set_default_double(settings, S_BLOOM, 0.3);
	obs_data_set_default_double(settings, S_GHOSTS, 0.5);
	obs_data_set_default_double(settings, S_VEIL, 0.5);
	obs_data_set_default_int(settings, S_LIGHTS, LIGHTS_FLASHLIGHTS);
	obs_data_set_default_int(settings, S_COUNT, 1);
	obs_data_set_default_bool(settings, S_AUTO_PLAY, true);
	obs_data_set_default_double(settings, S_DURATION, 4.0);
	obs_data_set_default_double(settings, S_PROGRESS, 50.0);
	obs_data_set_default_double(settings, S_RATE, 10.0);
	obs_data_set_default_double(settings, S_LIGHT_X, 110.0);
	obs_data_set_default_double(settings, S_LIGHT_Y, 35.0);
	obs_data_set_default_double(settings, S_TILT, 0.0);
	obs_data_set_default_double(settings, S_INTENSITY, 1.0);
	obs_data_set_default_int(settings, S_LIGHT_COLOR, 0xFFFFB070); // ABGR: azul claro
	obs_data_set_default_double(settings, S_LIGHT_LENGTH, 70.0);
	obs_data_set_default_double(settings, S_LIGHT_THICK, 3.0);
	obs_data_set_default_double(settings, S_FLICKER, 0.3);
}

struct obs_source_info jjanamorphic_lens_filter = {
	.id = "jjanamorphic_lens_filter",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = jja_get_name,
	.create = jja_create,
	.destroy = jja_destroy,
	.update = jja_update,
	.get_defaults = jja_defaults,
	.get_properties = jja_properties,
	.video_tick = jja_tick,
	.video_render = jja_render,
};
