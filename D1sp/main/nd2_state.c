#include <stdlib.h>
#include <stddef.h>
#include <string.h>

#include "inferno.h"
#include "maths.h"
#include "game.h"
#include "object.h"
#include "player.h"
#include "wall.h"
#include "switch.h"
#include "fuelcen.h"
#include "cntrlcen.h"
#include "ai.h"
#include "morph.h"
#include "laser.h"
#include "render.h"
#include "nd2_state.h"

#define ND2_STATE_VERSION 11
#define ND2_SECTION_WALLS 1
#define ND2_SECTION_TRIGGERS 2
#define ND2_SECTION_MATCENS 3
#define ND2_SECTION_CONTROL_CENTER 4
#define ND2_SECTION_AI 5
#define ND2_SECTION_MORPH 6
#define ND2_SECTION_RNG 7
#define ND2_SECTION_CAMERA 8
#define ND2_SECTION_MUZZLE 9

/* These camera globals predate a common camera header. */
extern object *Viewer_save;
extern object *slew_obj;
extern object *endlevel_camera;
extern int Player_flags_save;
extern fix Camera_to_player_dist_goal;
extern ubyte Control_type_save, Render_type_save;
extern vms_angvec camera_desired_angles, camera_cur_angles;

static int put(nd2_state_buffer *b, const void *p, size_t n)
{
	unsigned char *grown;
	size_t capacity;
	if (n > (size_t)-1 - b->size)
		return 0;
	if (b->size + n > b->capacity) {
		capacity = b->capacity ? b->capacity : 4096;
		while (capacity < b->size + n) {
			if (capacity > (size_t)-1 / 2)
				return 0;
			capacity *= 2;
		}
		grown = realloc(b->data, capacity);
		if (!grown)
			return 0;
		b->data = grown;
		b->capacity = capacity;
	}
	memcpy(b->data + b->size, p, n);
	b->size += n;
	return 1;
}

static int put_u8(nd2_state_buffer *b, uint8_t v) { return put(b, &v, 1); }
static int put_u16(nd2_state_buffer *b, uint16_t v)
{
	unsigned char p[2] = { (unsigned char)v, (unsigned char)(v >> 8) };
	return put(b, p, sizeof(p));
}
static int put_u32(nd2_state_buffer *b, uint32_t v)
{
	unsigned char p[4] = { (unsigned char)v, (unsigned char)(v >> 8),
		(unsigned char)(v >> 16), (unsigned char)(v >> 24) };
	return put(b, p, sizeof(p));
}
static int put_u64(nd2_state_buffer *b, uint64_t v)
{
	unsigned char p[8];
	int i;
	for (i = 0; i != 8; ++i)
		p[i] = (unsigned char)(v >> (i * 8));
	return put(b, p, sizeof(p));
}
static int put_i16(nd2_state_buffer *b, int16_t v) { return put_u16(b, (uint16_t)v); }
static int put_i32(nd2_state_buffer *b, int32_t v) { return put_u32(b, (uint32_t)v); }
static int put_fix(nd2_state_buffer *b, fix v) { return put_i32(b, (int32_t)v); }
static int put_fix64(nd2_state_buffer *b, fix64 v) { return put_u64(b, (uint64_t)v); }

static int put_vec(nd2_state_buffer *b, const vms_vector *v)
{
	return put_fix(b, v->x) && put_fix(b, v->y) && put_fix(b, v->z);
}
static int put_matrix(nd2_state_buffer *b, const vms_matrix *m)
{
	return put_vec(b, &m->rvec) && put_vec(b, &m->uvec) && put_vec(b, &m->fvec);
}
static int put_angvec(nd2_state_buffer *b, const vms_angvec *a)
{
	return put_i16(b, a->p) && put_i16(b, a->b) && put_i16(b, a->h);
}
static int put_bytes(nd2_state_buffer *b, const void *p, size_t n) { return put(b, p, n); }

static int begin_section(nd2_state_buffer *b, uint16_t tag, size_t *payload)
{
	if (!put_u16(b, tag) || !put_u32(b, 0)) return 0;
	*payload = b->size;
	return 1;
}

static int end_section(nd2_state_buffer *b, size_t payload)
{
	size_t n = b->size - payload;
	if (n > UINT32_MAX) return 0;
	b->data[payload - 4] = (unsigned char)n;
	b->data[payload - 3] = (unsigned char)(n >> 8);
	b->data[payload - 2] = (unsigned char)(n >> 16);
	b->data[payload - 1] = (unsigned char)(n >> 24);
	return 1;
}

static int put_wall(nd2_state_buffer *b, const wall *w)
{
	return put_i32(b, w->segnum) && put_i32(b, w->sidenum) && put_fix(b, w->hps) &&
		put_i32(b, w->linked_wall) && put_u8(b, w->type) && put_u8(b, w->flags) &&
		put_u8(b, w->state) && put_u8(b, (uint8_t)w->trigger) &&
		put_u8(b, (uint8_t)w->clip_num) && put_u8(b, w->keys) && put_i16(b, w->pad);
}

static int put_active_door(nd2_state_buffer *b, const active_door *d)
{
	return put_i32(b, d->n_parts) && put_i16(b, d->front_wallnum[0]) &&
		put_i16(b, d->front_wallnum[1]) && put_i16(b, d->back_wallnum[0]) &&
		put_i16(b, d->back_wallnum[1]) && put_fix(b, d->time);
}

static int put_trigger(nd2_state_buffer *b, const trigger *t)
{
	int i;
	if (!put_u8(b, (uint8_t)t->type) || !put_i16(b, t->flags) || put_fix(b, t->value) == 0 ||
		!put_fix(b, t->time) || !put_u8(b, (uint8_t)t->link_num) || !put_i16(b, t->num_links)) return 0;
	for (i = 0; i != MAX_WALLS_PER_LINK; ++i)
		if (!put_i16(b, t->seg[i]) || !put_i16(b, t->side[i])) return 0;
	return 1;
}

static int put_matcen(nd2_state_buffer *b, const matcen_info *m)
{
	return put_i32(b, m->robot_flags[0]) && put_fix(b, m->hit_points) &&
		put_fix(b, m->interval) && put_i16(b, m->segnum) && put_i16(b, m->fuelcen_num);
}

static int put_fuelcen(nd2_state_buffer *b, const FuelCenter *f)
{
	return put_i32(b, f->Type) && put_i32(b, f->segnum) && put_u8(b, (uint8_t)f->Flag) &&
		put_u8(b, (uint8_t)f->Enabled) && put_u8(b, (uint8_t)f->Lives) && put_u8(b, (uint8_t)f->dum1) &&
		put_fix(b, f->Capacity) && put_fix(b, f->MaxCapacity) && put_fix(b, f->Timer) &&
		put_fix(b, f->Disable_time) && put_vec(b, &f->Center);
}

static int put_muzzle(nd2_state_buffer *b, const muzzle_info *m)
{
	return put_fix64(b, m->create_time) && put_i16(b, m->segnum) && put_vec(b, &m->pos);
}

enum nd2_object_field_mask {
	ND2_OBJECT_FIELD_SIGNATURE = UINT32_C(1) << 0,
	ND2_OBJECT_FIELD_TYPE = UINT32_C(1) << 1,
	ND2_OBJECT_FIELD_ID = UINT32_C(1) << 2,
	ND2_OBJECT_FIELD_NEXT = UINT32_C(1) << 3,
	ND2_OBJECT_FIELD_PREV = UINT32_C(1) << 4,
	ND2_OBJECT_FIELD_CONTROL_TYPE = UINT32_C(1) << 5,
	ND2_OBJECT_FIELD_MOVEMENT_TYPE = UINT32_C(1) << 6,
	ND2_OBJECT_FIELD_RENDER_TYPE = UINT32_C(1) << 7,
	ND2_OBJECT_FIELD_FLAGS = UINT32_C(1) << 8,
	ND2_OBJECT_FIELD_SEGNUM = UINT32_C(1) << 9,
	ND2_OBJECT_FIELD_ATTACHED_OBJ = UINT32_C(1) << 10,
	ND2_OBJECT_FIELD_POS = UINT32_C(1) << 11,
	ND2_OBJECT_FIELD_ORIENT = UINT32_C(1) << 12,
	ND2_OBJECT_FIELD_SIZE = UINT32_C(1) << 13,
	ND2_OBJECT_FIELD_SHIELDS = UINT32_C(1) << 14,
	ND2_OBJECT_FIELD_LAST_POS = UINT32_C(1) << 15,
	ND2_OBJECT_FIELD_CONTAINS_TYPE = UINT32_C(1) << 16,
	ND2_OBJECT_FIELD_CONTAINS_ID = UINT32_C(1) << 17,
	ND2_OBJECT_FIELD_CONTAINS_COUNT = UINT32_C(1) << 18,
	ND2_OBJECT_FIELD_MATCEN_CREATOR = UINT32_C(1) << 19,
	ND2_OBJECT_FIELD_LIFELEFT = UINT32_C(1) << 20,
	ND2_OBJECT_FIELD_MOVEMENT = UINT32_C(1) << 21,
	ND2_OBJECT_FIELD_CONTROL = UINT32_C(1) << 22,
	ND2_OBJECT_FIELD_RENDER = UINT32_C(1) << 23
};

enum nd2_player_field_mask {
	ND2_PLAYER_FIELD_CALLSIGN = UINT64_C(1) << 0,
	ND2_PLAYER_FIELD_NET_ADDRESS = UINT64_C(1) << 1,
	ND2_PLAYER_FIELD_CONNECTED = UINT64_C(1) << 2,
	ND2_PLAYER_FIELD_OBJNUM = UINT64_C(1) << 3,
	ND2_PLAYER_FIELD_PACKETS_GOT = UINT64_C(1) << 4,
	ND2_PLAYER_FIELD_PACKETS_SENT = UINT64_C(1) << 5,
	ND2_PLAYER_FIELD_FLAGS = UINT64_C(1) << 6,
	ND2_PLAYER_FIELD_ENERGY = UINT64_C(1) << 7,
	ND2_PLAYER_FIELD_SHIELDS = UINT64_C(1) << 8,
	ND2_PLAYER_FIELD_SHIELDS_DELTA = UINT64_C(1) << 9,
	ND2_PLAYER_FIELD_SHIELDS_TIME = UINT64_C(1) << 10,
	ND2_PLAYER_FIELD_SHIELDS_TIME_HOURS = UINT64_C(1) << 11,
	ND2_PLAYER_FIELD_SHIELDS_CERTAIN = UINT64_C(1) << 12,
	ND2_PLAYER_FIELD_LIVES = UINT64_C(1) << 13,
	ND2_PLAYER_FIELD_LEVEL = UINT64_C(1) << 14,
	ND2_PLAYER_FIELD_LASER_LEVEL = UINT64_C(1) << 15,
	ND2_PLAYER_FIELD_STARTING_LEVEL = UINT64_C(1) << 16,
	ND2_PLAYER_FIELD_KILLER_OBJNUM = UINT64_C(1) << 17,
	ND2_PLAYER_FIELD_PRIMARY_WEAPON_FLAGS = UINT64_C(1) << 18,
	ND2_PLAYER_FIELD_SECONDARY_WEAPON_FLAGS = UINT64_C(1) << 19,
	ND2_PLAYER_FIELD_PRIMARY_AMMO = UINT64_C(1) << 20,
	ND2_PLAYER_FIELD_SECONDARY_AMMO = UINT64_C(1) << 21,
	ND2_PLAYER_FIELD_PRIMARY_WEAPON = UINT64_C(1) << 22,
	ND2_PLAYER_FIELD_SECONDARY_WEAPON = UINT64_C(1) << 23,
	ND2_PLAYER_FIELD_LAST_SCORE = UINT64_C(1) << 24,
	ND2_PLAYER_FIELD_SCORE = UINT64_C(1) << 25,
	ND2_PLAYER_FIELD_TIME_LEVEL = UINT64_C(1) << 26,
	ND2_PLAYER_FIELD_TIME_TOTAL = UINT64_C(1) << 27,
	ND2_PLAYER_FIELD_CLOAK_TIME = UINT64_C(1) << 28,
	ND2_PLAYER_FIELD_INVULNERABLE_TIME = UINT64_C(1) << 29,
	ND2_PLAYER_FIELD_KILL_GOAL_COUNT = UINT64_C(1) << 30,
	ND2_PLAYER_FIELD_NET_KILLED_TOTAL = UINT64_C(1) << 31,
	ND2_PLAYER_FIELD_NET_KILLS_TOTAL = UINT64_C(1) << 32,
	ND2_PLAYER_FIELD_NUM_KILLS_LEVEL = UINT64_C(1) << 33,
	ND2_PLAYER_FIELD_NUM_KILLS_TOTAL = UINT64_C(1) << 34,
	ND2_PLAYER_FIELD_NUM_ROBOTS_LEVEL = UINT64_C(1) << 35,
	ND2_PLAYER_FIELD_NUM_ROBOTS_TOTAL = UINT64_C(1) << 36,
	ND2_PLAYER_FIELD_HOSTAGES_RESCUED_TOTAL = UINT64_C(1) << 37,
	ND2_PLAYER_FIELD_HOSTAGES_TOTAL = UINT64_C(1) << 38,
	ND2_PLAYER_FIELD_HOSTAGES_ON_BOARD = UINT64_C(1) << 39,
	ND2_PLAYER_FIELD_HOSTAGES_LEVEL = UINT64_C(1) << 40,
	ND2_PLAYER_FIELD_HOMING_OBJECT_DIST = UINT64_C(1) << 41,
	ND2_PLAYER_FIELD_HOURS_LEVEL = UINT64_C(1) << 42,
	ND2_PLAYER_FIELD_HOURS_TOTAL = UINT64_C(1) << 43
};

