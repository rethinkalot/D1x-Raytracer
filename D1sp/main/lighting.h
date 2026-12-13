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
 * Lighting system prototypes, structures, etc.
 *
 */


#ifndef _LIGHTING_H
#define _LIGHTING_H

#define MAX_LIGHT       0x10000     // max value

#define MIN_LIGHT_DIST  (F1_0*4)

extern fix Beam_brightness;
extern g3s_lrgb Dynamic_light[MAX_VERTICES];

extern void set_dynamic_light(void);

// Compute the lighting from the headlight for a given vertex on a face.
// Takes:
//  point - the 3d coords of the point
//  face_light - a scale factor derived from the surface normal of the face
// If no surface normal effect is wanted, pass F1_0 for face_light
fix compute_headlight_light(vms_vector *point,fix face_light);

// compute the average dynamic light in a segment.  Takes the segment number
g3s_lrgb compute_seg_dynamic_light(int segnum);

// compute the lighting for an object.  Takes a pointer to the object,
// and possibly a rotated 3d point.  If the point isn't specified, the
// object's center point is rotated.
g3s_lrgb compute_object_light(object *obj,vms_vector *rotated_pnt);

// set while a model is lit per pixel (ogl_fx): compute_object_light leaves out
// the segment's dynamic light, which the shader adds per pixel instead
extern int Object_light_skip_dynamic;

// turn headlight boost on & off
void toggle_headlight_active(void);

// the colour a shot's or explosion's glow takes (ogl_fx), strongest channel 1
void object_glow_tint(object *obj, float tint[3]);
// weapon_fx.cfg: the look of each weapon's shots (see lighting.c)
typedef struct weapon_fx {
	int set, has_color;
	float color[3];      // 0-1, when has_color
	float light;         // x -shotlight
	float radius;        // game units, 0 = the game's own reach
	float glow;          // x the shot's glow
	float core;          // x -lasercore
	float white;         // 0-1: how far the core goes toward white
	float vivid;         // 0 = as drawn; >0 pushes a flat-coloured bolt's colours away from white
	float scale;         // hit explosions: size of the explosion picture, x (1 = as the game has it)
	float on_vivid;      // with Enhanced Lighting on: this vividness instead of the one above eased by -enhshot (-1 = eased)
	float on_core, on_white; // with Enhanced Lighting on: this core / whiteness instead (-1 = the ones above, eased by -enhshot)
} weapon_fx;
extern int Explosion_weapon;                          // set around a shot's hit explosion so it can take that weapon's colour (-1 = none)
fix explosion_hit_size(int weapon_id, fix size);    // a weapon's hit explosion size, with its "_hit" scale
void explosion_note_source(int objnum);              // called for each new explosion
const weapon_fx *weapon_fx_get(const object *obj);
int explosion_spark_tint(const object *obj, float tint[3]);  // a hit explosion in its weapon's colour for the sparks; 0 = the usual orange
extern int Explosion_muzzle;                         // set around a muzzle flash: the weapon id + 1, 0 = not one   // NULL unless a shot or an explosion
void weapon_fx_poll(void);                           // read the file again if it changed
float object_glow_fx(object *obj, float base);      // set a shot's glow up for ogl_fx; its glow strength
void object_glow_reset(void);

// Enhanced Lighting Effects (Graphics menu; in a netgame also the host's switch): coloured
// dynamic light and HDR both on
int enhanced_lighting_effects_on(void);
// a ship has just appeared here (respawn, level start): a short flare of light
void spawn_light_pulse(const vms_vector *pos);

// a flat-shaded shot's core colour as drawn; core[3] = 1 when it has one
void object_glow_core(object *obj, float core[4]);

#endif /* _LIGHTING_H */
