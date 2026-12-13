/*
THE COMPUTER CODE CONTAINED HEREIN IS THE SOLE PROPERTY OF PARALLAX
SOFTWARE CORPORATION ("PARALLAX").  PARALLAX, IN DISTRIBUTING THE CODE TO
END-USERS, AND SUBJECT TO ALL OF THE TERMS AND CONDITIONS HEREIN, GRANTS A
ROYALTY-FREE, PERPETUAL LICENSE TO SUCH END-USERS FOR USE BY SUCH END-USERS
IN USING, DISPLAYING,  AND CREATING DERIVATIVE WORKS THEREOF, SO LONG AS
SUCH USE, DISPLAY OR CREATION IS FOR NON-COMMERCIAL, ROYALTY OR REVENUE
FREE PURPOSES.  IN NO EVENT SHALL THE END-USER USE THE COMPUTER CODE
CONTAINED HEREIN FOR REVENUE-BEARING PURPOSES.  THE END-USER UNDERSTANDS
AND AGREES TO THE TERMS HEREIN AND ACCEPTS THE SAME BY USE OF THIS FILE.
COPYRIGHT 1993-1999 PARALLAX SOFTWARE CORPORATION.  ALL RIGHTS RESERVED.
*/

/*
 *
 * Lighting functions.
 *
 */

#include <stdio.h>
#include <string.h>	// for memset()
#include <stdlib.h>

#include "fix.h"
#include "vecmat.h"
#include "gr.h"
#include "inferno.h"
#include "segment.h"
#include "dxxerror.h"
#include "render.h"
#include "game.h"
#include "vclip.h"
#include "lighting.h"
#include "3d.h"
#include "laser.h"
#include "timer.h"
#include "player.h"
#include "playsave.h"
#include "config.h"
#include "weapon.h"
#include "powerup.h"
#include "fvi.h"
#include "robot.h"
#include "multi.h"
#include "palette.h"
#include "bm.h"
#include "rle.h"
#include "wall.h"
#ifdef OGL
#include "ogl_fx.h"
extern float ogl_flat_vivid;                  // arch/ogl/ogl.c
extern int ogl_fx_vr_eye;                     // arch/ogl/ogl_fx.c: 1/2 = drawing a VR eye
void ogl_vivid_rgb(float rgb[3], float vivid); // arch/ogl/ogl.c
#include "args.h"
#include "physfsx.h"
#include "strutil.h"
#include "console.h"
#include "newdemo.h"
#endif

int	Do_dynamic_light=1;
int use_fcd_lighting = 0;
g3s_lrgb Dynamic_light[MAX_VERTICES];

// push a light colour toward its hue at the same brightness (a texture's average colour is
// washed out by white and grey pixels)
static void light_color_vivid(float col[3], float k)
{
	float l = (col[0] + col[1] + col[2]) / 3.0f, sum = 0, gain;
	int i;
	for (i = 0; i < 3; i++)
	{
		col[i] = l + (col[i] - l) * k;
		if (col[i] < 0)
			col[i] = 0;
		sum += col[i];
	}
	gain = sum > 0 ? 3.0f * l / sum : 1.0f;
	for (i = 0; i < 3; i++)
		col[i] *= gain;
}

// ---------------------------------------------------------
// weapon_fx.cfg: the look of each weapon's shots, adjustable while the balance is found.
// One line per weapon:  name  r g b | auto  light  radius  glow  core  white  [vivid]
//   r g b   the colour of its light and glow, 0-255 ("auto" = from the weapon's own colours)
//   light   how brightly it lights walls and the cockpit, percent of -shotlight
//   radius  how far its light reaches, game units (0 = the game's own reach)
//   glow    how strongly the bolt itself glows (bloom), percent
//   core    how hot its centre burns, percent of -lasercore
//   white   how far the core is pushed toward white, percent (0 = its own colour)
//   vivid   optional: how far a flat-coloured bolt's colours are pushed away from white,
//           percent (0 = as the model has them; laser 3 uses it, its stock bolt looked white)
// The values below are the defaults. The game no longer writes the file; one placed in the
// game folder by hand is still read (and again whenever it changes), so it can be edited
// while the game runs. "default" covers every weapon not listed (robots' shots too),
// "explosions" the blasts.

#define WEAPON_FX_CFG "weapon_fx.cfg"
#define WFX_EXPLOSIONS MAX_WEAPON_TYPES   // the slot after the weapons
#define WFX_DEFAULT    (MAX_WEAPON_TYPES + 1)

#define WFX_HIT_BASE   (MAX_WEAPON_TYPES + 2)   // then one slot per weapon: the look of that weapon's hit explosion
static weapon_fx Weapon_fx[MAX_WEAPON_TYPES * 2 + 2];
static unsigned char Weapon_fx_hit_cfg[MAX_WEAPON_TYPES]; // 1 = the cfg file has its own "<weapon>_hit" line
int Explosion_weapon = -1;
int Explosion_muzzle;
static short Explosion_src[MAX_OBJECTS];                  // weapon id + 1 behind each explosion object, 0 = none

static PHYSFS_sint64 Weapon_fx_mtime; // (set properly below)
int explosion_spark_tint(const object *obj, float tint[3])
{
	const weapon_fx *w;
	float mx;
	int src = (obj - Objects >= 0 && obj - Objects < MAX_OBJECTS) ? Explosion_src[obj - Objects] - 1 : -1;
	if (src < 0 || src >= MAX_WEAPON_TYPES)
		return 0;
	if (Weapon_fx_mtime == -2)
		weapon_fx_poll();
	w = &Weapon_fx[WFX_HIT_BASE + src];
	if (!w->set || !w->has_color || (w->color[0] == Weapon_fx[WFX_EXPLOSIONS].color[0] && w->color[1] == Weapon_fx[WFX_EXPLOSIONS].color[1] && w->color[2] == Weapon_fx[WFX_EXPLOSIONS].color[2]))
		return 0;
	mx = w->color[0] > w->color[1] ? (w->color[0] > w->color[2] ? w->color[0] : w->color[2]) : (w->color[1] > w->color[2] ? w->color[1] : w->color[2]);
	if (mx <= 0.0f)
		return 0;
	tint[0] = w->color[0] / mx; tint[1] = w->color[1] / mx; tint[2] = w->color[2] / mx;
	return 1;
}

// the size of a weapon's hit explosion picture: its game size times the weapon's "_hit" scale (1 = as it is)
fix explosion_hit_size(int weapon_id, fix size)
{
	if (weapon_id < 0 || weapon_id >= MAX_WEAPON_TYPES)
		return size;
	if (Weapon_fx_mtime == -2)
		weapon_fx_poll();
	if (!Weapon_fx[WFX_HIT_BASE + weapon_id].set || Weapon_fx[WFX_HIT_BASE + weapon_id].scale == 1.0f)
		return size;
	return fixmul(size, fl2f(Weapon_fx[WFX_HIT_BASE + weapon_id].scale));
}

void explosion_note_source(int objnum)
{
	if (objnum >= 0 && objnum < MAX_OBJECTS)
		Explosion_src[objnum] = (short)(Explosion_weapon + 1);
}