static int object_has_movement_payload(const object *o)
{
	return o->movement_type == MT_PHYSICS || o->movement_type == MT_SPINNING;
}

static int object_has_control_payload(const object *o)
{
	switch (o->control_type) {
		case CT_WEAPON:
		case CT_EXPLOSION:
		case CT_AI:
		case CT_LIGHT:
		case CT_POWERUP:
		case CT_CNTRLCEN:
			return 1;
		default:
			return 0;
	}
}

static int object_has_render_payload(const object *o)
{
	return o->render_type == RT_POLYOBJ || o->render_type == RT_FIREBALL ||
		o->render_type == RT_HOSTAGE || o->render_type == RT_POWERUP ||
		o->render_type == RT_WEAPON_VCLIP;
}

static int object_movement_changed(const object *o, const object *previous)
{
	if (!object_has_movement_payload(o))
		return 0;
	if (!previous || o->movement_type != previous->movement_type)
		return 1;
	if (o->movement_type == MT_PHYSICS)
		return memcmp(&o->mtype.phys_info, &previous->mtype.phys_info, sizeof(o->mtype.phys_info)) != 0;
	return memcmp(&o->mtype.spin_rate, &previous->mtype.spin_rate, sizeof(o->mtype.spin_rate)) != 0;
}

static int object_control_changed(const object *o, const object *previous)
{
	if (!object_has_control_payload(o))
		return 0;
	if (!previous || o->control_type != previous->control_type)
		return 1;
	switch (o->control_type) {
		case CT_WEAPON:
			return memcmp(&o->ctype.laser_info, &previous->ctype.laser_info, sizeof(o->ctype.laser_info)) != 0;
		case CT_EXPLOSION:
			return memcmp(&o->ctype.expl_info, &previous->ctype.expl_info, sizeof(o->ctype.expl_info)) != 0;
		case CT_AI:
			return memcmp(&o->ctype.ai_info, &previous->ctype.ai_info, sizeof(o->ctype.ai_info)) != 0;
		case CT_LIGHT:
			return memcmp(&o->ctype.light_info, &previous->ctype.light_info, sizeof(o->ctype.light_info)) != 0;
		case CT_POWERUP:
			return memcmp(&o->ctype.powerup_info, &previous->ctype.powerup_info, sizeof(o->ctype.powerup_info)) != 0;
		case CT_CNTRLCEN:
			return memcmp(&o->ctype.reactor_info, &previous->ctype.reactor_info, sizeof(o->ctype.reactor_info)) != 0;
		default:
			return 0;
	}
}

static int object_render_changed(const object *o, const object *previous)
{
	if (!object_has_render_payload(o))
		return 0;
	if (!previous || o->render_type != previous->render_type) {
		if (o->render_type == RT_POLYOBJ)
			return 1;
		if (o->render_type == RT_FIREBALL || o->render_type == RT_HOSTAGE ||
			o->render_type == RT_POWERUP || o->render_type == RT_WEAPON_VCLIP)
			return 1;
		return 0;
	}
	if (o->render_type == RT_POLYOBJ)
		return memcmp(&o->rtype.pobj_info, &previous->rtype.pobj_info, sizeof(o->rtype.pobj_info)) != 0;
	return memcmp(&o->rtype.vclip_info, &previous->rtype.vclip_info, sizeof(o->rtype.vclip_info)) != 0;
}

static int put_object_movement(nd2_state_buffer *b, const object *o)
{
	if (o->movement_type == MT_PHYSICS) {
		const physics_info *p = &o->mtype.phys_info;
		return put_vec(b, &p->velocity) && put_vec(b, &p->thrust) &&
			put_fix(b, p->mass) && put_fix(b, p->drag) && put_fix(b, p->brakes) &&
			put_vec(b, &p->rotvel) && put_vec(b, &p->rotthrust) &&
			put_i16(b, p->turnroll) && put_u16(b, p->flags);
	}
	if (o->movement_type == MT_SPINNING)
		return put_vec(b, &o->mtype.spin_rate);
	return 1;
}

static int put_object_control(nd2_state_buffer *b, const object *o)
{
	int i;
	if (o->control_type == CT_WEAPON) {
		const laser_info *l = &o->ctype.laser_info;
		return put_i16(b, l->parent_type) && put_i16(b, l->parent_num) &&
			put_i32(b, l->parent_signature) && put_fix64(b, l->creation_time) &&
			put_i16(b, l->last_hitobj) &&
			//put_bytes(b, l->hitobj_list, MAX_OBJECTS) && // large and unneccessary
			put_i16(b, l->track_goal) && put_fix(b, l->multiplier) &&
			put_i32(b, l->creation_framecount);
	} else if (o->control_type == CT_EXPLOSION) {
		const explosion_info *e = &o->ctype.expl_info;
		return put_fix(b, e->spawn_time) && put_fix(b, e->delete_time) &&
			put_i16(b, e->delete_objnum) && put_i16(b, e->attach_parent) &&
			put_i16(b, e->prev_attach) && put_i16(b, e->next_attach);
	} else if (o->control_type == CT_AI) {
		const ai_static *a = &o->ctype.ai_info;
		if (!put_u8(b, a->behavior)) return 0;
		for (i = 0; i != MAX_AI_FLAGS; ++i)
			if (!put_u8(b, (uint8_t)a->flags[i])) return 0;
		return put_i16(b, a->hide_segment) && put_i16(b, a->hide_index) &&
			put_i16(b, a->path_length) && put_i16(b, a->cur_path_index) &&
			put_i16(b, a->follow_path_start_seg) && put_i16(b, a->follow_path_end_seg) &&
			put_i32(b, a->danger_laser_signature) && put_i16(b, a->danger_laser_num);
	} else if (o->control_type == CT_LIGHT) {
		return put_fix(b, o->ctype.light_info.intensity);
	} else if (o->control_type == CT_POWERUP) {
		return put_i32(b, o->ctype.powerup_info.count);
	} else if (o->control_type == CT_CNTRLCEN) {
		for (i = 0; i != MAX_CONTROLCEN_GUNS; ++i)
			if (!put_vec(b, &o->ctype.reactor_info.gun_pos[i]) ||
				!put_vec(b, &o->ctype.reactor_info.gun_dir[i])) return 0;
		return 1;
	}
	return 1;
}

static int put_object_render(nd2_state_buffer *b, const object *o)
{
	int i;
	if (o->render_type == RT_POLYOBJ) {
		const polyobj_info *p = &o->rtype.pobj_info;
		if (!put_i32(b, p->model_num) || !put_i32(b, p->subobj_flags) ||
			!put_i32(b, p->tmap_override) || !put_i32(b, p->alt_textures)) return 0;
		for (i = 0; i != MAX_SUBMODELS; ++i)
			if (!put_i16(b, p->anim_angles[i].p) || !put_i16(b, p->anim_angles[i].b) ||
				!put_i16(b, p->anim_angles[i].h)) return 0;
	} else if (object_has_render_payload(o)) {
		if (!put_i32(b, o->rtype.vclip_info.vclip_num) ||
			!put_fix(b, o->rtype.vclip_info.frametime) ||
			!put_u8(b, (uint8_t)o->rtype.vclip_info.framenum)) return 0;
	}
	return 1;
}

static int put_object(nd2_state_buffer *b, const object *o, const object *previous)
{
	uint32_t mask = 0;
	if (!previous || o->signature != previous->signature) mask |= ND2_OBJECT_FIELD_SIGNATURE;
	if (!previous || o->type != previous->type) mask |= ND2_OBJECT_FIELD_TYPE;
	if (!previous || o->id != previous->id) mask |= ND2_OBJECT_FIELD_ID;
	//if (!previous || o->next != previous->next) mask |= ND2_OBJECT_FIELD_NEXT; // filled on playback
	//if (!previous || o->prev != previous->prev) mask |= ND2_OBJECT_FIELD_PREV; // filled on playback
	if (!previous || o->control_type != previous->control_type) mask |= ND2_OBJECT_FIELD_CONTROL_TYPE;
	if (!previous || o->movement_type != previous->movement_type) mask |= ND2_OBJECT_FIELD_MOVEMENT_TYPE;
	if (!previous || o->render_type != previous->render_type) mask |= ND2_OBJECT_FIELD_RENDER_TYPE;
	if (!previous || o->flags != previous->flags) mask |= ND2_OBJECT_FIELD_FLAGS;
	if (!previous || o->segnum != previous->segnum) mask |= ND2_OBJECT_FIELD_SEGNUM;
	if (!previous || o->attached_obj != previous->attached_obj) mask |= ND2_OBJECT_FIELD_ATTACHED_OBJ;
	if (!previous || memcmp(&o->pos, &previous->pos, sizeof(o->pos)) != 0) mask |= ND2_OBJECT_FIELD_POS;
	if (!previous || memcmp(&o->orient, &previous->orient, sizeof(o->orient)) != 0) mask |= ND2_OBJECT_FIELD_ORIENT;
	if (!previous || o->size != previous->size) mask |= ND2_OBJECT_FIELD_SIZE;
	if (!previous || o->shields != previous->shields) mask |= ND2_OBJECT_FIELD_SHIELDS;
	//if (!previous || memcmp(&o->last_pos, &previous->last_pos, sizeof(o->last_pos)) != 0) mask |= ND2_OBJECT_FIELD_LAST_POS; // never read
	if (!previous || o->contains_type != previous->contains_type) mask |= ND2_OBJECT_FIELD_CONTAINS_TYPE;
	if (!previous || o->contains_id != previous->contains_id) mask |= ND2_OBJECT_FIELD_CONTAINS_ID;
	if (!previous || o->contains_count != previous->contains_count) mask |= ND2_OBJECT_FIELD_CONTAINS_COUNT;
	if (!previous || o->matcen_creator != previous->matcen_creator) mask |= ND2_OBJECT_FIELD_MATCEN_CREATOR;
	if (!previous || o->lifeleft != previous->lifeleft) mask |= ND2_OBJECT_FIELD_LIFELEFT;
	if (object_movement_changed(o, previous)) mask |= ND2_OBJECT_FIELD_MOVEMENT;
	if (object_control_changed(o, previous)) mask |= ND2_OBJECT_FIELD_CONTROL;
	if (object_render_changed(o, previous)) mask |= ND2_OBJECT_FIELD_RENDER;
	if (previous && !mask)
		return 0;
	if (!put_u32(b, mask)) return 0;
	if ((mask & ND2_OBJECT_FIELD_SIGNATURE) && !put_i32(b, o->signature)) return 0;
	if ((mask & ND2_OBJECT_FIELD_TYPE) && !put_u8(b, o->type)) return 0;
	if ((mask & ND2_OBJECT_FIELD_ID) && !put_u8(b, o->id)) return 0;
	if ((mask & ND2_OBJECT_FIELD_NEXT) && !put_i16(b, o->next)) return 0;
	if ((mask & ND2_OBJECT_FIELD_PREV) && !put_i16(b, o->prev)) return 0;
	if ((mask & ND2_OBJECT_FIELD_CONTROL_TYPE) && !put_u8(b, o->control_type)) return 0;
	if ((mask & ND2_OBJECT_FIELD_MOVEMENT_TYPE) && !put_u8(b, o->movement_type)) return 0;
	if ((mask & ND2_OBJECT_FIELD_RENDER_TYPE) && !put_u8(b, o->render_type)) return 0;
	if ((mask & ND2_OBJECT_FIELD_FLAGS) && !put_u8(b, o->flags)) return 0;
	if ((mask & ND2_OBJECT_FIELD_SEGNUM) && !put_i16(b, o->segnum)) return 0;
	if ((mask & ND2_OBJECT_FIELD_ATTACHED_OBJ) && !put_i16(b, o->attached_obj)) return 0;
	if ((mask & ND2_OBJECT_FIELD_POS) && !put_vec(b, &o->pos)) return 0;
	if ((mask & ND2_OBJECT_FIELD_ORIENT) && !put_matrix(b, &o->orient)) return 0;
	if ((mask & ND2_OBJECT_FIELD_SIZE) && !put_fix(b, o->size)) return 0;
	if ((mask & ND2_OBJECT_FIELD_SHIELDS) && !put_fix(b, o->shields)) return 0;
	if ((mask & ND2_OBJECT_FIELD_LAST_POS) && !put_vec(b, &o->last_pos)) return 0;
	if ((mask & ND2_OBJECT_FIELD_CONTAINS_TYPE) && !put_u8(b, (uint8_t)o->contains_type)) return 0;
	if ((mask & ND2_OBJECT_FIELD_CONTAINS_ID) && !put_u8(b, (uint8_t)o->contains_id)) return 0;
	if ((mask & ND2_OBJECT_FIELD_CONTAINS_COUNT) && !put_u8(b, (uint8_t)o->contains_count)) return 0;
	if ((mask & ND2_OBJECT_FIELD_MATCEN_CREATOR) && !put_u8(b, (uint8_t)o->matcen_creator)) return 0;
	if ((mask & ND2_OBJECT_FIELD_LIFELEFT) && !put_fix(b, o->lifeleft)) return 0;
	if ((mask & ND2_OBJECT_FIELD_MOVEMENT) && !put_object_movement(b, o)) return 0;
	if ((mask & ND2_OBJECT_FIELD_CONTROL) && !put_object_control(b, o)) return 0;
	if ((mask & ND2_OBJECT_FIELD_RENDER) && !put_object_render(b, o)) return 0;
	return 1;
}