// Hit explosions take the colour of the weapon that made them (RETHINK's picks); every other value
// follows the "explosions" line. Laser 1 keeps the plain explosion. Vulcan and Gauss keep it too, with more white.
static const struct { int id; int r, g, b; float white, light, scale; } Weapon_fx_hit_defaults[] = { // light 0 = as the "explosions" line, scale = size of the picture, percent
	{ SPREADFIRE_ID, 70,  90, 255, 25, 110, 100 },  // blue, as it used to be
	{ LASER_ID_L2, 210, 160, 255, 20, 0, 100 },  // light purple
	{ LASER_ID_L3, 200, 225, 255, 20, 0, 100 },  // light white-blue
	{ LASER_ID_L4,  90, 255, 110, 20, 0, 100 },  // green, like the light on the floor
	{ PLASMA_ID,   100, 255, 120, 20, 0, 100 },  // green
	{ FUSION_ID,   190, 110, 255, 20, 0, 100 },  // purple
	{ VULCAN_ID,   127,  43,  10, 35, 0, 100 },  // the plain explosion, a little whiter
};

static int Weapon_fx_loaded;
static PHYSFS_sint64 Weapon_fx_mtime = -2;
static fix64 Weapon_fx_checked;

// Enhanced Lighting ON: the lasers keep the look RETHINK approved while their lights-off look got brighter
// (core, white and vividness in percent, as the on_core on_white on_vivid columns of weapon_fx.cfg)
static const struct { int id; float core, white, vivid; } Weapon_fx_on_defaults[] = {
	{ LASER_ID_L1, 154, 28, 0 }, { LASER_ID_L2, 154, 35, 0 }, { LASER_ID_L3, 320, 90, 70 }, { LASER_ID_L4, 154, 32, 0 },
};

static const struct { const char *name; int id; int r, g, b; float light, radius, glow, core, white, vivid; } Weapon_fx_defaults[] = {
	// RETHINK's stock values (2026-12-03): homing light blue, explosions dark orange
	// name                   id                         colour        light rad  glow  core white
	{ "flare",               FLARE_ID,                    255, 230, 185,    100,  120,    50,   25,  30 }, // warm white (was a strong yellow), reaching wider
	{ "laser1",              LASER_ID_L1,                  -1,   0,   0,     40,  120,    17,  275,  45,  60 }, // lights off: more core, whiter, vivid; the on values are pinned below
	{ "laser2",              LASER_ID_L2,                  -1,   0,   0,     40,  70,    17,  275,  57,  60 },
	{ "laser3",              LASER_ID_L3,                  -1,   0,   0,     40,  70,    17,  300,  85, 140 }, // vivid: stock flat bolt washed out to white
	{ "laser4",              LASER_ID_L4,                  -1,   0,   0,     40,  40,    17,  275,  50,  60 },
	{ "vulcan",              VULCAN_ID,                   255, 179,  67,    125,  160,    30,   50,  10 },
	{ "spreadfire",          SPREADFIRE_ID,                42,  39, 255,     140,  70,    40,   60,  20 },
	{ "plasma",              PLASMA_ID,                    -1,   0,   0,     40,  70,    15,   20,  20 },
	{ "fusion",              FUSION_ID,                    -1,   0,   0,     40,  80,     2,    5,   5 },
	{ "concussion",          CONCUSSION_ID,                -1,   0,   0,     60,  80,    10,  100,  60 },
	{ "homing",              HOMING_ID,                   120, 200, 255,     60,  70,    20,   40,  60 },
	{ "smart",               SMART_ID,                    130, 255,  12,     40,  80,    10,  100,  60 },
	{ "smartblob",           PLAYER_SMART_HOMING_ID,       -1,   0,   0,     50,  70,    10,   20,  20 },
	{ "mega",                MEGA_ID,                      -1,   0,   0,     20,  100,    15,  100,  35 },
	{ "proximity",           PROXIMITY_ID,                255,  71,  76,     30,  80,    40,   30,  35 },
	{ "explosions",          WFX_EXPLOSIONS,              127,  43,  10,     40,  170,   100,  70,  20 },
	{ "default",             WFX_DEFAULT,                  -1,   0,   0,     50,  100,    20,   30,  35 },
};
#define N_WEAPON_FX_DEFAULTS ((int)(sizeof(Weapon_fx_defaults) / sizeof(Weapon_fx_defaults[0])))
// Descent 2 weapons: the same weapon_fx.cfg works in both games, so these names are
// skipped quietly here instead of being reported as unknown
static const char *const Weapon_fx_d2_names[] = {
	"laser5", "laser6", "gauss", "helix", "phoenix", "omega", "mercury", "flash", "guided",
	"smartmine", "earthshaker", "earthshaker_bomblet",
};

static void weapon_fx_set_defaults(void)
{
	int i;
	memset(Weapon_fx, 0, sizeof(Weapon_fx));
	memset(Weapon_fx_hit_cfg, 0, sizeof(Weapon_fx_hit_cfg));
	for (i = 0; i < MAX_WEAPON_TYPES + 2; i++)
		Weapon_fx[i].set = 0;
	for (i = 0; i < N_WEAPON_FX_DEFAULTS; i++)
	{
		weapon_fx *w = &Weapon_fx[Weapon_fx_defaults[i].id];
		w->set = 1;
		w->has_color = Weapon_fx_defaults[i].r >= 0;
		w->color[0] = w->color[1] = w->color[2] = 1.0f;
		if (w->has_color)
		{
			w->color[0] = Weapon_fx_defaults[i].r / 255.0f;
			w->color[1] = Weapon_fx_defaults[i].g / 255.0f;
			w->color[2] = Weapon_fx_defaults[i].b / 255.0f;
		}
		w->light = Weapon_fx_defaults[i].light / 100.0f;
		w->radius = Weapon_fx_defaults[i].radius;
		w->glow = Weapon_fx_defaults[i].glow / 100.0f;
		w->core = Weapon_fx_defaults[i].core / 100.0f;
		w->white = Weapon_fx_defaults[i].white / 100.0f;
		w->vivid = Weapon_fx_defaults[i].vivid / 100.0f;
		w->on_core = w->on_white = w->on_vivid = -1.0f;
		w->scale = 1.0f;
	}
	for (i = 0; i < (int)(sizeof(Weapon_fx_on_defaults) / sizeof(Weapon_fx_on_defaults[0])); i++)
	{
		weapon_fx *w = &Weapon_fx[Weapon_fx_on_defaults[i].id];
		w->on_core = Weapon_fx_on_defaults[i].core / 100.0f;
		w->on_white = Weapon_fx_on_defaults[i].white / 100.0f;
		w->on_vivid = Weapon_fx_on_defaults[i].vivid / 100.0f;
	}
}

// the hit slots without their own cfg line: the current "explosions" look in the weapon's colour
static void weapon_fx_build_hits(void)
{
	int i;
	for (i = 0; i < (int)(sizeof(Weapon_fx_hit_defaults) / sizeof(Weapon_fx_hit_defaults[0])); i++)
	{
		int id = Weapon_fx_hit_defaults[i].id;
		weapon_fx *w = &Weapon_fx[WFX_HIT_BASE + id];
		if (Weapon_fx_hit_cfg[id])
			continue;
		*w = Weapon_fx[WFX_EXPLOSIONS];
		w->set = 1;
		w->has_color = 1;
		w->color[0] = Weapon_fx_hit_defaults[i].r / 255.0f;
		w->color[1] = Weapon_fx_hit_defaults[i].g / 255.0f;
		w->color[2] = Weapon_fx_hit_defaults[i].b / 255.0f;
		w->white = Weapon_fx_hit_defaults[i].white / 100.0f;
		if (Weapon_fx_hit_defaults[i].light > 0.0f)
			w->light = Weapon_fx_hit_defaults[i].light / 100.0f;
		w->scale = Weapon_fx_hit_defaults[i].scale / 100.0f;
	}
}

static int weapon_fx_slot(const char *name)
{
	int i;
	char *end;
	long id;
	size_t nl = strlen(name);
	if (nl > 4 && !d_stricmp(name + nl - 4, "_hit")) // "<weapon>_hit": that weapon's hit explosion
	{
		char base[64];
		int w;
		snprintf(base, sizeof(base), "%.*s", (int)(nl - 4), name);
		w = weapon_fx_slot(base);
		if (w < 0 || w >= MAX_WEAPON_TYPES)
			return w < 0 ? w : -1;
		Weapon_fx_hit_cfg[w] = 1;
		return WFX_HIT_BASE + w;
	}
	for (i = 0; i < N_WEAPON_FX_DEFAULTS; i++)
		if (!d_stricmp(name, Weapon_fx_defaults[i].name))
			return Weapon_fx_defaults[i].id;
	id = strtol(name, &end, 10); // a weapon number works too
	if (*name && !*end && id >= 0 && id < MAX_WEAPON_TYPES)
		return (int)id;
	for (i = 0; i < (int)(sizeof(Weapon_fx_d2_names) / sizeof(Weapon_fx_d2_names[0])); i++)
		if (!d_stricmp(name, Weapon_fx_d2_names[i]))
			return -2;
	return -1;
}

static void weapon_fx_load(void)
{
	PHYSFS_file *f;
	PHYSFS_sint64 len;
	char *text, *line, *next;
	int lineno = 0;

	weapon_fx_set_defaults();
	f = PHYSFSX_openReadBuffered(WEAPON_FX_CFG);
	if (!f)
	{
		weapon_fx_build_hits();
		return; // no file: the built-in values above (the game no longer writes one)
	}
	len = PHYSFS_fileLength(f);
	text = len > 0 ? (char *)malloc((size_t)len + 1) : NULL;
	if (!text || PHYSFS_read(f, text, 1, (PHYSFS_uint32)len) != len)
	{
		free(text);
		PHYSFS_close(f);
		return;
	}
	PHYSFS_close(f);
	text[len] = 0;
	for (line = text; line && *line; line = next)
	{
		char name[64], c1[16];
		float v[13];
		int slot, n, pos = 0;
		weapon_fx *w;
		lineno++;
		next = strpbrk(line, "\r\n");
		if (next)
		{
			*next++ = 0;
			while (*next == '\r' || *next == '\n')
				next++;
		}
		while (*line == ' ' || *line == '\t')
			line++;
		if (!*line || *line == '#')
			continue;
		if (sscanf(line, "%63s %15s%n", name, c1, &pos) != 2)
			continue;
		if ((slot = weapon_fx_slot(name)) == -2)
			continue; // a Descent 2 weapon
		if (slot < 0)
		{
			con_printf(CON_NORMAL, "%s line %d: unknown weapon \"%s\"\n", WEAPON_FX_CFG, lineno, name);
			continue;
		}
		w = &Weapon_fx[slot];
		if (!d_stricmp(c1, "auto"))
		{
			n = sscanf(line + pos, "%f %f %f %f %f %f %f %f %f %f", &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9], &v[10], &v[11], &v[12]);
			w->has_color = 0;
		}
		else
		{
			v[0] = (float)atof(c1);
			n = sscanf(line + pos, "%f %f %f %f %f %f %f %f %f %f %f %f", &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9], &v[10], &v[11], &v[12]) - 2;
			if (n < 0)
			{
				con_printf(CON_NORMAL, "%s line %d: expected r g b\n", WEAPON_FX_CFG, lineno);
				continue;
			}
			w->has_color = 1;
			w->color[0] = v[0] / 255.0f; w->color[1] = v[1] / 255.0f; w->color[2] = v[2] / 255.0f;
		}
		w->set = 1;
		if (n >= 1) w->light = v[3] / 100.0f;
		if (n >= 2) w->radius = v[4];
		if (n >= 3) w->glow = v[5] / 100.0f;
		if (n >= 4) w->core = v[6] / 100.0f;
		if (n >= 5) w->white = v[7] / 100.0f;
		if (n >= 6) w->vivid = v[8] / 100.0f;
		if (n >= 7) w->on_core = v[9] / 100.0f;   // optional: core and whiteness with Enhanced Lighting on
		if (n >= 8) w->on_white = v[10] / 100.0f;
		if (n >= 9) w->on_vivid = v[11] / 100.0f;
		if (n >= 10 && v[12] > 0.0f) w->scale = v[12] / 100.0f; // a "<weapon>_hit" line: the size of its explosion, percent
	}
	free(text);
	weapon_fx_build_hits();
	Weapon_fx_loaded = 1;
}

static PHYSFS_sint64 weapon_fx_mtime(void)
{
	PHYSFS_Stat st;
	return PHYSFS_stat(WEAPON_FX_CFG, &st) ? st.modtime : -1;
}

// read weapon_fx.cfg again when it changed (checked about once a second)
void weapon_fx_poll(void)
{
	fix64 now = timer_query();
	PHYSFS_sint64 mt;
	if (Weapon_fx_mtime != -2 && now - Weapon_fx_checked < F1_0 && now >= Weapon_fx_checked)
		return;
	Weapon_fx_checked = now;
	mt = weapon_fx_mtime();
	if (mt == Weapon_fx_mtime && Weapon_fx_mtime != -2)
		return;
	weapon_fx_load();
	if (Weapon_fx_mtime != -2)
		con_printf(CON_NORMAL, "%s reloaded\n", WEAPON_FX_CFG);
	Weapon_fx_mtime = weapon_fx_mtime();
}

// the look of a shot (or an explosion): its weapon's line, else "default"; NULL for anything else
const weapon_fx *weapon_fx_get(const object *obj)
{
	if (Weapon_fx_mtime == -2)
		weapon_fx_poll();
	if (obj->type == OBJ_FIREBALL)
	{
		int src = (obj - Objects >= 0 && obj - Objects < MAX_OBJECTS) ? Explosion_src[obj - Objects] - 1 : -1;
		if (src >= 0 && src < MAX_WEAPON_TYPES && Weapon_fx[WFX_HIT_BASE + src].set)
			return &Weapon_fx[WFX_HIT_BASE + src];
		return &Weapon_fx[WFX_EXPLOSIONS];
	}
	if (obj->type != OBJ_WEAPON)
		return NULL;
	if (obj->id < MAX_WEAPON_TYPES && Weapon_fx[obj->id].set)
		return &Weapon_fx[obj->id];
	return &Weapon_fx[WFX_DEFAULT];
}
int Object_light_skip_dynamic;

#define	HEADLIGHT_CONE_DOT	(F1_0*9/10)
#define	HEADLIGHT_SCALE		(F1_0*10)