static int put_player(nd2_state_buffer *b, const player *p, const player *previous)
{
	uint64_t mask = 0;
	if (!previous || memcmp(p->callsign, previous->callsign, sizeof(p->callsign)) != 0) mask |= ND2_PLAYER_FIELD_CALLSIGN;
	if (!previous || memcmp(p->net_address, previous->net_address, sizeof(p->net_address)) != 0) mask |= ND2_PLAYER_FIELD_NET_ADDRESS;
	if (!previous || p->connected != previous->connected) mask |= ND2_PLAYER_FIELD_CONNECTED;
	if (!previous || p->objnum != previous->objnum) mask |= ND2_PLAYER_FIELD_OBJNUM;
	if (!previous || p->n_packets_got != previous->n_packets_got) mask |= ND2_PLAYER_FIELD_PACKETS_GOT;
	if (!previous || p->n_packets_sent != previous->n_packets_sent) mask |= ND2_PLAYER_FIELD_PACKETS_SENT;
	if (!previous || p->flags != previous->flags) mask |= ND2_PLAYER_FIELD_FLAGS;
	if (!previous || p->energy != previous->energy) mask |= ND2_PLAYER_FIELD_ENERGY;
	if (!previous || p->shields != previous->shields) mask |= ND2_PLAYER_FIELD_SHIELDS;
	if (!previous || p->shields_delta != previous->shields_delta) mask |= ND2_PLAYER_FIELD_SHIELDS_DELTA;
	if (!previous || p->shields_time != previous->shields_time) mask |= ND2_PLAYER_FIELD_SHIELDS_TIME;
	if (!previous || p->shields_time_hours != previous->shields_time_hours) mask |= ND2_PLAYER_FIELD_SHIELDS_TIME_HOURS;
	if (!previous || p->shields_certain != previous->shields_certain) mask |= ND2_PLAYER_FIELD_SHIELDS_CERTAIN;
	if (!previous || p->lives != previous->lives) mask |= ND2_PLAYER_FIELD_LIVES;
	if (!previous || p->level != previous->level) mask |= ND2_PLAYER_FIELD_LEVEL;
	if (!previous || p->laser_level != previous->laser_level) mask |= ND2_PLAYER_FIELD_LASER_LEVEL;
	if (!previous || p->starting_level != previous->starting_level) mask |= ND2_PLAYER_FIELD_STARTING_LEVEL;
	if (!previous || p->killer_objnum != previous->killer_objnum) mask |= ND2_PLAYER_FIELD_KILLER_OBJNUM;
	if (!previous || p->primary_weapon_flags != previous->primary_weapon_flags) mask |= ND2_PLAYER_FIELD_PRIMARY_WEAPON_FLAGS;
	if (!previous || p->secondary_weapon_flags != previous->secondary_weapon_flags) mask |= ND2_PLAYER_FIELD_SECONDARY_WEAPON_FLAGS;
	if (!previous || memcmp(p->primary_ammo, previous->primary_ammo, sizeof(p->primary_ammo)) != 0) mask |= ND2_PLAYER_FIELD_PRIMARY_AMMO;
	if (!previous || memcmp(p->secondary_ammo, previous->secondary_ammo, sizeof(p->secondary_ammo)) != 0) mask |= ND2_PLAYER_FIELD_SECONDARY_AMMO;
	if (!previous || p->primary_weapon != previous->primary_weapon) mask |= ND2_PLAYER_FIELD_PRIMARY_WEAPON;
	if (!previous || p->secondary_weapon != previous->secondary_weapon) mask |= ND2_PLAYER_FIELD_SECONDARY_WEAPON;
	if (!previous || p->last_score != previous->last_score) mask |= ND2_PLAYER_FIELD_LAST_SCORE;
	if (!previous || p->score != previous->score) mask |= ND2_PLAYER_FIELD_SCORE;
	if (!previous || p->cloak_time != previous->cloak_time) mask |= ND2_PLAYER_FIELD_CLOAK_TIME;
	if (!previous || p->invulnerable_time != previous->invulnerable_time) mask |= ND2_PLAYER_FIELD_INVULNERABLE_TIME;
	if (!previous || p->KillGoalCount != previous->KillGoalCount) mask |= ND2_PLAYER_FIELD_KILL_GOAL_COUNT;
	if (!previous || p->net_killed_total != previous->net_killed_total) mask |= ND2_PLAYER_FIELD_NET_KILLED_TOTAL;
	if (!previous || p->net_kills_total != previous->net_kills_total) mask |= ND2_PLAYER_FIELD_NET_KILLS_TOTAL;
	if (!previous || p->num_kills_level != previous->num_kills_level) mask |= ND2_PLAYER_FIELD_NUM_KILLS_LEVEL;
	if (!previous || p->num_kills_total != previous->num_kills_total) mask |= ND2_PLAYER_FIELD_NUM_KILLS_TOTAL;
	if (!previous || p->num_robots_level != previous->num_robots_level) mask |= ND2_PLAYER_FIELD_NUM_ROBOTS_LEVEL;
	if (!previous || p->num_robots_total != previous->num_robots_total) mask |= ND2_PLAYER_FIELD_NUM_ROBOTS_TOTAL;
	if (!previous || p->hostages_rescued_total != previous->hostages_rescued_total) mask |= ND2_PLAYER_FIELD_HOSTAGES_RESCUED_TOTAL;
	if (!previous || p->hostages_total != previous->hostages_total) mask |= ND2_PLAYER_FIELD_HOSTAGES_TOTAL;
	if (!previous || p->hostages_on_board != previous->hostages_on_board) mask |= ND2_PLAYER_FIELD_HOSTAGES_ON_BOARD;
	if (!previous || p->hostages_level != previous->hostages_level) mask |= ND2_PLAYER_FIELD_HOSTAGES_LEVEL;
	if (!previous || p->homing_object_dist != previous->homing_object_dist) mask |= ND2_PLAYER_FIELD_HOMING_OBJECT_DIST;
	if (!previous || p->hours_level != previous->hours_level) mask |= ND2_PLAYER_FIELD_HOURS_LEVEL;
	if (!previous || p->hours_total != previous->hours_total) mask |= ND2_PLAYER_FIELD_HOURS_TOTAL;
	if (previous && !mask)
		return 0;
	if (!put_u64(b, mask)) return 0;
	if ((mask & ND2_PLAYER_FIELD_CALLSIGN) && !put_bytes(b, p->callsign, sizeof(p->callsign))) return 0;
	if ((mask & ND2_PLAYER_FIELD_NET_ADDRESS) && !put_bytes(b, p->net_address, sizeof(p->net_address))) return 0;
	if ((mask & ND2_PLAYER_FIELD_CONNECTED) && !put_u8(b, (uint8_t)p->connected)) return 0;
	if ((mask & ND2_PLAYER_FIELD_OBJNUM) && !put_i32(b, p->objnum)) return 0;
	if ((mask & ND2_PLAYER_FIELD_PACKETS_GOT) && !put_i32(b, p->n_packets_got)) return 0;
	if ((mask & ND2_PLAYER_FIELD_PACKETS_SENT) && !put_i32(b, p->n_packets_sent)) return 0;
	if ((mask & ND2_PLAYER_FIELD_FLAGS) && !put_u32(b, p->flags)) return 0;
	if ((mask & ND2_PLAYER_FIELD_ENERGY) && !put_fix(b, p->energy)) return 0;
	if ((mask & ND2_PLAYER_FIELD_SHIELDS) && !put_fix(b, p->shields)) return 0;
	if ((mask & ND2_PLAYER_FIELD_SHIELDS_DELTA) && !put_fix(b, p->shields_delta)) return 0;
	if ((mask & ND2_PLAYER_FIELD_SHIELDS_TIME) && !put_fix(b, p->shields_time)) return 0;
	if ((mask & ND2_PLAYER_FIELD_SHIELDS_TIME_HOURS) && !put_u8(b, (uint8_t)p->shields_time_hours)) return 0;
	if ((mask & ND2_PLAYER_FIELD_SHIELDS_CERTAIN) && !put_u8(b, p->shields_certain)) return 0;
	if ((mask & ND2_PLAYER_FIELD_LIVES) && !put_u8(b, p->lives)) return 0;
	if ((mask & ND2_PLAYER_FIELD_LEVEL) && !put_u8(b, (uint8_t)p->level)) return 0;
	if ((mask & ND2_PLAYER_FIELD_LASER_LEVEL) && !put_u8(b, p->laser_level)) return 0;
	if ((mask & ND2_PLAYER_FIELD_STARTING_LEVEL) && !put_u8(b, (uint8_t)p->starting_level)) return 0;
	if ((mask & ND2_PLAYER_FIELD_KILLER_OBJNUM) && !put_i16(b, p->killer_objnum)) return 0;
	if ((mask & ND2_PLAYER_FIELD_PRIMARY_WEAPON_FLAGS) && !put_u8(b, p->primary_weapon_flags)) return 0;
	if ((mask & ND2_PLAYER_FIELD_SECONDARY_WEAPON_FLAGS) && !put_u8(b, p->secondary_weapon_flags)) return 0;
	if ((mask & ND2_PLAYER_FIELD_PRIMARY_AMMO) && !put_bytes(b, p->primary_ammo, sizeof(p->primary_ammo))) return 0;
	if ((mask & ND2_PLAYER_FIELD_SECONDARY_AMMO) && !put_bytes(b, p->secondary_ammo, sizeof(p->secondary_ammo))) return 0;
	if ((mask & ND2_PLAYER_FIELD_PRIMARY_WEAPON) && !put_u8(b, (uint8_t)p->primary_weapon)) return 0;
	if ((mask & ND2_PLAYER_FIELD_SECONDARY_WEAPON) && !put_u8(b, (uint8_t)p->secondary_weapon)) return 0;
	if ((mask & ND2_PLAYER_FIELD_LAST_SCORE) && !put_i32(b, p->last_score)) return 0;
	if ((mask & ND2_PLAYER_FIELD_SCORE) && !put_i32(b, p->score)) return 0;
	if ((mask & ND2_PLAYER_FIELD_CLOAK_TIME) && !put_fix64(b, p->cloak_time)) return 0;
	if ((mask & ND2_PLAYER_FIELD_INVULNERABLE_TIME) && !put_fix64(b, p->invulnerable_time)) return 0;
	if ((mask & ND2_PLAYER_FIELD_KILL_GOAL_COUNT) && !put_i16(b, p->KillGoalCount)) return 0;
	if ((mask & ND2_PLAYER_FIELD_NET_KILLED_TOTAL) && !put_i16(b, p->net_killed_total)) return 0;
	if ((mask & ND2_PLAYER_FIELD_NET_KILLS_TOTAL) && !put_i16(b, p->net_kills_total)) return 0;
	if ((mask & ND2_PLAYER_FIELD_NUM_KILLS_LEVEL) && !put_i16(b, p->num_kills_level)) return 0;
	if ((mask & ND2_PLAYER_FIELD_NUM_KILLS_TOTAL) && !put_i16(b, p->num_kills_total)) return 0;
	if ((mask & ND2_PLAYER_FIELD_NUM_ROBOTS_LEVEL) && !put_i16(b, p->num_robots_level)) return 0;
	if ((mask & ND2_PLAYER_FIELD_NUM_ROBOTS_TOTAL) && !put_i16(b, p->num_robots_total)) return 0;
	if ((mask & ND2_PLAYER_FIELD_HOSTAGES_RESCUED_TOTAL) && !put_u16(b, p->hostages_rescued_total)) return 0;
	if ((mask & ND2_PLAYER_FIELD_HOSTAGES_TOTAL) && !put_u16(b, p->hostages_total)) return 0;
	if ((mask & ND2_PLAYER_FIELD_HOSTAGES_ON_BOARD) && !put_u8(b, p->hostages_on_board)) return 0;
	if ((mask & ND2_PLAYER_FIELD_HOSTAGES_LEVEL) && !put_u8(b, p->hostages_level)) return 0;
	if ((mask & ND2_PLAYER_FIELD_HOMING_OBJECT_DIST) && !put_fix(b, p->homing_object_dist)) return 0;
	if ((mask & ND2_PLAYER_FIELD_HOURS_LEVEL) && !put_u8(b, (uint8_t)p->hours_level)) return 0;
	if ((mask & ND2_PLAYER_FIELD_HOURS_TOTAL) && !put_u8(b, (uint8_t)p->hours_total)) return 0;
	return 1;
}