// ----------------------------------------------------------------------------------------------
void apply_light(g3s_lrgb obj_light_emission, int obj_seg, vms_vector *obj_pos, int n_render_vertices, int *render_vertices, int *vert_segnum_list, int objnum)
{
	int	vv;

#ifdef OGL
	// the same light for the per-pixel lighting (ogl_fx): same falloff and range as below
	if (((obj_light_emission.r+obj_light_emission.g+obj_light_emission.b)/3) > 0)
	{
		fix obji = abs(((obj_light_emission.r+obj_light_emission.g+obj_light_emission.b)/3)*64);
		float pos[3], col[3], dir[3] = { 0, 0, 1 };  // (no headlight in Descent 1)
		int type = OGL_FX_LIGHT_POINT;

		pos[0] = f2fl(obj_pos->x); pos[1] = f2fl(obj_pos->y); pos[2] = f2fl(obj_pos->z);
		col[0] = f2fl(obj_light_emission.r); col[1] = f2fl(obj_light_emission.g); col[2] = f2fl(obj_light_emission.b);
		if (obji <= F1_0*8)
			type = OGL_FX_LIGHT_DIM;
		if (objnum != -1 && (Objects[objnum].type == OBJ_WEAPON || Objects[objnum].type == OBJ_FIREBALL))
		{
			// a shot's colour comes from its texture's average, which is washed out by its
			// white-hot core: push it back toward the colour of the bolt (same brightness)
			float lum, avg, k = 1.0f;
			const weapon_fx *wfx = weapon_fx_get(&Objects[objnum]);
			const int full_colour = enhanced_lighting_effects_on(); // off: the grey light with its faint tint stays as it is
			// Off keeps the grey light of the original game for shots, but a blast's light is warm: its colour from
			// weapon_fx.cfg (the dark orange), not the pale average of its picture
			if ((full_colour || Objects[objnum].type == OBJ_FIREBALL) && wfx && wfx->has_color)
			{
				// its colour from weapon_fx.cfg, at the same strength
				float sum = col[0] + col[1] + col[2], csum = wfx->color[0] + wfx->color[1] + wfx->color[2];
				if (csum > 0.0f)
				{
					col[0] = wfx->color[0] * sum / csum;
					col[1] = wfx->color[1] * sum / csum;
					col[2] = wfx->color[2] * sum / csum;
					if (!full_colour)
					{
						// off: a blast's light is plain white (the red of the cfg colour taken out), same strength
						col[0] = col[1] = col[2] = sum / 3.0f;
					}
				}
			}
			else if (full_colour)
				light_color_vivid(col, 1.4f);
			else if (Objects[objnum].type == OBJ_WEAPON)
			{
				// off: a shot's light is the plain white-ish light of the original game, not the colour of its picture
				// (spreadfire's blue blob lit nothing: blue light on a grey floor). Nearly all the way to grey, same strength.
				float grey = (col[0] + col[1] + col[2]) / 3.0f;
				col[0] += (grey - col[0]) * 0.85f;
				col[1] += (grey - col[1]) * 0.85f;
				col[2] += (grey - col[2]) * 0.85f;
			}
			// about as bright to the eye as the white light it replaces: blue and red read darker
			// than white at the same strength (up to 1.5 times)
			avg = (col[0] + col[1] + col[2]) / 3.0f;
			lum = 0.2126f * col[0] + 0.7152f * col[1] + 0.0722f * col[2];
			if (lum > 0.0f && avg > lum)
				k = avg / lum < 1.5f ? avg / lum : 1.5f;
			if (Objects[objnum].type == OBJ_WEAPON && Objects[objnum].id != FLARE_ID)
			{
				// weak shots (spreadfire blobs...) at least a modest light on the walls, then
				// -shotlight <percent>; flares as they were
				if (avg > 0.0f && avg < 1.0f)
					k *= 1.0f / avg;
				k *= GameArg.GfxShotLight / 100.0f;
			}
			if (wfx)
				k *= wfx->light;
			// off is lifted a little and on is eased back (-offlight 130, -enhlight 85): the middle between them
			k *= (full_colour ? GameArg.GfxEnhLight : GameArg.GfxOffLight) / 100.0f;
			col[0] *= k; col[1] *= k; col[2] *= k;
		}
		{
			// shots and explosions light the walls around them, not the whole corridor (-shotradius)
			// (per weapon from weapon_fx.cfg; -shotradius scales them, 35 = as written)
			float radius = 0;
			const int full_colour_light = enhanced_lighting_effects_on();
			const weapon_fx *wfx = objnum != -1 ? weapon_fx_get(&Objects[objnum]) : NULL;
			if (wfx)
			{
				radius = wfx->radius * GameArg.GfxShotRadius / 35.0f;
				if (!full_colour_light) // off: no bloom to carry the light, so it reaches further (-offreach)
					radius *= GameArg.GfxOffReach / 100.0f;
			}
			// a ship's own light (Descent 1 ships light the walls around them): per pixel it
			// floods the walls right around the ship and hides the colour of shots and blasts,
			// so it is dimmer (-shiplight, 40% by default) and lights only the walls nearby
			if (objnum != -1 && Objects[objnum].type == OBJ_PLAYER && GameArg.GfxShipLight < 100)
			{
				float k = GameArg.GfxShipLight / 100.0f;
				col[0] *= k; col[1] *= k; col[2] *= k;
				radius = (float)GameArg.GfxShipRadius;
			}
			// Off: the original game lit the corners of a dim light's segment and let the graphics card blend that
			// across the floor, so even a weak light filled its cube. Per pixel it is a tight puddle, so the light's
			// own reach (not only the cfg radius cap) is stretched by -offreach: its reach grows by that much
			// (a dim light's reach goes with the square root of its range, hence the square).
			float range = f2fl(obji);
			if (!full_colour_light && objnum != -1 && (Objects[objnum].type == OBJ_WEAPON || Objects[objnum].type == OBJ_FIREBALL))
			{
				float reach_scale = GameArg.GfxOffReach / 100.0f;
				if (Objects[objnum].type == OBJ_FIREBALL) // blasts: wider again (-offblast)
				{
					reach_scale *= GameArg.GfxOffBlast / 100.0f;
					radius *= GameArg.GfxOffBlast / 100.0f;
				}
				range *= type == OGL_FX_LIGHT_DIM ? reach_scale * reach_scale : reach_scale;
			}
			// Off: as in the original game, a spreadfire shot lights nothing while it flies (its explosion does)
			if (!(!full_colour_light && objnum != -1 && Objects[objnum].type == OBJ_WEAPON && Objects[objnum].id == SPREADFIRE_ID))
				ogl_fx_add_light_radius(type, pos, col, range, dir, radius);
		}
	}
#endif

	if (((obj_light_emission.r+obj_light_emission.g+obj_light_emission.b)/3) > 0)
	{
		fix obji_64 = ((obj_light_emission.r+obj_light_emission.g+obj_light_emission.b)/3)*64;

		// for pretty dim sources, only process vertices in object's own segment.
		//	12/04/95, MK, markers only cast light in own segment.
		if (abs(obji_64) <= F1_0*8) {
			int *vp = Segments[obj_seg].verts;

			for (vv=0; vv<MAX_VERTICES_PER_SEGMENT; vv++) {
				int			vertnum;
				vms_vector	*vertpos;
				fix			dist;

				vertnum = vp[vv];
				vertpos = &Vertices[vertnum];
				dist = vm_vec_dist_quick(obj_pos, vertpos);
				dist = fixmul(dist/4, dist/4);
				if (dist < abs(obji_64)) {
					if (dist < MIN_LIGHT_DIST)
						dist = MIN_LIGHT_DIST;

					Dynamic_light[vertnum].r += fixdiv(obj_light_emission.r, dist);
					Dynamic_light[vertnum].g += fixdiv(obj_light_emission.g, dist);
					Dynamic_light[vertnum].b += fixdiv(obj_light_emission.b, dist);
				}
			}
		} else {
			int	headlight_shift = 0;
			fix	max_headlight_dist = F1_0*200;

			for (vv=0; vv<n_render_vertices; vv++) {
				int			vertnum, vsegnum;
				vms_vector	*vertpos;
				fix			dist;
				int			apply_light = 0;

				vertnum = render_vertices[vv];
				vsegnum = vert_segnum_list[vv];
				vertpos = &Vertices[vertnum];

				if (use_fcd_lighting && abs(obji_64) > F1_0*32)
				{
					dist = find_connected_distance(obj_pos, obj_seg, vertpos, vsegnum, n_render_vertices, WID_RENDPAST_FLAG+WID_FLY_FLAG);
					if (dist >= 0)
						apply_light = 1;
				}
				else
				{
					dist = vm_vec_dist_quick(obj_pos, vertpos);
					apply_light = 1;
				}

				if (apply_light && ((dist >> headlight_shift) < abs(obji_64))) {

					if (dist < MIN_LIGHT_DIST)
						dist = MIN_LIGHT_DIST;

					if (headlight_shift && objnum != -1)
					{
						fix dot;
						vms_vector vec_to_point;

						vm_vec_sub(&vec_to_point, vertpos, obj_pos);
						vm_vec_normalize_quick(&vec_to_point); // MK, Optimization note: You compute distance about 15 lines up, this is partially redundant
						dot = vm_vec_dot(&vec_to_point, &Objects[objnum].orient.fvec);
						if (dot < F1_0/2)
						{
							// Do the normal thing, but darken around headlight.
							Dynamic_light[vertnum].r += fixdiv(obj_light_emission.r, fixmul(HEADLIGHT_SCALE, dist));
							Dynamic_light[vertnum].g += fixdiv(obj_light_emission.g, fixmul(HEADLIGHT_SCALE, dist));
							Dynamic_light[vertnum].b += fixdiv(obj_light_emission.b, fixmul(HEADLIGHT_SCALE, dist));
						}
						else
						{
							if (Game_mode & GM_MULTI)
							{
								if (dist < max_headlight_dist)
								{
									Dynamic_light[vertnum].r += fixmul(fixmul(dot, dot), obj_light_emission.r)/8;
									Dynamic_light[vertnum].g += fixmul(fixmul(dot, dot), obj_light_emission.g)/8;
									Dynamic_light[vertnum].b += fixmul(fixmul(dot, dot), obj_light_emission.b)/8;
								}
							}
							else
							{
								Dynamic_light[vertnum].r += fixmul(fixmul(dot, dot), obj_light_emission.r)/8;
								Dynamic_light[vertnum].g += fixmul(fixmul(dot, dot), obj_light_emission.g)/8;
								Dynamic_light[vertnum].b += fixmul(fixmul(dot, dot), obj_light_emission.b)/8;
							}
						}
					}
					else
					{
						Dynamic_light[vertnum].r += fixdiv(obj_light_emission.r, dist);
						Dynamic_light[vertnum].g += fixdiv(obj_light_emission.g, dist);
						Dynamic_light[vertnum].b += fixdiv(obj_light_emission.b, dist);
					}
				}
			}
		}
	}
}

#define FLASH_LEN_FIXED_SECONDS (F1_0/3)
#define FLASH_SCALE             (3*F1_0/FLASH_LEN_FIXED_SECONDS)

// ----------------------------------------------------------------------------------------------
void cast_muzzle_flash_light(int n_render_vertices, int *render_vertices, int *vert_segnum_list)
{
	int i;
	short time_since_flash;

	for (i=0; i<MUZZLE_QUEUE_MAX; i++)
	{
		if (Muzzle_data[i].create_time)
		{
			time_since_flash = GameTime64 - Muzzle_data[i].create_time;
			if (time_since_flash < FLASH_LEN_FIXED_SECONDS)
			{
				g3s_lrgb ml;
				ml.r = ml.g = ml.b = ((FLASH_LEN_FIXED_SECONDS - time_since_flash) * FLASH_SCALE);
				apply_light(ml, Muzzle_data[i].segnum, &Muzzle_data[i].pos, n_render_vertices, render_vertices, vert_segnum_list, -1);
			}
			else
			{
				Muzzle_data[i].create_time = 0; // turn off this muzzle flash
			}
		}
	}
}

// Translation table to make flares flicker at different rates
fix Obj_light_xlate[16] = { 0x1234, 0x3321, 0x2468, 0x1735,
			    0x0123, 0x19af, 0x3f03, 0x232a,
			    0x2123, 0x39af, 0x0f03, 0x132a,
			    0x3123, 0x29af, 0x1f03, 0x032a };
// Flag array of objects lit last frame. Guaranteed to process this frame if lit last frame.
sbyte   Lighting_objects[MAX_OBJECTS];
#define MAX_HEADLIGHTS	8
object *Headlights[MAX_HEADLIGHTS];
int Num_headlights;

// ---------------------------------------------------------
// the colour of the light an object casts: from its model's or bitmaps' colours
static void object_light_rgb(object *obj, g3s_lrgb *c)
{
	int i, t_idx_s = -1, t_idx_e = -1;

	c->r = c->g = c->b = 255;

	switch (obj->render_type)
	{
		case RT_NONE:
			break; // no object - no light
		case RT_POLYOBJ:
		{
			polymodel *po = &Polygon_models[obj->rtype.pobj_info.model_num];
			if (po->n_textures <= 0)
			{
				// the colour of its outer shell (a laser bolt's colour); else all of its flat
				// polygons, the coloured ones first (the old way took whichever polygon happened
				// to face the camera last, often a laser's white core)
				int rgb[3], shell15, core15;
				if (g3_poly_get_shell_core(po->model_data, &shell15, &core15))
				{
					c->r = ((shell15 >> 10) & 31) * 255 / 31;
					c->g = ((shell15 >> 5) & 31) * 255 / 31;
					c->b = (shell15 & 31) * 255 / 31;
				}
				else if (g3_poly_get_vivid_rgb(po->model_data, rgb))
				{
					c->r = rgb[0];
					c->g = rgb[1];
					c->b = rgb[2];
				}
				else
				{
					int color = g3_poly_get_color(po->model_data);
					if (color)
					{
						c->r = gr_current_pal[color*3];
						c->g = gr_current_pal[color*3+1];
						c->b = gr_current_pal[color*3+2];
					}
				}
			}
			else
			{
				t_idx_s = ObjBitmaps[ObjBitmapPtrs[po->first_texture]].index;
				t_idx_e = t_idx_s + po->n_textures - 1;
			}
			break;
		}
		case RT_LASER:
		{
			t_idx_s = t_idx_e = Weapon_info[obj->id].bitmap.index;
			break;
		}
		case RT_POWERUP:
		{
			t_idx_s = Vclip[obj->rtype.vclip_info.vclip_num].frames[0].index;
			t_idx_e = Vclip[obj->rtype.vclip_info.vclip_num].frames[Vclip[obj->rtype.vclip_info.vclip_num].num_frames-1].index;
			break;
		}
		case RT_WEAPON_VCLIP:
		{
			t_idx_s = Vclip[Weapon_info[obj->id].weapon_vclip].frames[0].index;
			t_idx_e = Vclip[Weapon_info[obj->id].weapon_vclip].frames[Vclip[Weapon_info[obj->id].weapon_vclip].num_frames-1].index;
			break;
		}
		default:
		{
			t_idx_s = Vclip[obj->id].frames[0].index;
			t_idx_e = Vclip[obj->id].frames[Vclip[obj->id].num_frames-1].index;
			break;
		}
	}

	if (t_idx_s != -1 && t_idx_e != -1)
	{
		c->r = c->g = c->b = 0;
		for (i = t_idx_s; i <= t_idx_e; i++)
		{
			grs_bitmap *bm = &GameBitmaps[i];
			bitmap_index bi;
			bi.index = i;
			PIGGY_PAGE_IN(bi);
			c->r += bm->avg_color_rgb[0];
			c->g += bm->avg_color_rgb[1];
			c->b += bm->avg_color_rgb[2];
		}
	}

	// obviously this object did not give us any usable color. so let's do our own but with blackjack and hookers!
	if (c->r <= 0 && c->g <= 0 && c->b <= 0)
		c->r = c->g = c->b = 255;
}