enum nd2_ai_local_field {
	ND2_AI_LOCAL_FIELD_PLAYER_AWARENESS_TYPE = UINT64_C(1) << 0,
	ND2_AI_LOCAL_FIELD_RETRY_COUNT = UINT64_C(1) << 1,
	ND2_AI_LOCAL_FIELD_CONSECUTIVE_RETRIES = UINT64_C(1) << 2,
	ND2_AI_LOCAL_FIELD_MODE = UINT64_C(1) << 3,
	ND2_AI_LOCAL_FIELD_PREVIOUS_VISIBILITY = UINT64_C(1) << 4,
	ND2_AI_LOCAL_FIELD_RAPIDFIRE_COUNT = UINT64_C(1) << 5,
	ND2_AI_LOCAL_FIELD_GOAL_SEGMENT = UINT64_C(1) << 6,
	ND2_AI_LOCAL_FIELD_LAST_SEE_TIME = UINT64_C(1) << 7,
	ND2_AI_LOCAL_FIELD_LAST_ATTACK_TIME = UINT64_C(1) << 8,
	ND2_AI_LOCAL_FIELD_WAIT_TIME = UINT64_C(1) << 9,
	ND2_AI_LOCAL_FIELD_NEXT_FIRE = UINT64_C(1) << 10,
	ND2_AI_LOCAL_FIELD_PLAYER_AWARENESS_TIME = UINT64_C(1) << 11,
	ND2_AI_LOCAL_FIELD_TIME_PLAYER_SEEN = UINT64_C(1) << 12,
	ND2_AI_LOCAL_FIELD_TIME_PLAYER_SOUND_ATTACKED = UINT64_C(1) << 13,
	ND2_AI_LOCAL_FIELD_NEXT_MISC_SOUND_TIME = UINT64_C(1) << 14,
	ND2_AI_LOCAL_FIELD_TIME_SINCE_PROCESSED = UINT64_C(1) << 15,
	ND2_AI_LOCAL_FIELD_GOAL_ANGLES_0 = UINT64_C(1) << 16,
	ND2_AI_LOCAL_FIELD_GOAL_ANGLES_1 = UINT64_C(1) << 17,
	ND2_AI_LOCAL_FIELD_GOAL_ANGLES_2 = UINT64_C(1) << 18,
	ND2_AI_LOCAL_FIELD_GOAL_ANGLES_3 = UINT64_C(1) << 19,
	ND2_AI_LOCAL_FIELD_GOAL_ANGLES_4 = UINT64_C(1) << 20,
	ND2_AI_LOCAL_FIELD_GOAL_ANGLES_5 = UINT64_C(1) << 21,
	ND2_AI_LOCAL_FIELD_GOAL_ANGLES_6 = UINT64_C(1) << 22,
	ND2_AI_LOCAL_FIELD_GOAL_ANGLES_7 = UINT64_C(1) << 23,
	ND2_AI_LOCAL_FIELD_GOAL_ANGLES_8 = UINT64_C(1) << 24,
	ND2_AI_LOCAL_FIELD_GOAL_ANGLES_9 = UINT64_C(1) << 25,
	ND2_AI_LOCAL_FIELD_DELTA_ANGLES_0 = UINT64_C(1) << 26,
	ND2_AI_LOCAL_FIELD_DELTA_ANGLES_1 = UINT64_C(1) << 27,
	ND2_AI_LOCAL_FIELD_DELTA_ANGLES_2 = UINT64_C(1) << 28,
	ND2_AI_LOCAL_FIELD_DELTA_ANGLES_3 = UINT64_C(1) << 29,
	ND2_AI_LOCAL_FIELD_DELTA_ANGLES_4 = UINT64_C(1) << 30,
	ND2_AI_LOCAL_FIELD_DELTA_ANGLES_5 = UINT64_C(1) << 31,
	ND2_AI_LOCAL_FIELD_DELTA_ANGLES_6 = UINT64_C(1) << 32,
	ND2_AI_LOCAL_FIELD_DELTA_ANGLES_7 = UINT64_C(1) << 33,
	ND2_AI_LOCAL_FIELD_DELTA_ANGLES_8 = UINT64_C(1) << 34,
	ND2_AI_LOCAL_FIELD_DELTA_ANGLES_9 = UINT64_C(1) << 35,
	ND2_AI_LOCAL_FIELD_GOAL_STATE_0 = UINT64_C(1) << 36,
	ND2_AI_LOCAL_FIELD_GOAL_STATE_1 = UINT64_C(1) << 37,
	ND2_AI_LOCAL_FIELD_GOAL_STATE_2 = UINT64_C(1) << 38,
	ND2_AI_LOCAL_FIELD_GOAL_STATE_3 = UINT64_C(1) << 39,
	ND2_AI_LOCAL_FIELD_GOAL_STATE_4 = UINT64_C(1) << 40,
	ND2_AI_LOCAL_FIELD_GOAL_STATE_5 = UINT64_C(1) << 41,
	ND2_AI_LOCAL_FIELD_GOAL_STATE_6 = UINT64_C(1) << 42,
	ND2_AI_LOCAL_FIELD_GOAL_STATE_7 = UINT64_C(1) << 43,
	ND2_AI_LOCAL_FIELD_GOAL_STATE_8 = UINT64_C(1) << 44,
	ND2_AI_LOCAL_FIELD_GOAL_STATE_9 = UINT64_C(1) << 45,
	ND2_AI_LOCAL_FIELD_ACHIEVED_STATE_0 = UINT64_C(1) << 46,
	ND2_AI_LOCAL_FIELD_ACHIEVED_STATE_1 = UINT64_C(1) << 47,
	ND2_AI_LOCAL_FIELD_ACHIEVED_STATE_2 = UINT64_C(1) << 48,
	ND2_AI_LOCAL_FIELD_ACHIEVED_STATE_3 = UINT64_C(1) << 49,
	ND2_AI_LOCAL_FIELD_ACHIEVED_STATE_4 = UINT64_C(1) << 50,
	ND2_AI_LOCAL_FIELD_ACHIEVED_STATE_5 = UINT64_C(1) << 51,
	ND2_AI_LOCAL_FIELD_ACHIEVED_STATE_6 = UINT64_C(1) << 52,
	ND2_AI_LOCAL_FIELD_ACHIEVED_STATE_7 = UINT64_C(1) << 53,
	ND2_AI_LOCAL_FIELD_ACHIEVED_STATE_8 = UINT64_C(1) << 54,
	ND2_AI_LOCAL_FIELD_ACHIEVED_STATE_9 = UINT64_C(1) << 55
};

static int put_ai_local(nd2_state_buffer *b, const ai_local *a, const ai_local *previous)
{
	int slot;
	int i;
	uint8_t active;
	uint64_t mask = 0;
	if (!a) return 0;
	slot = (int)(a - Ai_local_info);
	if (slot < 0 || slot >= MAX_OBJECTS) return 0;
	active = Objects[slot].type == OBJ_ROBOT;
	if (!put_u8(b, active)) return 0;
	if (!active) return 1;
	if (!previous || a->player_awareness_type != previous->player_awareness_type) mask |= ND2_AI_LOCAL_FIELD_PLAYER_AWARENESS_TYPE;
	if (!previous || a->retry_count != previous->retry_count) mask |= ND2_AI_LOCAL_FIELD_RETRY_COUNT;
	if (!previous || a->consecutive_retries != previous->consecutive_retries) mask |= ND2_AI_LOCAL_FIELD_CONSECUTIVE_RETRIES;
	if (!previous || a->mode != previous->mode) mask |= ND2_AI_LOCAL_FIELD_MODE;
	if (!previous || a->previous_visibility != previous->previous_visibility) mask |= ND2_AI_LOCAL_FIELD_PREVIOUS_VISIBILITY;
	if (!previous || a->rapidfire_count != previous->rapidfire_count) mask |= ND2_AI_LOCAL_FIELD_RAPIDFIRE_COUNT;
	if (!previous || a->goal_segment != previous->goal_segment) mask |= ND2_AI_LOCAL_FIELD_GOAL_SEGMENT;
	if (!previous || a->last_see_time != previous->last_see_time) mask |= ND2_AI_LOCAL_FIELD_LAST_SEE_TIME;
	if (!previous || a->last_attack_time != previous->last_attack_time) mask |= ND2_AI_LOCAL_FIELD_LAST_ATTACK_TIME;
	if (!previous || a->wait_time != previous->wait_time) mask |= ND2_AI_LOCAL_FIELD_WAIT_TIME;
	//if (!previous || a->next_fire != previous->next_fire) mask |= ND2_AI_LOCAL_FIELD_NEXT_FIRE; // changes often, not visible
	//if (!previous || a->player_awareness_time != previous->player_awareness_time) mask |= ND2_AI_LOCAL_FIELD_PLAYER_AWARENESS_TIME; // changes often, not visible
	if (!previous || a->time_player_seen != previous->time_player_seen) mask |= ND2_AI_LOCAL_FIELD_TIME_PLAYER_SEEN;
	if (!previous || a->time_player_sound_attacked != previous->time_player_sound_attacked) mask |= ND2_AI_LOCAL_FIELD_TIME_PLAYER_SOUND_ATTACKED;
	if (!previous || a->next_misc_sound_time != previous->next_misc_sound_time) mask |= ND2_AI_LOCAL_FIELD_NEXT_MISC_SOUND_TIME;
	//if (!previous || a->time_since_processed != previous->time_since_processed) mask |= ND2_AI_LOCAL_FIELD_TIME_SINCE_PROCESSED; // changes often, not visible
	for (i = 0; i != MAX_SUBMODELS; ++i) {
		if (!previous || a->goal_angles[i].p != previous->goal_angles[i].p || a->goal_angles[i].b != previous->goal_angles[i].b || a->goal_angles[i].h != previous->goal_angles[i].h)
			mask |= UINT64_C(1) << (16 + i);
		if (!previous || a->delta_angles[i].p != previous->delta_angles[i].p || a->delta_angles[i].b != previous->delta_angles[i].b || a->delta_angles[i].h != previous->delta_angles[i].h)
			mask |= UINT64_C(1) << (26 + i);
		if (!previous || a->goal_state[i] != previous->goal_state[i])
			mask |= UINT64_C(1) << (36 + i);
		if (!previous || a->achieved_state[i] != previous->achieved_state[i])
			mask |= UINT64_C(1) << (46 + i);
	}
	if (previous && !mask) return 0;
	if (!put_u64(b, mask)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_PLAYER_AWARENESS_TYPE) && !put_u8(b, (uint8_t)a->player_awareness_type)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_RETRY_COUNT) && !put_u8(b, (uint8_t)a->retry_count)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_CONSECUTIVE_RETRIES) && !put_u8(b, (uint8_t)a->consecutive_retries)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_MODE) && !put_u8(b, (uint8_t)a->mode)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_PREVIOUS_VISIBILITY) && !put_u8(b, (uint8_t)a->previous_visibility)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_RAPIDFIRE_COUNT) && !put_u8(b, (uint8_t)a->rapidfire_count)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_GOAL_SEGMENT) && !put_i16(b, a->goal_segment)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_LAST_SEE_TIME) && !put_fix(b, a->last_see_time)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_LAST_ATTACK_TIME) && !put_fix(b, a->last_attack_time)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_WAIT_TIME) && !put_fix(b, a->wait_time)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_NEXT_FIRE) && !put_fix(b, a->next_fire)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_PLAYER_AWARENESS_TIME) && !put_fix(b, a->player_awareness_time)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_TIME_PLAYER_SEEN) && !put_fix64(b, a->time_player_seen)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_TIME_PLAYER_SOUND_ATTACKED) && !put_fix64(b, a->time_player_sound_attacked)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_NEXT_MISC_SOUND_TIME) && !put_fix64(b, a->next_misc_sound_time)) return 0;
	if ((mask & ND2_AI_LOCAL_FIELD_TIME_SINCE_PROCESSED) && !put_fix(b, a->time_since_processed)) return 0;
	for (i = 0; i != MAX_SUBMODELS; ++i) {
		if (mask & (UINT64_C(1) << (16 + i))) {
			if (!put_angvec(b, &a->goal_angles[i])) return 0;
		}
		if (mask & (UINT64_C(1) << (26 + i))) {
			if (!put_angvec(b, &a->delta_angles[i])) return 0;
		}
		if (mask & (UINT64_C(1) << (36 + i))) {
			if (!put_u8(b, (uint8_t)a->goal_state[i])) return 0;
		}
		if (mask & (UINT64_C(1) << (46 + i))) {
			if (!put_u8(b, (uint8_t)a->achieved_state[i])) return 0;
		}
	}
	return 1;
}