// the colour a shot's or explosion's glow takes (ogl_fx): the colour of its light, strongest
// channel 1. A white-hot core then glows in the colour of the bolt.
void object_glow_tint(object *obj, float tint[3])
{
	g3s_lrgb c;
	float mx;
	const weapon_fx *wfx = weapon_fx_get(obj);
	if (wfx && wfx->has_color)
	{
		tint[0] = wfx->color[0]; tint[1] = wfx->color[1]; tint[2] = wfx->color[2];
	}
	else
	{
		object_light_rgb(obj, &c);
		tint[0] = (float)c.r; tint[1] = (float)c.g; tint[2] = (float)c.b;
		light_color_vivid(tint, 1.7f);
	}
	mx = tint[0] > tint[1] ? (tint[0] > tint[2] ? tint[0] : tint[2]) : (tint[1] > tint[2] ? tint[1] : tint[2]);
	if (mx <= 0)
	{
		tint[0] = tint[1] = tint[2] = 1.0f;
		return;
	}
	tint[0] /= mx; tint[1] /= mx; tint[2] /= mx;
}

// a flat-shaded shot's core colour, as it is drawn (ogl_fx makes it outshine the shell):
// core[3] = 1 when found, else 0
void object_glow_core(object *obj, float core[4])
{
	core[0] = core[1] = core[2] = core[3] = 0;
	if (obj->render_type == RT_POLYOBJ)
	{
		polymodel *po = &Polygon_models[obj->rtype.pobj_info.model_num];
		int shell15, core15;
		if (po->n_textures <= 0 && g3_poly_get_shell_core(po->model_data, &shell15, &core15) == 2)
		{
			int c = gr_find_closest_color_15bpp(core15);
			core[0] = gr_palette[c*3] / 63.0f; // as drawn (ogl_pal)
			core[1] = gr_palette[c*3+1] / 63.0f;
			core[2] = gr_palette[c*3+2] / 63.0f;
			core[3] = 1;
			ogl_vivid_rgb(core, ogl_flat_vivid); // as drawn (g3_draw_poly)
		}
	}
}

// set up a shot's or explosion's glow for ogl_fx (its colour, core strength and whiteness, from
// weapon_fx.cfg); returns the glow strength to draw it with: base times the weapon's glow
float object_glow_fx(object *obj, float base)
{
	const weapon_fx *wfx = weapon_fx_get(obj);
	// Enhanced Lighting off has no bloom to help a shot show, so its core is as vivid as weapon_fx.cfg says;
	// on, the bloom adds to it, so the core, whiteness and vividness come down by -enhshot (70% by default)
	const float k = enhanced_lighting_effects_on() ? GameArg.GfxEnhShot / 100.0f : 1.0f;
	object_glow_tint(obj, ogl_fx_face_tint);
	ogl_fx_face_shot[0] = 1.0f;
	ogl_fx_face_shot[1] = (wfx ? wfx->core : 1.0f) * k;
	ogl_fx_face_shot[2] = (wfx ? wfx->white : 0.35f) * k;
	// a weapon's own numbers for Enhanced Lighting on (extra columns in weapon_fx.cfg) are used as written
	if (wfx && enhanced_lighting_effects_on())
	{
		if (wfx->on_core >= 0.0f)
			ogl_fx_face_shot[1] = wfx->on_core;
		if (wfx->on_white >= 0.0f)
			ogl_fx_face_shot[2] = wfx->on_white;
	}
	ogl_flat_vivid = (wfx ? wfx->vivid : 0.0f) * k;
	if (wfx && enhanced_lighting_effects_on() && wfx->on_vivid >= 0.0f)
		ogl_flat_vivid = wfx->on_vivid;
	// VR eyes: energy weapons' shots glow (and so bloom) more, -vrglow (missiles and other
	// matter weapons as on the desktop)
	if (ogl_fx_vr_eye && obj->type == OBJ_WEAPON && !Weapon_info[obj->id].matter)
		return base * (wfx ? wfx->glow : 1.0f) * GameArg.GfxVRGlow / 100.0f;
	return base * (wfx ? wfx->glow : 1.0f);
}

void object_glow_reset(void)
{
	ogl_fx_face_tint[0] = ogl_fx_face_tint[1] = ogl_fx_face_tint[2] = 1.0f;
	ogl_fx_face_core[3] = 0;
	ogl_fx_face_shot[0] = ogl_fx_face_shot[1] = ogl_fx_face_shot[2] = 0;
	ogl_flat_vivid = 0;
}

// Enhanced Lighting Effects in a netgame: the host's switch (the netgame flag that was
// "Allow Colored Dynamic Lighting") also turns HDR off for everyone (ogl_fx.c)
int ogl_fx_enhanced_allowed(void)
{
	return !(Game_mode & GM_MULTI) || Newdemo_state == ND_STATE_PLAYBACK || Netgame.AllowColoredLighting; // a demo has no host switches
}

int enhanced_lighting_effects_on(void)
{
#ifdef OGL
	return PlayerCfg.DynLightColor && GameCfg.Hdr && !GameArg.GfxNoHdr && ogl_fx_enhanced_allowed();
#else
	return 0;
#endif
}

// Spawn-in flare (Enhanced Lighting Effects): where a ship appears, a bright blue-white light
// flares up and fades in a little over a second, lighting the walls round it (per pixel, so
// with their bumps and shine) and blooming in HDR. Only drawn, nothing sent over the network:
// every player's game makes its own when it shows a ship appearing.
#define SPAWN_PULSES        8
#define SPAWN_PULSE_RISE    0.08f   // seconds to full brightness
#define SPAWN_PULSE_LENGTH  1.2f    // seconds in all
#define SPAWN_PULSE_RADIUS  60.0f   // game units (a wall segment is 20)
static struct { float pos[3]; fix64 start; int on; } Spawn_pulse[SPAWN_PULSES];
static int Spawn_pulse_next;

void spawn_light_pulse(const vms_vector *pos)
{
	if (!enhanced_lighting_effects_on())
		return;
	Spawn_pulse[Spawn_pulse_next].pos[0] = f2fl(pos->x);
	Spawn_pulse[Spawn_pulse_next].pos[1] = f2fl(pos->y);
	Spawn_pulse[Spawn_pulse_next].pos[2] = f2fl(pos->z);
	Spawn_pulse[Spawn_pulse_next].start = GameTime64;
	Spawn_pulse[Spawn_pulse_next].on = 1;
	Spawn_pulse_next = (Spawn_pulse_next + 1) % SPAWN_PULSES;
}

#ifdef OGL
static void spawn_light_pulses_add(void)
{
	static const float dir[3] = { 0, 0, 1 };
	int i;
	for (i = 0; i < SPAWN_PULSES; i++)
	{
		float age, k, col[3];
		if (!Spawn_pulse[i].on)
			continue;
		age = f2fl(GameTime64 - Spawn_pulse[i].start);
		if (age < 0.0f || age >= SPAWN_PULSE_LENGTH || !enhanced_lighting_effects_on())
		{
			Spawn_pulse[i].on = 0; // done, or the clock went back (new level, loaded game)
			continue;
		}
		if (age < SPAWN_PULSE_RISE)
			k = age / SPAWN_PULSE_RISE;
		else
		{
			k = 1.0f - (age - SPAWN_PULSE_RISE) / (SPAWN_PULSE_LENGTH - SPAWN_PULSE_RISE);
			k *= k;
		}
		col[0] = 2.2f * k; col[1] = 3.4f * k; col[2] = 6.0f * k;
		ogl_fx_add_light_radius(OGL_FX_LIGHT_POINT, Spawn_pulse[i].pos, col, 3.8f * 64.0f, dir, SPAWN_PULSE_RADIUS);
	}
}
#endif

// ---------------------------------------------------------
// Enhanced Lighting Effects off (or not allowed by the host): the light of shots and explosions stays
// grey at the game's own strength, with only a faint tint of the weapon's colour (25%), so the light
// is still there and still reads as the right weapon, without the full colours.
#define GREY_TINT_PERCENT 25
static int grey_tint(const object *obj, int rgb[3])
{
	static const struct { int id; int r, g, b; } tints[] = {
		{ LASER_ID_L1, 150, 200, 255 }, { LASER_ID_L2, 150, 200, 255 },
		{ LASER_ID_L3, 150, 200, 255 }, { LASER_ID_L4, 150, 200, 255 },        // lasers: light blue
		{ VULCAN_ID, 255, 190, 90 },                                           // vulcan (and D1's Gauss): orange-yellow
		{ SPREADFIRE_ID, 150, 170, 255 }, { HOMING_ID, 150, 170, 255 },        // spreadfire, homers: bluish
		{ SMART_ID, 140, 255, 140 }, { PLAYER_SMART_HOMING_ID, 140, 255, 140 },// smart missile and its children: green
		{ FLARE_ID, 255, 235, 195 },                                           // flare: warm white
	};
	int i;
	if (obj->type == OBJ_FIREBALL)
	{
		rgb[0] = 255; rgb[1] = 200; rgb[2] = 120;                              // explosions: faint orange-yellow
		return 1;
	}
	if (obj->type != OBJ_WEAPON)
		return 0;
	for (i = 0; i < (int)(sizeof(tints) / sizeof(tints[0])); i++)
		if (tints[i].id == obj->id)
		{
			rgb[0] = tints[i].r; rgb[1] = tints[i].g; rgb[2] = tints[i].b;
			return 1;
		}
	return 0;
}

static g3s_lrgb grey_tinted(const object *obj, g3s_lrgb grey)
{
	int t[3];
	float c[3], sum, base;
	int i;
	if (!grey_tint(obj, t) || grey.r <= 0)
		return grey;
	for (i = 0; i < 3; i++)
		c[i] = (100 - GREY_TINT_PERCENT) / 100.0f + GREY_TINT_PERCENT / 100.0f * (t[i] / 255.0f);
	sum = c[0] + c[1] + c[2];
	base = (float)grey.r * 3.0f / sum;   // the same total light as the grey
	grey.r = (fix)(base * c[0]);
	grey.g = (fix)(base * c[1]);
	grey.b = (fix)(base * c[2]);
	return grey;
}

g3s_lrgb compute_light_emission(int objnum)
{
	object *obj = &Objects[objnum];
	int compute_color = 0;
	float cscale = 255.0;
	fix light_intensity = 0;
	g3s_lrgb lemission, obj_color = { 255, 255, 255 };

	switch (obj->type)
	{
		case OBJ_PLAYER:
			{
				vms_vector sthrust = obj->mtype.phys_info.thrust;
				fix k = fixmuldiv(obj->mtype.phys_info.mass,obj->mtype.phys_info.drag,(f1_0-obj->mtype.phys_info.drag));
				// smooth thrust value like set_thrust_from_velocity()
				vm_vec_copy_scale(&sthrust,&obj->mtype.phys_info.velocity,k);
				light_intensity = max(vm_vec_mag_quick(&sthrust)/4, F1_0*2) + F1_0/2;
			break;
		}
		case OBJ_FIREBALL:
			if (obj->id != 0xff)
			{
				if (obj->lifeleft < F1_0*4)
					light_intensity = fixmul(fixdiv(obj->lifeleft, Vclip[obj->id].play_time), Vclip[obj->id].light_value);
				else
					light_intensity = Vclip[obj->id].light_value;
			}
			else
				 light_intensity = 0;
			break;
		case OBJ_ROBOT:
			light_intensity = F1_0/2;	// F1_0*Robot_info[obj->id].lightcast;
			break;
		case OBJ_WEAPON:
		{
			fix tval = Weapon_info[obj->id].light;

			if (obj->id == FLARE_ID )
				light_intensity = 2* (min(tval, obj->lifeleft) + ((((fix)GameTime64) ^ Obj_light_xlate[objnum&0x0f]) & 0x3fff));
			else
				light_intensity = tval;
			break;
		}
		case OBJ_POWERUP:
			light_intensity = Powerup_info[obj->id].light;
			break;
		case OBJ_DEBRIS:
			light_intensity = F1_0/4;
			break;
		case OBJ_LIGHT:
			light_intensity = obj->ctype.light_info.intensity;
			break;
		default:
			light_intensity = 0;
			break;
	}

	lemission.r = lemission.g = lemission.b = light_intensity;

	if (!PlayerCfg.DynLightColor) // colored lights not desired so use intensity only OR no intensity (== no light == no color) at all
		return grey_tinted(obj, lemission);

	if(Game_mode & GM_MULTI && Newdemo_state != ND_STATE_PLAYBACK && ! Netgame.AllowColoredLighting)
		return grey_tinted(obj, lemission);

	switch (obj->type) // find out if given object should cast colored light and compute if so
	{
		case OBJ_FIREBALL:
		case OBJ_WEAPON:
		case OBJ_FLARE:
			compute_color = 1;
			break;
		case OBJ_POWERUP:
		{
			switch (obj->id)
			{
				case POW_EXTRA_LIFE:
				case POW_ENERGY:
				case POW_SHIELD_BOOST:
				case POW_KEY_BLUE:
				case POW_KEY_RED:
				case POW_KEY_GOLD:
				case POW_CLOAK:
				case POW_INVULNERABILITY:
					compute_color = 1;
					break;
				default:
					break;
			}
			break;
		}
	}

	if (compute_color)
	{
		if (light_intensity < F1_0) // for every effect we want color, increase light_intensity so the effect becomes barely visible
			light_intensity = F1_0;

		object_light_rgb(obj, &obj_color);

		// scale color to light intensity
		cscale = ((float)(light_intensity*3)/(obj_color.r+obj_color.g+obj_color.b));
		lemission.r = obj_color.r * cscale;
		lemission.g = obj_color.g * cscale;
		lemission.b = obj_color.b * cscale;
	}

	return lemission;
}

// ----------------------------------------------------------------------------------------------
void set_dynamic_light(void)
{
	int	vv;
	int	objnum;
	int	n_render_vertices;
	int	render_vertices[MAX_VERTICES];
	int	vert_segnum_list[MAX_VERTICES];
	sbyte   render_vertex_flags[MAX_VERTICES];
	int	render_seg,segnum, v;

	Num_headlights = 0;
	weapon_fx_poll();

#ifdef OGL
	ogl_fx_lights_begin();
#endif
	if (!Do_dynamic_light)
	{
#ifdef OGL
		ogl_fx_lights_end();
#endif
		return;
	}

	// No longer limited to 60 times a second (as in D2): the per-pixel lighting (ogl_fx)
	// starts each call with an empty light list, so a skipped call left that frame
	// with no moving lights at all, and in VR the second eye was skipped most of the
	// time. Lights flickered on and off.

	memset(render_vertex_flags, 0, Highest_vertex_index+1);

	//	Create list of vertices that need to be looked at for setting of ambient light.
	n_render_vertices = 0;
	for (render_seg=0; render_seg<N_render_segs; render_seg++) {
		segnum = Render_list[render_seg];
		if (segnum != -1) {
			int	*vp = Segments[segnum].verts;
			for (v=0; v<MAX_VERTICES_PER_SEGMENT; v++) {
				int	vnum = vp[v];
				if (vnum<0 || vnum>Highest_vertex_index) {
					Int3();		//invalid vertex number
					continue;	//ignore it, and go on to next one
				}
				if (!render_vertex_flags[vnum]) {
					render_vertex_flags[vnum] = 1;
					render_vertices[n_render_vertices] = vnum;
					vert_segnum_list[n_render_vertices] = segnum;
					n_render_vertices++;
				}
			}
		}
	}

	for (vv=0; vv<n_render_vertices; vv++) {
		int	vertnum;

		vertnum = render_vertices[vv];
		Assert(vertnum >= 0 && vertnum <= Highest_vertex_index);
		Dynamic_light[vertnum].r = Dynamic_light[vertnum].g = Dynamic_light[vertnum].b = 0;
	}

	cast_muzzle_flash_light(n_render_vertices, render_vertices, vert_segnum_list);

	for (objnum=0; objnum<=Highest_object_index; objnum++)
	{
		object		*obj = &Objects[objnum];
		vms_vector	*objpos = &obj->pos;
		g3s_lrgb	obj_light_emission;

		obj_light_emission = compute_light_emission(objnum);

		if (((obj_light_emission.r+obj_light_emission.g+obj_light_emission.b)/3) > 0)
			apply_light(obj_light_emission, obj->segnum, objpos, n_render_vertices, render_vertices, vert_segnum_list, objnum);
	}
#ifdef OGL
	spawn_light_pulses_add();
	ogl_fx_lights_end();
#endif
}