static int object_slot(const object *o)
{
	uintptr_t address;
	uintptr_t first;
	uintptr_t end;
	if (!o) return -1;
	address = (uintptr_t)o;
	first = (uintptr_t)&Objects[0];
	end = (uintptr_t)&Objects[MAX_OBJECTS];
	if (address < first || address >= end || (address - first) % sizeof(Objects[0])) return -2;
	return (int)((address - first) / sizeof(Objects[0]));
}

static int put_morph(nd2_state_buffer *b, const morph_data *m)
{
	int i, slot = object_slot(m->obj);
	uint8_t active = m->obj != NULL;
	if (!put_u8(b, active)) return 0;
	if (!active) return 1;
	if (slot < 0 || !put_i32(b, slot)) return 0;
	for (i = 0; i != MAX_VECS; ++i)
		if (!put_vec(b, &m->morph_vecs[i]) || !put_vec(b, &m->morph_deltas[i]) ||
			!put_fix(b, m->morph_times[i])) return 0;
	for (i = 0; i != MAX_SUBMODELS; ++i)
		if (!put_i32(b, m->submodel_active[i]) || !put_i32(b, m->n_morphing_points[i]) ||
			!put_i32(b, m->submodel_startpoints[i])) return 0;
	if (!put_i32(b, m->n_submodels_active) || !put_u8(b, m->morph_save_control_type) ||
		!put_u8(b, m->morph_save_movement_type)) return 0;
	{
		const physics_info *p = &m->morph_save_phys_info;
		if (!put_vec(b, &p->velocity) || !put_vec(b, &p->thrust) || put_fix(b, p->mass) == 0 ||
			!put_fix(b, p->drag) || !put_fix(b, p->brakes) || !put_vec(b, &p->rotvel) ||
			!put_vec(b, &p->rotthrust) || !put_i16(b, p->turnroll) || !put_u16(b, p->flags)) return 0;
	}
	return put_i32(b, m->Morph_sig);
}

static int put_object_ref(nd2_state_buffer *b, const object *o)
{
	int slot = object_slot(o);
	return slot >= -1 && put_i32(b, slot);
}

static int put_camera(nd2_state_buffer *b)
{
	return put_object_ref(b, ConsoleObject) && put_object_ref(b, Viewer) &&
		put_object_ref(b, Dead_player_camera) && put_object_ref(b, Viewer_save) &&
		put_object_ref(b, slew_obj) && put_object_ref(b, endlevel_camera) &&
		put_fix(b, Render_zoom) &&
		put_i32(b, Player_is_dead) && put_i32(b, Player_exploded) &&
		put_i32(b, Player_flags_save) && put_i32(b, Death_sequence_aborted) &&
		put_i32(b, Player_eggs_dropped) && put_fix(b, Camera_to_player_dist_goal) &&
		put_u8(b, Control_type_save) && put_u8(b, Render_type_save) &&
		put_angvec(b, &camera_desired_angles) && put_angvec(b, &camera_cur_angles);
}

void nd2_state_buffer_init(nd2_state_buffer *b) { memset(b, 0, sizeof(*b)); }
void nd2_state_buffer_free(nd2_state_buffer *b) { free(b->data); memset(b, 0, sizeof(*b)); }

int nd2_state_encode_current(nd2_state_buffer *b, uint64_t tick)
{
	int i;
	size_t section;
	static const unsigned char magic[4] = { 'N', 'D', '2', 'S' };
	if (!b) return 0;
	b->size = 0;
	if (!put_bytes(b, magic, sizeof(magic)) || !put_u16(b, ND2_STATE_VERSION) ||
		!put_u32(b, 0) || !put_u64(b, tick) || !put_fix64(b, GameTime64) ||
		!put_fix(b, FrameTime) || !put_u64(b, (uint64_t)Next_laser_fire_time) ||
		!put_u64(b, (uint64_t)Next_missile_fire_time) ||
		!put_i32(b, Difficulty_level) || !put_i32(b, Player_num) ||
		!put_i32(b, N_players)) return 0;
	for (i = 0; i != MAX_OBJECTS; ++i) if (!put_u8(b, Objects[i].type != OBJ_NONE) ||
			(Objects[i].type != OBJ_NONE && !put_object(b, &Objects[i], NULL))) return 0;
	for (i = 0; i != MAX_PLAYERS; ++i) if (!put_player(b, &Players[i], NULL)) return 0;
	if (!begin_section(b, ND2_SECTION_WALLS, &section) || !put_i32(b, Num_walls) ||
		!put_i32(b, Num_open_doors)) return 0;
	for (i = 0; i != MAX_WALLS; ++i) if (!put_wall(b, &Walls[i])) return 0;
	for (i = 0; i != MAX_DOORS; ++i) if (!put_active_door(b, &ActiveDoors[i])) return 0;
	if (!end_section(b, section)) return 0;
	if (!begin_section(b, ND2_SECTION_TRIGGERS, &section) || !put_i32(b, Num_triggers)) return 0;
	for (i = 0; i != MAX_TRIGGERS; ++i) if (!put_trigger(b, &Triggers[i])) return 0;
	if (!end_section(b, section)) return 0;
	if (!begin_section(b, ND2_SECTION_MATCENS, &section) || !put_i32(b, Num_robot_centers) ||
		!put_i32(b, Num_fuelcenters)) return 0;
	for (i = 0; i != MAX_ROBOT_CENTERS; ++i) if (!put_matcen(b, &RobotCenters[i])) return 0;
	for (i = 0; i != MAX_NUM_FUELCENS; ++i) if (!put_fuelcen(b, &Station[i])) return 0;
	if (!end_section(b, section)) return 0;
	if (!begin_section(b, ND2_SECTION_AI, &section) || !put_vec(b, &Believed_player_pos) ||
		!put_fix64(b, Boss_cloak_start_time) || !put_fix64(b, Boss_cloak_end_time) ||
		!put_i32(b, Boss_hit_this_frame) || !put_i32(b, Num_boss_teleport_segs) ||
		!put_fix64(b, Last_teleport_time) || !put_fix(b, Boss_cloak_duration) ||
		!put_i32(b, Boss_dying) || !put_i32(b, Boss_been_hit)) return 0;
	for (i = 0; i != MAX_BOSS_TELEPORT_SEGS; ++i) if (!put_i16(b, Boss_teleport_segs[i])) return 0;
	for (i = 0; i != MAX_OBJECTS; ++i) if (!put_ai_local(b, &Ai_local_info[i], NULL)) return 0;
	if (!end_section(b, section)) return 0;
	if (!begin_section(b, ND2_SECTION_CONTROL_CENTER, &section) ||
		!put_i32(b, Control_center_been_hit) || !put_i32(b, Control_center_player_been_seen) ||
		!put_i32(b, Control_center_next_fire_time) || !put_i32(b, Control_center_present) ||
		!put_i32(b, Dead_controlcen_object_num) || !put_fix(b, Countdown_timer) ||
		!put_i32(b, Control_center_destroyed) || !put_i32(b, Countdown_seconds_left) ||
		!put_i32(b, Total_countdown_time) || !put_i16(b, ControlCenterTriggers.num_links)) return 0;
	for (i = 0; i != MAX_CONTROLCEN_LINKS; ++i)
		if (!put_i16(b, ControlCenterTriggers.seg[i]) || !put_i16(b, ControlCenterTriggers.side[i])) return 0;
	if (!end_section(b, section)) return 0;
	if (!begin_section(b, ND2_SECTION_MORPH, &section)) return 0;
	for (i = 0; i != MAX_MORPH_OBJECTS; ++i)
		if (!put_morph(b, &morph_objects[i])) return 0;
	if (!end_section(b, section)) return 0;
	if (!begin_section(b, ND2_SECTION_RNG, &section) ||
		!put_u16(b, 1) || !put_u16(b, 1) || !put_u32(b, d_rand_get_state())) return 0;
	if (!end_section(b, section)) return 0;
	if (!begin_section(b, ND2_SECTION_CAMERA, &section)) return 0;
	if (!put_camera(b)) return 0;
	if (!end_section(b, section)) return 0;
	if (!begin_section(b, ND2_SECTION_MUZZLE, &section) || !put_i32(b, Muzzle_queue_index)) return 0;
	for (i = 0; i != MUZZLE_QUEUE_MAX; ++i)
		if (!put_muzzle(b, &Muzzle_data[i])) return 0;
	if (!end_section(b, section)) return 0;
	/* Fill the self-describing blob length after all fields are known. */
	if (b->size > UINT32_MAX) return 0;
	b->data[6] = (unsigned char)b->size;
	b->data[7] = (unsigned char)(b->size >> 8);
	b->data[8] = (unsigned char)(b->size >> 16);
	b->data[9] = (unsigned char)(b->size >> 24);
	return 1;
}

uint64_t nd2_state_hash(const void *data, size_t size)
{
	const unsigned char *p = data;
	uint64_t h = UINT64_C(1469598103934665603);
	while (size--) { h ^= *p++; h *= UINT64_C(1099511628211); }
	return h;
}