// ---------------------------------------------------------

#define HEADLIGHT_BOOST_SCALE 8		//how much to scale light when have headlight boost

fix	Beam_brightness = (F1_0/2);	//global saying how bright the light beam is

#define MAX_DIST_LOG	6							//log(MAX_DIST-expressed-as-integer)
#define MAX_DIST		(f1_0<<MAX_DIST_LOG)	//no light beyond this dist

fix compute_headlight_light_on_object(object *objp)
{
	int	i;
	fix	light;

	//	Let's just illuminate players and robots for speed reasons, ok?
	if ((objp->type != OBJ_ROBOT) && (objp->type	!= OBJ_PLAYER))
		return 0;

	light = 0;

	for (i=0; i<Num_headlights; i++) {
		fix			dot, dist;
		vms_vector	vec_to_obj;
		object		*light_objp;

		light_objp = Headlights[i];

		vm_vec_sub(&vec_to_obj, &objp->pos, &light_objp->pos);
		dist = vm_vec_normalize_quick(&vec_to_obj);
		if (dist > 0) {
			dot = vm_vec_dot(&light_objp->orient.fvec, &vec_to_obj);

			if (dot < F1_0/2)
				light += fixdiv(HEADLIGHT_SCALE, fixmul(HEADLIGHT_SCALE, dist));	//	Do the normal thing, but darken around headlight.
			else
				light += fixmul(fixmul(dot, dot), HEADLIGHT_SCALE)/8;
		}
	}

	return light;
}

//compute the average dynamic light in a segment.  Takes the segment number
g3s_lrgb compute_seg_dynamic_light(int segnum)
{
	g3s_lrgb sum, seg_lrgb;
	segment *seg;
	int *verts;

	seg = &Segments[segnum];

	verts = seg->verts;
	sum.r = sum.g = sum.b = 0;

	sum.r += Dynamic_light[*verts].r;
	sum.g += Dynamic_light[*verts].g;
	sum.b += Dynamic_light[*verts++].b;
	sum.r += Dynamic_light[*verts].r;
	sum.g += Dynamic_light[*verts].g;
	sum.b += Dynamic_light[*verts++].b;
	sum.r += Dynamic_light[*verts].r;
	sum.g += Dynamic_light[*verts].g;
	sum.b += Dynamic_light[*verts++].b;
	sum.r += Dynamic_light[*verts].r;
	sum.g += Dynamic_light[*verts].g;
	sum.b += Dynamic_light[*verts++].b;
	sum.r += Dynamic_light[*verts].r;
	sum.g += Dynamic_light[*verts].g;
	sum.b += Dynamic_light[*verts++].b;
	sum.r += Dynamic_light[*verts].r;
	sum.g += Dynamic_light[*verts].g;
	sum.b += Dynamic_light[*verts++].b;
	sum.r += Dynamic_light[*verts].r;
	sum.g += Dynamic_light[*verts].g;
	sum.b += Dynamic_light[*verts++].b;
	sum.r += Dynamic_light[*verts].r;
	sum.g += Dynamic_light[*verts].g;
	sum.b += Dynamic_light[*verts].b;
	
	seg_lrgb.r = sum.r >> 3;
	seg_lrgb.g = sum.g >> 3;
	seg_lrgb.b = sum.b >> 3;

	return seg_lrgb;
}

g3s_lrgb object_light[MAX_OBJECTS];
int object_sig[MAX_OBJECTS];
object *old_viewer;
int reset_lighting_hack;
#define LIGHT_RATE i2f(4) //how fast the light ramps up

void start_lighting_frame(object *viewer)
{
	reset_lighting_hack = (viewer != old_viewer);
	old_viewer = viewer;
}

//compute the lighting for an object.  Takes a pointer to the object,
//and possibly a rotated 3d point.  If the point isn't specified, the
//object's center point is rotated.
g3s_lrgb compute_object_light(object *obj,vms_vector *rotated_pnt)
{
	g3s_lrgb light, seg_dl;
	fix mlight;
	g3s_point objpnt;
	int objnum = obj-Objects;
	// the observer camera is a copy outside the object list: no per-object smoothing slot for it
	const int own = obj >= Objects && obj < Objects + MAX_OBJECTS;

	if (!rotated_pnt)
	{
		g3_rotate_point(&objpnt,&obj->pos);
		rotated_pnt = &objpnt.p3_vec;
	}

	//First, get static (mono) light for this segment
	light.r = light.g = light.b = Segments[obj->segnum].static_light;

	//Now, maybe return different value to smooth transitions
	if (own && !reset_lighting_hack && object_sig[objnum] == obj->signature)
	{
		fix frame_delta;
		g3s_lrgb delta_light;

		delta_light.r = light.r - object_light[objnum].r;
		delta_light.g = light.g - object_light[objnum].g;
		delta_light.b = light.b - object_light[objnum].b;

		frame_delta = fixmul(LIGHT_RATE,FrameTime);

		if (abs(((delta_light.r+delta_light.g+delta_light.b)/3)) <= frame_delta)
		{
			object_light[objnum] = light;		//we've hit the goal
		}
		else
		{
			if (((delta_light.r+delta_light.g+delta_light.b)/3) < 0)
			{
				light.r = object_light[objnum].r -= frame_delta;
				light.g = object_light[objnum].g -= frame_delta;
				light.b = object_light[objnum].b -= frame_delta;
			}
			else
			{
				light.r = object_light[objnum].r += frame_delta;
				light.g = object_light[objnum].g += frame_delta;
				light.b = object_light[objnum].b += frame_delta;
			}
		}

	}
	else if (own) //new object, initialize 
	{
		object_sig[objnum] = obj->signature;
		object_light[objnum].r = light.r;
		object_light[objnum].g = light.g;
		object_light[objnum].b = light.b;
	}

	//Next, add in (NOTE: WHITE) headlight on this object
	mlight = compute_headlight_light_on_object(obj);
	light.r += mlight;
	light.g += mlight;
	light.b += mlight;
 
	//Finally, add in dynamic light for this segment
	if (!Object_light_skip_dynamic) // unless the shader adds it per pixel (ogl_fx)
	{
		seg_dl = compute_seg_dynamic_light(obj->segnum);
		light.r += seg_dl.r;
		light.g += seg_dl.g;
		light.b += seg_dl.b;
	}

	return light;
}