static int get(nd2_state_reader *r, void *p, size_t n)
{
	if (n > r->size - r->offset) return 0;
	memcpy(p, r->data + r->offset, n);
	r->offset += n;
	return 1;
}
static int get_u8(nd2_state_reader *r, uint8_t *v) { return get(r, v, 1); }
static int get_u16(nd2_state_reader *r, uint16_t *v)
{
	unsigned char p[2];
	if (!get(r, p, 2)) return 0;
	*v = (uint16_t)p[0] | ((uint16_t)p[1] << 8);
	return 1;
}
static int get_u32(nd2_state_reader *r, uint32_t *v)
{
	unsigned char p[4];
	if (!get(r, p, 4)) return 0;
	*v = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
		((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
	return 1;
}
static int get_u64(nd2_state_reader *r, uint64_t *v)
{
	unsigned char p[8];
	int i;
	if (!get(r, p, 8)) return 0;
	*v = 0;
	for (i = 0; i != 8; ++i) *v |= (uint64_t)p[i] << (i * 8);
	return 1;
}
static int get_i16(nd2_state_reader *r, int16_t *v) { uint16_t x; if (!get_u16(r, &x)) return 0; *v = (int16_t)x; return 1; }
static int get_i32(nd2_state_reader *r, int32_t *v) { uint32_t x; if (!get_u32(r, &x)) return 0; *v = (int32_t)x; return 1; }
static int get_fix(nd2_state_reader *r, fix *v) { int32_t x; if (!get_i32(r, &x)) return 0; *v = (fix)x; return 1; }
static int get_fix64(nd2_state_reader *r, fix64 *v) { uint64_t x; if (!get_u64(r, &x)) return 0; *v = (fix64)x; return 1; }
static int get_vec(nd2_state_reader *r, vms_vector *v) { return get_fix(r, &v->x) && get_fix(r, &v->y) && get_fix(r, &v->z); }
static int get_matrix(nd2_state_reader *r, vms_matrix *m) { return get_vec(r, &m->rvec) && get_vec(r, &m->uvec) && get_vec(r, &m->fvec); }
static int get_angvec(nd2_state_reader *r, vms_angvec *a)
{
	return get_i16(r, &a->p) && get_i16(r, &a->b) && get_i16(r, &a->h);
}

static int get_wall(nd2_state_reader *r, wall *w)
{
	uint8_t u8;
	if (!get_i32(r, &w->segnum) || !get_i32(r, &w->sidenum) || !get_fix(r, &w->hps) ||
		!get_i32(r, &w->linked_wall) || !get_u8(r, &w->type) || !get_u8(r, &w->flags) ||
		!get_u8(r, &w->state) || !get_u8(r, &u8)) return 0;
	w->trigger = (sbyte)u8;
	if (!get_u8(r, &u8)) return 0; w->clip_num = (sbyte)u8;
	if (!get_u8(r, &w->keys) || !get_i16(r, &w->pad)) return 0;
	return 1;
}

static int get_active_door(nd2_state_reader *r, active_door *d)
{
	return get_i32(r, &d->n_parts) && get_i16(r, &d->front_wallnum[0]) &&
		get_i16(r, &d->front_wallnum[1]) && get_i16(r, &d->back_wallnum[0]) &&
		get_i16(r, &d->back_wallnum[1]) && get_fix(r, &d->time);
}

static int get_trigger(nd2_state_reader *r, trigger *t)
{
	uint8_t type, link;
	int i;
	if (!get_u8(r, &type) || !get_i16(r, &t->flags) || !get_fix(r, &t->value) ||
		!get_fix(r, &t->time) || !get_u8(r, &link)) return 0;
	t->type = (sbyte)type;
	if (!get_i16(r, &t->num_links)) return 0;
	t->link_num = (sbyte)link;
	for (i = 0; i != MAX_WALLS_PER_LINK; ++i)
		if (!get_i16(r, &t->seg[i]) || !get_i16(r, &t->side[i])) return 0;
	return 1;
}

static int get_matcen(nd2_state_reader *r, matcen_info *m)
{
	return get_i32(r, &m->robot_flags[0]) && get_fix(r, &m->hit_points) &&
		get_fix(r, &m->interval) && get_i16(r, &m->segnum) && get_i16(r, &m->fuelcen_num);
}

static int get_fuelcen(nd2_state_reader *r, FuelCenter *f)
{
	uint8_t u8;
	if (!get_i32(r, &f->Type) || !get_i32(r, &f->segnum) || !get_u8(r, &u8)) return 0;
	f->Flag = (sbyte)u8;
	if (!get_u8(r, &u8)) return 0; f->Enabled = (sbyte)u8;
	if (!get_u8(r, &u8)) return 0; f->Lives = (sbyte)u8;
	if (!get_u8(r, &u8)) return 0; f->dum1 = (sbyte)u8;
	return get_fix(r, &f->Capacity) && get_fix(r, &f->MaxCapacity) && get_fix(r, &f->Timer) &&
		get_fix(r, &f->Disable_time) && get_vec(r, &f->Center);
}

static int get_muzzle(nd2_state_reader *r, muzzle_info *m)
{
	return get_fix64(r, &m->create_time) && get_i16(r, &m->segnum) && get_vec(r, &m->pos);
}

static int get_object_movement(nd2_state_reader *r, object *o)
{
	int16_t i16;
	uint16_t u16;
	if (o->movement_type == MT_PHYSICS) {
		physics_info *p = &o->mtype.phys_info;
		return get_vec(r, &p->velocity) && get_vec(r, &p->thrust) && get_fix(r, &p->mass) &&
			get_fix(r, &p->drag) && get_fix(r, &p->brakes) && get_vec(r, &p->rotvel) &&
			get_vec(r, &p->rotthrust) && get_i16(r, &i16) && get_u16(r, &u16) &&
			((p->turnroll = (fixang)i16), (p->flags = u16), 1);
	}
	if (o->movement_type == MT_SPINNING)
		return get_vec(r, &o->mtype.spin_rate);
	return 0;
}

static int get_object_control(nd2_state_reader *r, object *o)
{
	uint8_t u8;
	uint64_t u64;
	int i;
	if (o->control_type == CT_WEAPON) {
		laser_info *l = &o->ctype.laser_info;
		if (!get_i16(r, &l->parent_type) || !get_i16(r, &l->parent_num) ||
			!get_i32(r, &l->parent_signature) || !get_u64(r, &u64)) return 0;
		l->creation_time = (fix64)u64;
		if (!get_i16(r, &l->last_hitobj) ||
			//!get(r, l->hitobj_list, MAX_OBJECTS) || // large and unnecesary
			!get_i16(r, &l->track_goal) || !get_fix(r, &l->multiplier) ||
			!get_i32(r, &l->creation_framecount)) return 0;
		return 1;
	} else if (o->control_type == CT_EXPLOSION) {
		explosion_info *e = &o->ctype.expl_info;
		return get_fix(r, &e->spawn_time) && get_fix(r, &e->delete_time) &&
			get_i16(r, &e->delete_objnum) && get_i16(r, &e->attach_parent) &&
			get_i16(r, &e->prev_attach) && get_i16(r, &e->next_attach);
	} else if (o->control_type == CT_AI) {
		ai_static *a = &o->ctype.ai_info;
		if (!get_u8(r, &a->behavior)) return 0;
		for (i = 0; i != MAX_AI_FLAGS; ++i) {
			if (!get_u8(r, &u8)) return 0;
			a->flags[i] = (sbyte)u8;
		}
		return get_i16(r, &a->hide_segment) && get_i16(r, &a->hide_index) &&
			get_i16(r, &a->path_length) && get_i16(r, &a->cur_path_index) &&
			get_i16(r, &a->follow_path_start_seg) && get_i16(r, &a->follow_path_end_seg) &&
			get_i32(r, &a->danger_laser_signature) && get_i16(r, &a->danger_laser_num);
	} else if (o->control_type == CT_LIGHT) {
		return get_fix(r, &o->ctype.light_info.intensity);
	} else if (o->control_type == CT_POWERUP) {
		return get_i32(r, &o->ctype.powerup_info.count);
	} else if (o->control_type == CT_CNTRLCEN) {
		for (i = 0; i != MAX_CONTROLCEN_GUNS; ++i)
			if (!get_vec(r, &o->ctype.reactor_info.gun_pos[i]) ||
				!get_vec(r, &o->ctype.reactor_info.gun_dir[i])) return 0;
		return 1;
	}
	return 0;
}

static int get_object_render(nd2_state_reader *r, object *o)
{
	uint8_t u8;
	int i;
	if (o->render_type == RT_POLYOBJ) {
		polyobj_info *p = &o->rtype.pobj_info;
		if (!get_i32(r, &p->model_num) || !get_i32(r, &p->subobj_flags) ||
			!get_i32(r, &p->tmap_override) || !get_i32(r, &p->alt_textures)) return 0;
		for (i = 0; i != MAX_SUBMODELS; ++i)
			if (!get_i16(r, &p->anim_angles[i].p) || !get_i16(r, &p->anim_angles[i].b) ||
				!get_i16(r, &p->anim_angles[i].h)) return 0;
		return 1;
	} else if (o->render_type == RT_FIREBALL || o->render_type == RT_HOSTAGE ||
		o->render_type == RT_POWERUP || o->render_type == RT_WEAPON_VCLIP) {
		if (!get_i32(r, &o->rtype.vclip_info.vclip_num) ||
			!get_fix(r, &o->rtype.vclip_info.frametime) ||
			!get_u8(r, &u8)) return 0;
		o->rtype.vclip_info.framenum = (sbyte)u8;
		return 1;
	}
	return 0;
}

static int get_object(nd2_state_reader *r, object *o, const object *previous)
{
	uint32_t mask;
	uint8_t u8;
	if (!previous)
		memset(o, 0, sizeof(*o));
	else
		*o = *previous;
	if (!get_u32(r, &mask)) return 0;
	if (mask & ND2_OBJECT_FIELD_SIGNATURE) { if (!get_i32(r, &o->signature)) return 0; }
	if (mask & ND2_OBJECT_FIELD_TYPE) { if (!get_u8(r, &o->type)) return 0; }
	if (mask & ND2_OBJECT_FIELD_ID) { if (!get_u8(r, &o->id)) return 0; }
	if (mask & ND2_OBJECT_FIELD_NEXT) { if (!get_i16(r, &o->next)) return 0; }
	if (mask & ND2_OBJECT_FIELD_PREV) { if (!get_i16(r, &o->prev)) return 0; }
	if (mask & ND2_OBJECT_FIELD_CONTROL_TYPE) { if (!get_u8(r, &o->control_type)) return 0; }
	if (mask & ND2_OBJECT_FIELD_MOVEMENT_TYPE) { if (!get_u8(r, &o->movement_type)) return 0; }
	if (mask & ND2_OBJECT_FIELD_RENDER_TYPE) { if (!get_u8(r, &o->render_type)) return 0; }
	if (mask & ND2_OBJECT_FIELD_FLAGS) { if (!get_u8(r, &o->flags)) return 0; }
	if (mask & ND2_OBJECT_FIELD_SEGNUM) { if (!get_i16(r, &o->segnum)) return 0; }
	if (mask & ND2_OBJECT_FIELD_ATTACHED_OBJ) { if (!get_i16(r, &o->attached_obj)) return 0; }
	if (mask & ND2_OBJECT_FIELD_POS) { if (!get_vec(r, &o->pos)) return 0; }
	if (mask & ND2_OBJECT_FIELD_ORIENT) { if (!get_matrix(r, &o->orient)) return 0; }
	if (mask & ND2_OBJECT_FIELD_SIZE) { if (!get_fix(r, &o->size)) return 0; }
	if (mask & ND2_OBJECT_FIELD_SHIELDS) { if (!get_fix(r, &o->shields)) return 0; }
	if (mask & ND2_OBJECT_FIELD_LAST_POS) { if (!get_vec(r, &o->last_pos)) return 0; }
	if (mask & ND2_OBJECT_FIELD_CONTAINS_TYPE) { if (!get_u8(r, &u8)) return 0; o->contains_type = (sbyte)u8; }
	if (mask & ND2_OBJECT_FIELD_CONTAINS_ID) { if (!get_u8(r, &u8)) return 0; o->contains_id = (sbyte)u8; }
	if (mask & ND2_OBJECT_FIELD_CONTAINS_COUNT) { if (!get_u8(r, &u8)) return 0; o->contains_count = (sbyte)u8; }
	if (mask & ND2_OBJECT_FIELD_MATCEN_CREATOR) { if (!get_u8(r, &u8)) return 0; o->matcen_creator = (sbyte)u8; }
	if (mask & ND2_OBJECT_FIELD_LIFELEFT) { if (!get_fix(r, &o->lifeleft)) return 0; }
	if (mask & ND2_OBJECT_FIELD_MOVEMENT) {
		if (!get_object_movement(r, o)) return 0;
	} else if (!previous && object_has_movement_payload(o)) {
		return 0;
	}
	if (mask & ND2_OBJECT_FIELD_CONTROL) {
		if (!get_object_control(r, o)) return 0;
	} else if (!previous && object_has_control_payload(o)) {
		return 0;
	}
	if (mask & ND2_OBJECT_FIELD_RENDER) {
		if (!get_object_render(r, o)) return 0;
	} else if (!previous && object_has_render_payload(o)) {
		return 0;
	}
	return 1;
}

static int get_player(nd2_state_reader *r, player *p, const player *previous)
{
	uint64_t mask;
	uint8_t u8;
	uint64_t u64;
	int16_t i16;
	if (!previous)
		memset(p, 0, sizeof(*p));
	else
		*p = *previous;
	if (!get_u64(r, &mask)) return 0;
	if (mask & ND2_PLAYER_FIELD_CALLSIGN) { if (!get(r, p->callsign, sizeof(p->callsign))) return 0; }
	if (mask & ND2_PLAYER_FIELD_NET_ADDRESS) { if (!get(r, p->net_address, sizeof(p->net_address))) return 0; }
	if (mask & ND2_PLAYER_FIELD_CONNECTED) { if (!get_u8(r, &u8)) return 0; p->connected = (sbyte)u8; }
	if (mask & ND2_PLAYER_FIELD_OBJNUM) { if (!get_i32(r, &p->objnum)) return 0; }
	if (mask & ND2_PLAYER_FIELD_PACKETS_GOT) { if (!get_i32(r, &p->n_packets_got)) return 0; }
	if (mask & ND2_PLAYER_FIELD_PACKETS_SENT) { if (!get_i32(r, &p->n_packets_sent)) return 0; }
	if (mask & ND2_PLAYER_FIELD_FLAGS) { if (!get_u32(r, &p->flags)) return 0; }
	if (mask & ND2_PLAYER_FIELD_ENERGY) { if (!get_fix(r, &p->energy)) return 0; }
	if (mask & ND2_PLAYER_FIELD_SHIELDS) { if (!get_fix(r, &p->shields)) return 0; }
	if (mask & ND2_PLAYER_FIELD_SHIELDS_DELTA) { if (!get_fix(r, &p->shields_delta)) return 0; }
	if (mask & ND2_PLAYER_FIELD_SHIELDS_TIME) { if (!get_fix(r, &p->shields_time)) return 0; }
	if (mask & ND2_PLAYER_FIELD_SHIELDS_TIME_HOURS) { if (!get_u8(r, &u8)) return 0; p->shields_time_hours = (sbyte)u8; }
	if (mask & ND2_PLAYER_FIELD_SHIELDS_CERTAIN) { if (!get_u8(r, &p->shields_certain)) return 0; }
	if (mask & ND2_PLAYER_FIELD_LIVES) { if (!get_u8(r, &p->lives)) return 0; }
	if (mask & ND2_PLAYER_FIELD_LEVEL) { if (!get_u8(r, &u8)) return 0; p->level = (sbyte)u8; }
	if (mask & ND2_PLAYER_FIELD_LASER_LEVEL) { if (!get_u8(r, &p->laser_level)) return 0; }
	if (mask & ND2_PLAYER_FIELD_STARTING_LEVEL) { if (!get_u8(r, &u8)) return 0; p->starting_level = (sbyte)u8; }
	if (mask & ND2_PLAYER_FIELD_KILLER_OBJNUM) { if (!get_i16(r, &p->killer_objnum)) return 0; }
	if (mask & ND2_PLAYER_FIELD_PRIMARY_WEAPON_FLAGS) { if (!get_u8(r, &p->primary_weapon_flags)) return 0; }
	if (mask & ND2_PLAYER_FIELD_SECONDARY_WEAPON_FLAGS) { if (!get_u8(r, &p->secondary_weapon_flags)) return 0; }
	if (mask & ND2_PLAYER_FIELD_PRIMARY_AMMO) { if (!get(r, p->primary_ammo, sizeof(p->primary_ammo))) return 0; }
	if (mask & ND2_PLAYER_FIELD_SECONDARY_AMMO) { if (!get(r, p->secondary_ammo, sizeof(p->secondary_ammo))) return 0; }
	if (mask & ND2_PLAYER_FIELD_PRIMARY_WEAPON) { if (!get_u8(r, &u8)) return 0; p->primary_weapon = (sbyte)u8; }
	if (mask & ND2_PLAYER_FIELD_SECONDARY_WEAPON) { if (!get_u8(r, &u8)) return 0; p->secondary_weapon = (sbyte)u8; }
	if (mask & ND2_PLAYER_FIELD_LAST_SCORE) { if (!get_i32(r, &p->last_score)) return 0; }
	if (mask & ND2_PLAYER_FIELD_SCORE) { if (!get_i32(r, &p->score)) return 0; }
	if (mask & ND2_PLAYER_FIELD_CLOAK_TIME) { if (!get_u64(r, &u64)) return 0; p->cloak_time = (fix64)u64; }
	if (mask & ND2_PLAYER_FIELD_INVULNERABLE_TIME) { if (!get_u64(r, &u64)) return 0; p->invulnerable_time = (fix64)u64; }
	if (mask & ND2_PLAYER_FIELD_KILL_GOAL_COUNT) { if (!get_i16(r, &p->KillGoalCount)) return 0; }
	if (mask & ND2_PLAYER_FIELD_NET_KILLED_TOTAL) { if (!get_i16(r, &p->net_killed_total)) return 0; }
	if (mask & ND2_PLAYER_FIELD_NET_KILLS_TOTAL) { if (!get_i16(r, &p->net_kills_total)) return 0; }
	if (mask & ND2_PLAYER_FIELD_NUM_KILLS_LEVEL) { if (!get_i16(r, &p->num_kills_level)) return 0; }
	if (mask & ND2_PLAYER_FIELD_NUM_KILLS_TOTAL) { if (!get_i16(r, &p->num_kills_total)) return 0; }
	if (mask & ND2_PLAYER_FIELD_NUM_ROBOTS_LEVEL) { if (!get_i16(r, &p->num_robots_level)) return 0; }
	if (mask & ND2_PLAYER_FIELD_NUM_ROBOTS_TOTAL) { if (!get_i16(r, &p->num_robots_total)) return 0; }
	if (mask & ND2_PLAYER_FIELD_HOSTAGES_RESCUED_TOTAL) { if (!get_u16(r, &p->hostages_rescued_total)) return 0; }
	if (mask & ND2_PLAYER_FIELD_HOSTAGES_TOTAL) { if (!get_u16(r, &p->hostages_total)) return 0; }
	if (mask & ND2_PLAYER_FIELD_HOSTAGES_ON_BOARD) { if (!get_u8(r, &p->hostages_on_board)) return 0; }
	if (mask & ND2_PLAYER_FIELD_HOSTAGES_LEVEL) { if (!get_u8(r, &p->hostages_level)) return 0; }
	if (mask & ND2_PLAYER_FIELD_HOMING_OBJECT_DIST) { if (!get_fix(r, &p->homing_object_dist)) return 0; }
	if (mask & ND2_PLAYER_FIELD_HOURS_LEVEL) { if (!get_u8(r, &u8)) return 0; p->hours_level = (sbyte)u8; }
	if (mask & ND2_PLAYER_FIELD_HOURS_TOTAL) { if (!get_u8(r, &u8)) return 0; p->hours_total = (sbyte)u8; }
	return 1;
}

int nd2_state_encode_object(nd2_state_buffer *b, const object *o, const object *previous)
{
	if (!b || !o) return 0;
	b->size = 0;
	return put_object(b, o, previous);
}

int nd2_state_decode_object(const void *data, size_t size, object *o, const object *previous)
{
	nd2_state_reader r = { data, size, 0 };
	return data && o && get_object(&r, o, previous) && r.offset == r.size;
}

int nd2_state_encode_player(nd2_state_buffer *b, const player *p, const player *previous)
{
	if (!b || !p) return 0;
	b->size = 0;
	return put_player(b, p, previous);
}

int nd2_state_decode_player(const void *data, size_t size, player *p, const player *previous)
{
	nd2_state_reader r = { data, size, 0 };
	return data && p && get_player(&r, p, previous) && r.offset == r.size;
}

static int get_ai_local(nd2_state_reader *, ai_local *, const ai_local *);
static int get_morph(nd2_state_reader *, morph_data *);

#define ND2_ITEM_CODEC(name, type, put_fn, get_fn) \
int nd2_state_encode_##name(nd2_state_buffer *b, const type *value) \
{ if (!b || !value) return 0; b->size = 0; return put_fn(b, value); } \
int nd2_state_decode_##name(const void *data, size_t size, type *value) \
{ nd2_state_reader r = { data, size, 0 }; return data && value && get_fn(&r, value) && r.offset == r.size; }

ND2_ITEM_CODEC(wall, wall, put_wall, get_wall)
ND2_ITEM_CODEC(active_door, active_door, put_active_door, get_active_door)
ND2_ITEM_CODEC(trigger, trigger, put_trigger, get_trigger)
ND2_ITEM_CODEC(matcen, matcen_info, put_matcen, get_matcen)
ND2_ITEM_CODEC(fuelcen, FuelCenter, put_fuelcen, get_fuelcen)
ND2_ITEM_CODEC(morph, morph_data, put_morph, get_morph)

#undef ND2_ITEM_CODEC

int nd2_state_encode_ai_local(nd2_state_buffer *buffer, const ai_local *value, const ai_local *previous)
{
	if (!buffer || !value)
		return 0;
	buffer->size = 0;
	return put_ai_local(buffer, value, previous);
}

int nd2_state_decode_ai_local(const void *data, size_t size, ai_local *value, const ai_local *previous)
{
	nd2_state_reader r = { data, size, 0 };
	return data && value && get_ai_local(&r, value, previous) && r.offset == r.size;
}

int nd2_state_encode_muzzle(nd2_state_buffer *buffer, int muzzle_queue_index, const muzzle_info *value, size_t count)
{
	size_t i;
	if (!buffer || !value)
		return 0;
	buffer->size = 0;
	if (!put_i32(buffer, muzzle_queue_index))
		return 0;
	for (i = 0; i != count; ++i)
		if (!put_muzzle(buffer, &value[i]))
			return 0;
	return 1;
}

int nd2_state_decode_muzzle(const void *data, size_t size, int *muzzle_queue_index, muzzle_info *value, size_t count)
{
	nd2_state_reader r = { data, size, 0 };
	size_t i;
	if (!data || !muzzle_queue_index || !value)
		return 0;
	if (!get_i32(&r, muzzle_queue_index))
		return 0;
	for (i = 0; i != count; ++i)
		if (!get_muzzle(&r, &value[i]))
			return 0;
	return r.offset == r.size;
}

static int get_ai_local(nd2_state_reader *r, ai_local *a, const ai_local *previous)
{
	uint8_t u8;
	uint64_t mask;
	int i;
	if (!get_u8(r, &u8)) return 0;
	if (!u8) {
		memset(a, 0, sizeof(*a));
		return 1;
	}
	if (previous)
		*a = *previous;
	else
		memset(a, 0, sizeof(*a));
	if (!get_u64(r, &mask)) return 0;
	if (mask & ND2_AI_LOCAL_FIELD_PLAYER_AWARENESS_TYPE) { if (!get_u8(r, &u8)) return 0; a->player_awareness_type = (sbyte)u8; }
	if (mask & ND2_AI_LOCAL_FIELD_RETRY_COUNT) { if (!get_u8(r, &u8)) return 0; a->retry_count = (sbyte)u8; }
	if (mask & ND2_AI_LOCAL_FIELD_CONSECUTIVE_RETRIES) { if (!get_u8(r, &u8)) return 0; a->consecutive_retries = (sbyte)u8; }
	if (mask & ND2_AI_LOCAL_FIELD_MODE) { if (!get_u8(r, &u8)) return 0; a->mode = (sbyte)u8; }
	if (mask & ND2_AI_LOCAL_FIELD_PREVIOUS_VISIBILITY) { if (!get_u8(r, &u8)) return 0; a->previous_visibility = (sbyte)u8; }
	if (mask & ND2_AI_LOCAL_FIELD_RAPIDFIRE_COUNT) { if (!get_u8(r, &u8)) return 0; a->rapidfire_count = (sbyte)u8; }
	if (mask & ND2_AI_LOCAL_FIELD_GOAL_SEGMENT) { if (!get_i16(r, &a->goal_segment)) return 0; }
	if (mask & ND2_AI_LOCAL_FIELD_LAST_SEE_TIME) { if (!get_fix(r, &a->last_see_time)) return 0; }
	if (mask & ND2_AI_LOCAL_FIELD_LAST_ATTACK_TIME) { if (!get_fix(r, &a->last_attack_time)) return 0; }
	if (mask & ND2_AI_LOCAL_FIELD_WAIT_TIME) { if (!get_fix(r, &a->wait_time)) return 0; }
	if (mask & ND2_AI_LOCAL_FIELD_NEXT_FIRE) { if (!get_fix(r, &a->next_fire)) return 0; }
	if (mask & ND2_AI_LOCAL_FIELD_PLAYER_AWARENESS_TIME) { if (!get_fix(r, &a->player_awareness_time)) return 0; }
	if (mask & ND2_AI_LOCAL_FIELD_TIME_PLAYER_SEEN) { if (!get_fix64(r, &a->time_player_seen)) return 0; }
	if (mask & ND2_AI_LOCAL_FIELD_TIME_PLAYER_SOUND_ATTACKED) { if (!get_fix64(r, &a->time_player_sound_attacked)) return 0; }
	if (mask & ND2_AI_LOCAL_FIELD_NEXT_MISC_SOUND_TIME) { if (!get_fix64(r, &a->next_misc_sound_time)) return 0; }
	if (mask & ND2_AI_LOCAL_FIELD_TIME_SINCE_PROCESSED) { if (!get_fix(r, &a->time_since_processed)) return 0; }
	for (i = 0; i != MAX_SUBMODELS; ++i) {
		if (mask & (UINT64_C(1) << (16 + i))) {
			if (!get_angvec(r, &a->goal_angles[i])) return 0;
		}
		if (mask & (UINT64_C(1) << (26 + i))) {
			if (!get_angvec(r, &a->delta_angles[i])) return 0;
		}
		if (mask & (UINT64_C(1) << (36 + i))) {
			if (!get_u8(r, &u8)) return 0;
			a->goal_state[i] = (sbyte)u8;
		}
		if (mask & (UINT64_C(1) << (46 + i))) {
			if (!get_u8(r, &u8)) return 0;
			a->achieved_state[i] = (sbyte)u8;
		}
	}
	return 1;
}

static int get_morph(nd2_state_reader *r, morph_data *m)
{
	uint8_t active;
	int32_t slot, value;
	int i;
	if (!get_u8(r, &active)) return 0;
	if (!active) {
		memset(m, 0, sizeof(*m));
		return 1;
	}
	if (!get_i32(r, &slot) || slot < 0 || slot >= MAX_OBJECTS) return 0;
	m->obj = &Objects[slot];
	for (i = 0; i != MAX_VECS; ++i)
		if (!get_vec(r, &m->morph_vecs[i]) || !get_vec(r, &m->morph_deltas[i]) ||
			!get_fix(r, &m->morph_times[i])) return 0;
	for (i = 0; i != MAX_SUBMODELS; ++i)
		if (!get_i32(r, &m->submodel_active[i]) || !get_i32(r, &m->n_morphing_points[i]) ||
			!get_i32(r, &m->submodel_startpoints[i])) return 0;
	if (!get_i32(r, &m->n_submodels_active) || !get_u8(r, &m->morph_save_control_type) ||
		!get_u8(r, &m->morph_save_movement_type)) return 0;
	{
		physics_info *p = &m->morph_save_phys_info;
		int16_t turnroll;
		uint16_t flags;
		if (!get_vec(r, &p->velocity) || !get_vec(r, &p->thrust) || !get_fix(r, &p->mass) ||
			!get_fix(r, &p->drag) || !get_fix(r, &p->brakes) || !get_vec(r, &p->rotvel) ||
			!get_vec(r, &p->rotthrust) || !get_i16(r, &turnroll) || !get_u16(r, &flags)) return 0;
		p->turnroll = (fixang)turnroll;
		p->flags = flags;
	}
	if (!get_i32(r, &value)) return 0;
	m->Morph_sig = value;
	return 1;
}

static int get_object_ref(nd2_state_reader *r, object **o)
{
	int32_t slot;
	if (!get_i32(r, &slot) || slot < -1 || slot >= MAX_OBJECTS) return 0;
	*o = slot < 0 ? NULL : &Objects[slot];
	return 1;
}

static int get_camera(nd2_state_reader *r)
{
	if (!get_object_ref(r, &ConsoleObject) || !get_object_ref(r, &Viewer) ||
		!get_object_ref(r, &Dead_player_camera) || !get_object_ref(r, &Viewer_save) ||
		!get_object_ref(r, &slew_obj) || !get_object_ref(r, &endlevel_camera) ||
		!get_fix(r, &Render_zoom) ||
		!get_i32(r, &Player_is_dead) || !get_i32(r, &Player_exploded) ||
		!get_i32(r, &Player_flags_save) || !get_i32(r, &Death_sequence_aborted) ||
		!get_i32(r, &Player_eggs_dropped) || !get_fix(r, &Camera_to_player_dist_goal) ||
		!get_u8(r, &Control_type_save) || !get_u8(r, &Render_type_save) ||
		!get_angvec(r, &camera_desired_angles) || !get_angvec(r, &camera_cur_angles)) return 0;
	return 1;
}

int nd2_state_decode_current(const void *data, size_t size, uint64_t *tick)
{
	nd2_state_reader r = { data, size, 0 };
	unsigned char magic[4]; uint16_t version; uint32_t state_size, section_size; uint16_t section_tag;
	uint64_t t, u64; int32_t i32; uint8_t active; int i;
	if (!data || !tick || !get(&r, magic, 4) || memcmp(magic, "ND2S", 4) || !get_u16(&r, &version) || version != ND2_STATE_VERSION || !get_u32(&r, &state_size) || !get_u64(&r, &t) || !get_u64(&r, &u64)) return 0;
	if (state_size != size) return 0;
	GameTime64 = (fix64)u64;
	if (!get_fix(&r, &FrameTime) || !get_u64(&r, &u64)) return 0;
	Next_laser_fire_time = (fix64)u64;
	if (!get_u64(&r, &u64)) return 0; Next_missile_fire_time = (fix64)u64;
	if (!get_i32(&r, &i32)) return 0; Difficulty_level = i32;
	if (!get_i32(&r, &i32)) return 0; Player_num = i32;
	if (!get_i32(&r, &i32)) return 0; N_players = i32;
	for (i = 0; i != MAX_OBJECTS; ++i) {
		object new_obj;
		if (!get_u8(&r, &active)) return 0;
		if (!active) {
			if (Objects[i].segnum != -1)
				obj_unlink(i);
			memset(&Objects[i], 0, sizeof(Objects[i]));
			Objects[i].type = OBJ_NONE;
			Objects[i].segnum = Objects[i].next = Objects[i].prev = -1;
		} else {
			if (!get_object(&r, &new_obj, NULL))
				return 0;
			obj_relink(i, new_obj.segnum);
			new_obj.prev = Objects[i].prev;
			new_obj.next = Objects[i].next;
			Objects[i] = new_obj;
		}
	}
	for (i = 0; i != MAX_PLAYERS; ++i) if (!get_player(&r, &Players[i], NULL)) return 0;
	while (r.offset < r.size) {
		nd2_state_reader section;
		if (!get_u16(&r, &section_tag) || !get_u32(&r, &section_size) ||
			section_size > r.size - r.offset) return 0;
		section.data = r.data + r.offset;
		section.size = section_size;
		section.offset = 0;
		r.offset += section_size;
		switch (section_tag) {
		case ND2_SECTION_WALLS:
			if (!get_i32(&section, &Num_walls) || !get_i32(&section, &Num_open_doors)) return 0;
			for (i = 0; i != MAX_WALLS; ++i) if (!get_wall(&section, &Walls[i])) return 0;
			for (i = 0; i != MAX_DOORS; ++i) if (!get_active_door(&section, &ActiveDoors[i])) return 0;
			break;
		case ND2_SECTION_TRIGGERS:
			if (!get_i32(&section, &Num_triggers)) return 0;
			for (i = 0; i != MAX_TRIGGERS; ++i) if (!get_trigger(&section, &Triggers[i])) return 0;
			break;
		case ND2_SECTION_MATCENS:
			if (!get_i32(&section, &Num_robot_centers) || !get_i32(&section, &Num_fuelcenters)) return 0;
			for (i = 0; i != MAX_ROBOT_CENTERS; ++i) if (!get_matcen(&section, &RobotCenters[i])) return 0;
			for (i = 0; i != MAX_NUM_FUELCENS; ++i) if (!get_fuelcen(&section, &Station[i])) return 0;
			break;
		case ND2_SECTION_CONTROL_CENTER:
			if (!get_i32(&section, &Control_center_been_hit) || !get_i32(&section, &Control_center_player_been_seen) ||
				!get_i32(&section, &Control_center_next_fire_time) || !get_i32(&section, &Control_center_present) ||
				!get_i32(&section, &Dead_controlcen_object_num) || !get_fix(&section, &Countdown_timer) ||
				!get_i32(&section, &Control_center_destroyed) || !get_i32(&section, &Countdown_seconds_left) ||
				!get_i32(&section, &Total_countdown_time) || !get_i16(&section, &ControlCenterTriggers.num_links)) return 0;
			for (i = 0; i != MAX_CONTROLCEN_LINKS; ++i)
				if (!get_i16(&section, &ControlCenterTriggers.seg[i]) || !get_i16(&section, &ControlCenterTriggers.side[i])) return 0;
			break;
		case ND2_SECTION_AI:
			if (!get_vec(&section, &Believed_player_pos) || !get_fix64(&section, &Boss_cloak_start_time) ||
				!get_fix64(&section, &Boss_cloak_end_time) || !get_i32(&section, &Boss_hit_this_frame) ||
				!get_i32(&section, &Num_boss_teleport_segs) || !get_fix64(&section, &Last_teleport_time) ||
				!get_fix(&section, &Boss_cloak_duration) || !get_i32(&section, &Boss_dying) ||
				!get_i32(&section, &Boss_been_hit)) return 0;
			for (i = 0; i != MAX_BOSS_TELEPORT_SEGS; ++i) if (!get_i16(&section, &Boss_teleport_segs[i])) return 0;
			for (i = 0; i != MAX_OBJECTS; ++i) if (!get_ai_local(&section, &Ai_local_info[i], NULL)) return 0;
			break;
		case ND2_SECTION_MORPH:
			for (i = 0; i != MAX_MORPH_OBJECTS; ++i) if (!get_morph(&section, &morph_objects[i])) return 0;
			break;
		case ND2_SECTION_RNG: {
			uint16_t stream_count, stream_id;
			uint32_t stream_state;
			if (!get_u16(&section, &stream_count) || stream_count != 1) return 0;
			for (i = 0; i != stream_count; ++i) {
				if (!get_u16(&section, &stream_id) || !get_u32(&section, &stream_state) || stream_id != 1) return 0;
				d_rand_set_state(stream_state);
			}
			break;
		}
		case ND2_SECTION_CAMERA:
			if (!get_camera(&section)) return 0;
			break;
		case ND2_SECTION_MUZZLE:
			if (!get_i32(&section, &Muzzle_queue_index) ||
				Muzzle_queue_index < 0 || Muzzle_queue_index >= MUZZLE_QUEUE_MAX) return 0;
			for (i = 0; i != MUZZLE_QUEUE_MAX; ++i)
				if (!get_muzzle(&section, &Muzzle_data[i])) return 0;
			break;
		default:
			/* Unknown sections are explicitly length-delimited for forward compatibility. */
			section.offset = section.size;
			break;
		}
		if (section.offset != section.size) return 0;
	}
	*tick = t;
	return r.offset == r.size;
}
