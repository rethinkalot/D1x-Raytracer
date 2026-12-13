#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <zstd.h>
#include "physfsx.h"
#include "inferno.h"
#include "game.h"
#include "gameseq.h"
#include "hudmsg.h"
#include "fvi.h"
#include "timer.h"
#include "mission.h"
#include "menu.h"
#include "multi.h"
#include "key.h"
#include "object.h"
#include "vecmat.h"
#include "controls.h"
#include "physics.h"
#include "slew.h"
#include "event.h"
#include "render.h"
#include "playsave.h"
#include "kconfig.h"
#include "gameseg.h"
#include "digi.h"
#include "newdemo2.h"
#include "nd2_state.h"

void do_muzzle_stuff(int segnum, vms_vector *pos);
extern object *Viewer_save;
extern object *slew_obj;
extern object *endlevel_camera;
extern int Player_flags_save;
extern fix Camera_to_player_dist_goal;
extern ubyte Control_type_save, Render_type_save;
extern vms_angvec camera_desired_angles, camera_cur_angles;
extern int digi_link_sound_to_object3(int org_soundnum, short objnum, int forever, fix max_volume, fix max_distance, int loop_start, int loop_end);
extern int newdemo_v1_find_object(int signature);

#define ND2_VERSION 6
#define ND2_HEADER_SIZE 60
#define ND2_CHUNK_TICKS 256
#define ND2_MAGIC "DXXDEM\0"
static const unsigned char nd2_metadata_prefix[] = "engine=dxx-redux\0variant=D\0";
static const unsigned char nd2_metadata_magic[4] = { 'T', 'I', 'M', 'E' };

/* Wire IDs are protocol constants.  In particular, never use __LINE__ here:
 * moving a recorder in this file must not change an existing demo. */
enum nd2_record_type {
	ND2_RECORD_KEYFRAME = 1,
	ND2_RECORD_TICK,
	ND2_RECORD_STATE_HASH,
	ND2_RECORD_START_DEMO,
	ND2_RECORD_VIEWER_OBJECT,
	ND2_RECORD_RENDER_OBJECT,
	ND2_RECORD_SOUND,
	ND2_RECORD_SOUND_ONCE,
	ND2_RECORD_SOUND_3D,
	ND2_RECORD_SOUND_3D_ONCE,
	ND2_RECORD_WALL_HIT,
	ND2_RECORD_HOSTAGE_RESCUED,
	ND2_RECORD_MORPH_FRAME,
	ND2_RECORD_WALL_TOGGLE,
	ND2_RECORD_CONTROL_CENTER_DESTROYED,
	ND2_RECORD_HUD_MESSAGE,
	ND2_RECORD_PALETTE_EFFECT,
	ND2_RECORD_PLAYER_ENERGY,
	ND2_RECORD_PLAYER_SHIELDS,
	ND2_RECORD_PLAYER_FLAGS,
	ND2_RECORD_PLAYER_WEAPON,
	ND2_RECORD_EFFECT_BLOWUP,
	ND2_RECORD_HOMING_DISTANCE,
	ND2_RECORD_LETTERBOX,
	ND2_RECORD_REARVIEW,
	ND2_RECORD_RESTORE_COCKPIT,
	ND2_RECORD_RESTORE_REARVIEW,
	ND2_RECORD_WALL_SET_TMAP_NUM1,
	ND2_RECORD_WALL_SET_TMAP_NUM2,
	ND2_RECORD_MULTI_CLOAK,
	ND2_RECORD_MULTI_DECLOAK,
	ND2_RECORD_NEW_LEVEL,
	ND2_RECORD_MULTI_DEATH,
	ND2_RECORD_MULTI_KILL,
	ND2_RECORD_MULTI_CONNECT,
	ND2_RECORD_MULTI_RECONNECT,
	ND2_RECORD_MULTI_DISCONNECT,
	ND2_RECORD_PLAYER_SCORE,
	ND2_RECORD_MULTI_SCORE,
	ND2_RECORD_PRIMARY_AMMO,
	ND2_RECORD_SECONDARY_AMMO,
	ND2_RECORD_DOOR_OPENING,
	ND2_RECORD_LASER_LEVEL,
	ND2_RECORD_LINK_SOUND,
	ND2_RECORD_KILL_SOUND_LINKED,
	ND2_RECORD_PLAYER_STATS,
	ND2_RECORD_PLAYER_STATS_2,
	ND2_RECORD_PLAYER_STATS_3,
	ND2_RECORD_OBJECT_CREATE,
	ND2_RECORD_OBJECT_UPDATE,
	ND2_RECORD_OBJECT_DESTROY,
	ND2_RECORD_OBJECT_VCLIP_FRAME,
	ND2_RECORD_OBJECT_POS_VEL,
	ND2_RECORD_PLAYER_UPDATE,
	ND2_RECORD_WALL_UPDATE,
	ND2_RECORD_ACTIVE_DOOR_UPDATE,
	ND2_RECORD_TRIGGER_UPDATE,
	ND2_RECORD_MATCEN_UPDATE,
	ND2_RECORD_FUELCEN_UPDATE,
	ND2_RECORD_AI_LOCAL_UPDATE,
	ND2_RECORD_MORPH_UPDATE,
	ND2_RECORD_MUZZLE_UPDATE,
	ND2_RECORD_CENTER_COUNTS_UPDATE,
	ND2_RECORD_BOUNTY_TARGET, /* the bounty target's player number: when it changes and after each keyframe */
	ND2_RECORD_SOUND_AT /* a one-shot sound at a place: sound, segment, position, max volume, max distance (played from where the viewer is) */
};

#define ND2_CHUNK_HAS_KEYFRAME 1u
#define ND2_CHUNK_ZSTD 2u

static PHYSFS_file *nd2_file;
static unsigned char *nd2_chunk;
static size_t nd2_chunk_len, nd2_chunk_cap;
static PHYSFS_uint64 nd2_chunk_offset, nd2_index_offset, nd2_footer_offset;
static unsigned long long nd2_tick;
static unsigned long long nd2_chunk_start;
typedef struct nd2_index_entry { PHYSFS_uint64 tick, offset; } nd2_index_entry;
static nd2_index_entry *nd2_index;
static size_t nd2_index_count, nd2_index_cap;
static unsigned nd2_chunk_flags;
static size_t nd2_tick_record_count_offset;
static unsigned nd2_tick_record_count;
static int nd2_last_bounty = -2; /* the bounty target is written when it changes, and again after each keyframe so a seek finds it */
static fix64 nd2_player_time_level_offset;
static fix64 nd2_player_time_total_offset;
static int nd2_player_time_offsets_valid;
static int nd2_skip_mission_level_load;
static int nd2_metadata_has_mission_level;
static int nd2_metadata_level_num;
static int nd2_metadata_game_mode;
static int nd2_metadata_game_mode_valid;
static char nd2_metadata_mission[PATH_MAX];
static int nd2_loaded_mission_level;
static int nd2_recorded_game_mode;
static int nd2_preplayback_game_mode;
static int nd2_preplayback_observer_mode;
static int nd2_preplayback_current_obs_player;
static int nd2_preplayback_obs_at_distance;
static int nd2_observer_playback_active;
static int nd2_observer_free_camera;
static int nd2_observer_target_player = OBSERVER_PLAYER_ID;
static object nd2_observer_camera;
static object *nd2_authoritative_console;
static object *nd2_authoritative_viewer;
static object *nd2_authoritative_dead_player_camera;
static object *nd2_authoritative_viewer_save;
static object *nd2_authoritative_slew_obj;
static object *nd2_authoritative_endlevel_camera;
static int nd2_authoritative_player_is_dead;
static int nd2_authoritative_player_exploded;
static int nd2_authoritative_player_flags_save;
static int nd2_authoritative_death_sequence_aborted;
static int nd2_authoritative_player_eggs_dropped;
static fix nd2_authoritative_camera_to_player_dist_goal;
static ubyte nd2_authoritative_control_type_save;
static ubyte nd2_authoritative_render_type_save;
static vms_angvec nd2_authoritative_camera_desired_angles;
static vms_angvec nd2_authoritative_camera_cur_angles;
static fix nd2_authoritative_render_zoom;
static int nd2_authoritative_saved;
static unsigned char *nd2_play_chunk;
static size_t nd2_play_chunk_size;
static PHYSFS_uint64 nd2_play_end_tick;
static size_t nd2_play_index;
static size_t nd2_play_offset;
static object *nd2_previous_objects;
static player *nd2_previous_players;
static int nd2_previous_valid;

typedef struct nd2_previous_blob { unsigned char *data; size_t size; } nd2_previous_blob;
static nd2_previous_blob nd2_previous_walls[MAX_WALLS];
static nd2_previous_blob nd2_previous_doors[MAX_DOORS];
static nd2_previous_blob nd2_previous_triggers[MAX_TRIGGERS];
static nd2_previous_blob nd2_previous_matcens[MAX_ROBOT_CENTERS];
static nd2_previous_blob nd2_previous_fuelcens[MAX_NUM_FUELCENS];
static nd2_previous_blob nd2_previous_ai[MAX_OBJECTS];
static nd2_previous_blob nd2_previous_morph[MAX_MORPH_OBJECTS];
static ai_local nd2_previous_ai_value[MAX_OBJECTS];
static nd2_previous_blob nd2_previous_muzzle;
static int nd2_previous_counts[5];
static int nd2_previous_ai_valid;

static int nd2_next_varint(size_t *offset, unsigned *value);
static int nd2_verify_keyframe_hash(size_t *offset);
static void nd2_event(unsigned type, const void *payload, unsigned len);
static void nd2_event_parts(unsigned type, const void *a, unsigned an, const void *b, unsigned bn);
static void nd2_record_muzzle_deltas(void);
static void nd2_apply_player_time_offsets(void);
static int nd2_read_metadata(unsigned metadata_size);
static void nd2_capture_authoritative_camera(void);
static void nd2_restore_authoritative_camera(void);
static object *nd2_observer_target_object(void);
static object *nd2_player_object(int pnum);
static int nd2_get_observer_game_mode_index(void);
static void nd2_apply_observer_mode(void);
static void nd2_capture_observer_camera(object *camera);
static void nd2_sync_observer_camera_from_target(void);
static void nd2_set_observer_free_camera(void);
static void nd2_set_observer_target(int pnum);

static void nd2_capture_authoritative_camera(void)
{
	nd2_authoritative_console = ConsoleObject;
	nd2_authoritative_viewer = Viewer;
	nd2_authoritative_dead_player_camera = Dead_player_camera;
	nd2_authoritative_viewer_save = Viewer_save;
	nd2_authoritative_slew_obj = slew_obj;
	nd2_authoritative_endlevel_camera = endlevel_camera;
	nd2_authoritative_player_is_dead = Player_is_dead;
	nd2_authoritative_player_exploded = Player_exploded;
	nd2_authoritative_player_flags_save = Player_flags_save;
	nd2_authoritative_death_sequence_aborted = Death_sequence_aborted;
	nd2_authoritative_player_eggs_dropped = Player_eggs_dropped;
	nd2_authoritative_camera_to_player_dist_goal = Camera_to_player_dist_goal;
	nd2_authoritative_control_type_save = Control_type_save;
	nd2_authoritative_render_type_save = Render_type_save;
	nd2_authoritative_camera_desired_angles = camera_desired_angles;
	nd2_authoritative_camera_cur_angles = camera_cur_angles;
	nd2_authoritative_render_zoom = Render_zoom;
	nd2_authoritative_saved = 1;
}

static void nd2_restore_authoritative_camera(void)
{
	if (!nd2_authoritative_saved)
		return;
	ConsoleObject = nd2_authoritative_console;
	Viewer = nd2_authoritative_viewer;
	Dead_player_camera = nd2_authoritative_dead_player_camera;
	Viewer_save = nd2_authoritative_viewer_save;
	slew_obj = nd2_authoritative_slew_obj;
	endlevel_camera = nd2_authoritative_endlevel_camera;
	Player_is_dead = nd2_authoritative_player_is_dead;
	Player_exploded = nd2_authoritative_player_exploded;
	Player_flags_save = nd2_authoritative_player_flags_save;
	Death_sequence_aborted = nd2_authoritative_death_sequence_aborted;
	Player_eggs_dropped = nd2_authoritative_player_eggs_dropped;
	Camera_to_player_dist_goal = nd2_authoritative_camera_to_player_dist_goal;
	Control_type_save = nd2_authoritative_control_type_save;
	Render_type_save = nd2_authoritative_render_type_save;
	camera_desired_angles = nd2_authoritative_camera_desired_angles;
	camera_cur_angles = nd2_authoritative_camera_cur_angles;
	Render_zoom = nd2_authoritative_render_zoom;
}

static object *nd2_observer_target_object(void)
{
	if (nd2_observer_free_camera)
		return NULL;
	return nd2_player_object(nd2_observer_target_player);
}

static int nd2_is_player_object(int objnum, int pnum)
{
	if (objnum < 0 || objnum > Highest_object_index || objnum >= MAX_OBJECTS)
		return 0;
	if (Objects[objnum].type != OBJ_PLAYER && Objects[objnum].type != OBJ_GHOST && Objects[objnum].type != OBJ_COOP)
		return 0;
	return Objects[objnum].id == pnum;
}

/* In a demo Players[].objnum is not reliable (the old demo code says the same), so when it does not point at this
 * player's ship, look the ship up in the object list by its player number. */
static object *nd2_player_object(int pnum)
{
	int objnum;

	if (pnum < 0 || pnum >= MAX_PLAYERS)
		return NULL;
	if (nd2_recorded_game_mode & GM_MULTI && Players[pnum].connected == CONNECT_DISCONNECTED)
		return NULL; // an empty player slot (its ship object is only a leftover): not somebody to watch
	if (nd2_is_player_object(Players[pnum].objnum, pnum))
		return &Objects[Players[pnum].objnum];
	for (objnum = 0; objnum <= Highest_object_index; objnum++)
		if (nd2_is_player_object(objnum, pnum))
			return &Objects[objnum];
	return NULL;
}

static int nd2_get_observer_game_mode_index(void)
{
	int mode = (Newdemo_state == ND_STATE_PLAYBACK) ? nd2_recorded_game_mode : Game_mode;
	if (mode & GM_MULTI_COOP)
		return 3;
	if (mode & GM_TEAM)
		return 2;
	if ((mode & GM_MULTI) && N_players > 2)
		return 1;
	return 0;
}

static void nd2_capture_observer_camera(object *camera)
{
	if (!camera)
		return;
	nd2_observer_camera = *camera;
}

/* The view just changed (free flight / following / third person): show the status bar or cockpit again, or take it away */
static void nd2_update_cockpit(void)
{
	if (Newdemo_state == ND_STATE_PLAYBACK && is_observer())
		select_cockpit(can_draw_observer_cockpit() ? PlayerCfg.PreferredCockpitMode : CM_FULL_SCREEN);
}

static void nd2_set_observer_free_camera(void)
{
	if (!ConsoleObject)
		return;
	nd2_observer_free_camera = 1;
	nd2_observer_target_player = OBSERVER_PLAYER_ID;
	Current_obs_player = OBSERVER_PLAYER_ID;
	Obs_at_distance = 0;
	nd2_observer_camera = *ConsoleObject;
	nd2_observer_camera.type = OBJ_CAMERA;
	nd2_observer_camera.control_type = CT_SLEW;
	nd2_observer_camera.movement_type = MT_PHYSICS;
	nd2_observer_camera.render_type = RT_NONE;
	slew_obj = &nd2_observer_camera;
	ConsoleObject = Viewer = &nd2_observer_camera;
	nd2_update_cockpit();
}

static void nd2_set_observer_target(int pnum)
{
	object *target;
	if (pnum < 0 || pnum >= MAX_PLAYERS || !(target = nd2_player_object(pnum))) {
		con_printf(CON_NORMAL, "dem2 observer: player %d has no ship here, free camera\n", pnum);
		nd2_set_observer_free_camera();
		return;
	}
	nd2_observer_target_player = pnum;
	nd2_observer_free_camera = 0;
	Current_obs_player = pnum;
	nd2_observer_camera = *target;
	if (Obs_at_distance) {
		fix dist = PlayerCfg.ObsIncreaseThirdPersonDist[nd2_get_observer_game_mode_index()] ? -30 : -20;
		vms_vector move = ZERO_VECTOR;
		vm_vec_copy_scale(&move, &nd2_observer_camera.orient.fvec, F1_0 * dist);
		nd2_observer_camera.pos.x += move.x;
		nd2_observer_camera.pos.y += move.y;
		nd2_observer_camera.pos.z += move.z;
		vm_vec_scale_add2(&nd2_observer_camera.pos, &nd2_observer_camera.orient.uvec, F1_0 * 4); /* a little above the ship's back */
		{
			/* Stop the camera at the first wall behind the ship, so it stays inside the mine (as in a live observer game) */
			vms_vector from = target->pos, to = nd2_observer_camera.pos;
			fvi_query fq;
			fvi_info hit_data;
			int hit_type;
			fq.p0 = &from;
			fq.p1 = &to;
			fq.startseg = target->segnum;
			fq.rad = F1_0;
			fq.thisobjnum = (target >= Objects && target < Objects + MAX_OBJECTS) ? (int)(target - Objects) : -1;
			fq.ignore_obj_list = NULL;
			fq.flags = FQ_TRANSWALL;
			hit_type = find_vector_intersection(&fq, &hit_data);
			if (hit_type == HIT_WALL) {
				nd2_observer_camera.pos = hit_data.hit_pnt;
				nd2_observer_camera.segnum = hit_data.hit_seg;
			} else if (hit_type == HIT_NONE) {
				nd2_observer_camera.segnum = hit_data.hit_seg;
			} else {
				nd2_observer_camera.pos = from;               /* bad start point: stay on the ship */
			}
		}
	}
	ConsoleObject = Viewer = &nd2_observer_camera;
	slew_obj = NULL;
	nd2_update_cockpit();
}

static void nd2_sync_observer_camera_from_target(void)
{
	object *target;
	if (!nd2_observer_playback_active)
		return;
	target = nd2_observer_target_object();
	if (!target) {
		con_printf(CON_NORMAL, "dem2 observer: the watched player %d is gone, free camera\n", nd2_observer_target_player);
		nd2_set_observer_free_camera();
		return;
	}
	nd2_set_observer_target(nd2_observer_target_player);
}

static void nd2_apply_observer_mode(void)
{
	if (!nd2_observer_playback_active)
		return;
	if (nd2_observer_free_camera) {
		ConsoleObject = Viewer = &nd2_observer_camera;
		nd2_observer_camera.type = OBJ_CAMERA;
		nd2_observer_camera.control_type = CT_SLEW;
		nd2_observer_camera.movement_type = MT_PHYSICS;
		nd2_observer_camera.render_type = RT_NONE;
		slew_obj = &nd2_observer_camera;
		return;
	}
	nd2_sync_observer_camera_from_target();
}

static void nd2_set_observer_physics_thrust(object *obj)
{
	fix ft;

	if (!obj)
		return;

	obj->mtype.phys_info.rotthrust.x = Controls.pitch_time;
	obj->mtype.phys_info.rotthrust.y = Controls.heading_time;
	obj->mtype.phys_info.rotthrust.z = Controls.bank_time;

	vm_vec_zero(&obj->mtype.phys_info.thrust);
	vm_vec_copy_scale(&obj->mtype.phys_info.thrust, &obj->orient.fvec, Controls.forward_thrust_time);
	vm_vec_scale_add2(&obj->mtype.phys_info.thrust, &obj->orient.rvec, Controls.sideways_thrust_time);
	vm_vec_scale_add2(&obj->mtype.phys_info.thrust, &obj->orient.uvec, Controls.vertical_thrust_time);

	ft = FrameTime;
	if ((ft < F1_0/2) && (ft << 15 <= Player_ship->max_thrust))
		ft = (Player_ship->max_thrust >> 15) + 1;

	if (obj->mtype.phys_info.drag == 0)
		obj->mtype.phys_info.drag = Player_ship->drag;
	if (obj->mtype.phys_info.mass == 0)
		obj->mtype.phys_info.mass = Player_ship->mass;

	obj->mtype.phys_info.flags |= PF_USES_THRUST;
	vm_vec_scale(&obj->mtype.phys_info.thrust, fixdiv(Player_ship->max_thrust, ft));

	if ((ft < F1_0/2) && (ft << 15 <= Player_ship->max_rotthrust))
		ft = (Player_ship->max_thrust >> 15) + 1;

	vm_vec_scale(&obj->mtype.phys_info.rotthrust, fixdiv(Player_ship->max_rotthrust, ft));
}

static void nd2_mem(const void *p, size_t n);

static void nd2_snapshot_current(void)
{
	if (!nd2_previous_objects) nd2_previous_objects = malloc(sizeof(Objects[0]) * MAX_OBJECTS);
	if (!nd2_previous_players) nd2_previous_players = malloc(sizeof(Players[0]) * MAX_PLAYERS);
	if (nd2_previous_objects && nd2_previous_players) {
		memcpy(nd2_previous_objects, Objects, sizeof(Objects[0]) * MAX_OBJECTS);
		memcpy(nd2_previous_players, Players, sizeof(Players[0]) * MAX_PLAYERS);
		nd2_previous_valid = 1;
	}
}

static void nd2_free_blob(nd2_previous_blob *old)
{
	free(old->data); old->data = NULL; old->size = 0;
}

static int nd2_save_blob(nd2_previous_blob *old, const nd2_state_buffer *current)
{
	unsigned char *data = current->size ? malloc(current->size) : NULL;
	if (current->size && !data) return 0;
	nd2_free_blob(old);
	old->data = data; old->size = current->size;
	if (data) memcpy(data, current->data, current->size);
	return 1;
}

static void nd2_snapshot_world(void)
{
	nd2_state_buffer b;
	int i;
	nd2_state_buffer_init(&b);
	for (i = 0; i != MAX_WALLS; ++i) if (nd2_state_encode_wall(&b, &Walls[i])) { nd2_save_blob(&nd2_previous_walls[i], &b); }
	for (i = 0; i != MAX_DOORS; ++i) if (nd2_state_encode_active_door(&b, &ActiveDoors[i])) { nd2_save_blob(&nd2_previous_doors[i], &b); }
	for (i = 0; i != MAX_TRIGGERS; ++i) if (nd2_state_encode_trigger(&b, &Triggers[i])) { nd2_save_blob(&nd2_previous_triggers[i], &b); }
	for (i = 0; i != MAX_ROBOT_CENTERS; ++i) if (nd2_state_encode_matcen(&b, &RobotCenters[i])) { nd2_save_blob(&nd2_previous_matcens[i], &b); }
	for (i = 0; i != MAX_NUM_FUELCENS; ++i) if (nd2_state_encode_fuelcen(&b, &Station[i])) { nd2_save_blob(&nd2_previous_fuelcens[i], &b); }
	for (i = 0; i != MAX_OBJECTS; ++i) {
		const int current_active = Objects[i].type == OBJ_ROBOT;
		const int previous_active = nd2_previous_ai_valid && nd2_previous_valid && nd2_previous_objects[i].type == OBJ_ROBOT;
		const ai_local *previous = nd2_previous_ai_valid && nd2_previous_valid && nd2_previous_objects[i].type == OBJ_ROBOT ? &nd2_previous_ai_value[i] : NULL;
		if (!current_active && !previous_active) {
			nd2_previous_ai_value[i] = Ai_local_info[i];
			continue;
		}
		if (nd2_state_encode_ai_local(&b, &Ai_local_info[i], previous)) {
			nd2_save_blob(&nd2_previous_ai[i], &b);
		}
		nd2_previous_ai_value[i] = Ai_local_info[i];
	}
	nd2_previous_ai_valid = 1;
	for (i = 0; i != MAX_MORPH_OBJECTS; ++i) if (nd2_state_encode_morph(&b, &morph_objects[i])) { nd2_save_blob(&nd2_previous_morph[i], &b); }
	if (nd2_state_encode_muzzle(&b, Muzzle_queue_index, Muzzle_data, MUZZLE_QUEUE_MAX)) { nd2_save_blob(&nd2_previous_muzzle, &b); }
	nd2_previous_counts[0] = Num_walls; nd2_previous_counts[1] = Num_open_doors;
	nd2_previous_counts[2] = Num_triggers; nd2_previous_counts[3] = Num_robot_centers;
	nd2_previous_counts[4] = Num_fuelcenters;
	nd2_state_buffer_free(&b);
}

static void nd2_emit_item(unsigned type, unsigned index, const nd2_previous_blob *old, const nd2_state_buffer *current)
{
	unsigned char head[8] = { index, index >> 8, index >> 16, index >> 24,
		current->size, current->size >> 8, current->size >> 16, current->size >> 24 };
	if (old->size == current->size && (!current->size || !memcmp(old->data, current->data, current->size))) return;
	nd2_event_parts(type, head, sizeof(head), current->data, (unsigned)current->size);
}

static void nd2_record_world_deltas(void)
{
	nd2_state_buffer b;
	int i;
	nd2_state_buffer_init(&b);
	if (nd2_previous_counts[0] != Num_walls || nd2_previous_counts[1] != Num_open_doors ||
		nd2_previous_counts[2] != Num_triggers || nd2_previous_counts[3] != Num_robot_centers ||
		nd2_previous_counts[4] != Num_fuelcenters) {
		unsigned char p[20];
		for (i = 0; i != 5; ++i) { unsigned v = (unsigned)(i == 0 ? Num_walls : i == 1 ? Num_open_doors : i == 2 ? Num_triggers : i == 3 ? Num_robot_centers : Num_fuelcenters); p[i*4]=v; p[i*4+1]=v>>8; p[i*4+2]=v>>16; p[i*4+3]=v>>24; }
		nd2_event(ND2_RECORD_CENTER_COUNTS_UPDATE, p, sizeof(p));
	}
#define ND2_WORLD_DELTA(array, old, max, encoder, type) \
	for (i = 0; i != max; ++i) if (encoder(&b, &array[i])) { nd2_emit_item(type, i, &old[i], &b); }
	ND2_WORLD_DELTA(Walls, nd2_previous_walls, MAX_WALLS, nd2_state_encode_wall, ND2_RECORD_WALL_UPDATE)
	ND2_WORLD_DELTA(ActiveDoors, nd2_previous_doors, MAX_DOORS, nd2_state_encode_active_door, ND2_RECORD_ACTIVE_DOOR_UPDATE)
	ND2_WORLD_DELTA(Triggers, nd2_previous_triggers, MAX_TRIGGERS, nd2_state_encode_trigger, ND2_RECORD_TRIGGER_UPDATE)
	ND2_WORLD_DELTA(RobotCenters, nd2_previous_matcens, MAX_ROBOT_CENTERS, nd2_state_encode_matcen, ND2_RECORD_MATCEN_UPDATE)
	ND2_WORLD_DELTA(Station, nd2_previous_fuelcens, MAX_NUM_FUELCENS, nd2_state_encode_fuelcen, ND2_RECORD_FUELCEN_UPDATE)
	for (i = 0; i != MAX_OBJECTS; ++i) {
		const int current_active = Objects[i].type == OBJ_ROBOT;
		const int previous_active = nd2_previous_ai_valid && nd2_previous_valid && nd2_previous_objects[i].type == OBJ_ROBOT;
		const ai_local *previous = current_active && previous_active ? &nd2_previous_ai_value[i] : NULL;
		if (!current_active && !previous_active)
			continue;
		if (nd2_state_encode_ai_local(&b, &Ai_local_info[i], previous)) {
			unsigned char head[8] = { i, i >> 8, i >> 16, i >> 24, b.size, b.size >> 8, b.size >> 16, b.size >> 24 };
			nd2_event_parts(ND2_RECORD_AI_LOCAL_UPDATE, head, sizeof(head), b.data, (unsigned)b.size);
		}
		nd2_previous_ai_value[i] = Ai_local_info[i];
	}
	ND2_WORLD_DELTA(morph_objects, nd2_previous_morph, MAX_MORPH_OBJECTS, nd2_state_encode_morph, ND2_RECORD_MORPH_UPDATE)
#undef ND2_WORLD_DELTA
	nd2_state_buffer_free(&b);
	nd2_snapshot_world();
}

static void nd2_record_muzzle_deltas(void)
{
	nd2_state_buffer b;
	nd2_state_buffer_init(&b);
	if (nd2_state_encode_muzzle(&b, Muzzle_queue_index, Muzzle_data, MUZZLE_QUEUE_MAX)) {
		if (nd2_previous_muzzle.size != b.size || (b.size && memcmp(nd2_previous_muzzle.data, b.data, b.size))) {
			nd2_event(ND2_RECORD_MUZZLE_UPDATE, b.data, (unsigned)b.size);
		}
		nd2_save_blob(&nd2_previous_muzzle, &b);
	}
	nd2_state_buffer_free(&b);
}

static void nd2_apply_player_time_offsets(void)
{
	if (!nd2_player_time_offsets_valid || Player_num < 0 || Player_num >= MAX_PLAYERS)
		return;
	Players[Player_num].time_level = (fix)(GameTime64 + nd2_player_time_level_offset);
	Players[Player_num].time_total = (fix)(GameTime64 + nd2_player_time_total_offset);
}

static void nd2_free_world_snapshot(void)
{
	int i;
	for (i = 0; i != MAX_WALLS; ++i) nd2_free_blob(&nd2_previous_walls[i]);
	for (i = 0; i != MAX_DOORS; ++i) nd2_free_blob(&nd2_previous_doors[i]);
	for (i = 0; i != MAX_TRIGGERS; ++i) nd2_free_blob(&nd2_previous_triggers[i]);
	for (i = 0; i != MAX_ROBOT_CENTERS; ++i) nd2_free_blob(&nd2_previous_matcens[i]);
	for (i = 0; i != MAX_NUM_FUELCENS; ++i) nd2_free_blob(&nd2_previous_fuelcens[i]);
	for (i = 0; i != MAX_OBJECTS; ++i) nd2_free_blob(&nd2_previous_ai[i]);
	for (i = 0; i != MAX_MORPH_OBJECTS; ++i) nd2_free_blob(&nd2_previous_morph[i]);
	nd2_free_blob(&nd2_previous_muzzle);
}

static void nd2_put_s32_at(unsigned char *p, int32_t val)
{
	p[0] = val; p[1] = val >> 8; p[2] = val >> 16; p[3] = val >> 24;
}

#define RTYPE_IS_VCLIP(rt) ((rt) == RT_POWERUP || (rt) == RT_WEAPON_VCLIP || (rt) == RT_HOSTAGE || \
	(rt) == RT_FIREBALL)

static void nd2_record_deltas(void)
{
	nd2_state_buffer b;
	int i;
	if (!nd2_previous_valid) { nd2_snapshot_current(); return; }
	nd2_state_buffer_init(&b);
	size_t last_len = nd2_chunk_len;
	int nupd = 0;
	for (i = 0; i != MAX_OBJECTS; ++i) {
		int old_active = nd2_previous_objects[i].type != OBJ_NONE;
		int active = Objects[i].type != OBJ_NONE;
		if (old_active == active) {
			if (!active)
				continue;
			if (!memcmp(&nd2_previous_objects[i], &Objects[i], sizeof(Objects[i])))
				continue;
			// ignore vclip frametime field
			if (RTYPE_IS_VCLIP(nd2_previous_objects[i].render_type) &&
				RTYPE_IS_VCLIP(Objects[i].render_type)) {
				fix prev_frametime = nd2_previous_objects[i].rtype.vclip_info.frametime;
				sbyte prev_framenum = nd2_previous_objects[i].rtype.vclip_info.framenum;
				nd2_previous_objects[i].rtype.vclip_info.frametime = Objects[i].rtype.vclip_info.frametime;
				if (!memcmp(&nd2_previous_objects[i], &Objects[i], sizeof(Objects[i])))
					continue;
				nd2_previous_objects[i].rtype.vclip_info.framenum = Objects[i].rtype.vclip_info.framenum;
				if (!memcmp(&nd2_previous_objects[i], &Objects[i], sizeof(Objects[i]))) {
					unsigned char p[3] = { i, i >> 8, Objects[i].rtype.vclip_info.framenum };
					nd2_event(ND2_RECORD_OBJECT_VCLIP_FRAME, p, sizeof(p));
					continue;
				}
				nd2_previous_objects[i].rtype.vclip_info.frametime = prev_frametime;
				nd2_previous_objects[i].rtype.vclip_info.framenum = prev_framenum;
			}
			/*
			if (nd2_previous_objects[i].movement_type == MT_PHYSICS &&
				Objects[i].movement_type == MT_PHYSICS) {
				nd2_previous_objects[i].pos = Objects[i].pos;
				nd2_previous_objects[i].last_pos = Objects[i].last_pos;
				nd2_previous_objects[i].mtype.phys_info.velocity = Objects[i].mtype.phys_info.velocity;
				if (!memcmp(&nd2_previous_objects[i], &Objects[i], sizeof(Objects[i]))) {
					unsigned char buf[4 + 12 + 12];
					nd2_put_s32_at(buf + 0, i);
					nd2_put_s32_at(buf + 4, Objects[i].pos.x);
					nd2_put_s32_at(buf + 8, Objects[i].pos.y);
					nd2_put_s32_at(buf + 12, Objects[i].pos.z);
					nd2_put_s32_at(buf + 16, Objects[i].mtype.phys_info.velocity.x);
					nd2_put_s32_at(buf + 20, Objects[i].mtype.phys_info.velocity.y);
					nd2_put_s32_at(buf + 24, Objects[i].mtype.phys_info.velocity.z);
					nd2_event(ND2_RECORD_OBJECT_POS_VEL, buf, sizeof(buf));
					continue;
				}
			}
			*/
		}
		if (!active) {
			unsigned char p[8] = { i, i >> 8, i >> 16, i >> 24,
				nd2_previous_objects[i].signature, nd2_previous_objects[i].signature >> 8,
				nd2_previous_objects[i].signature >> 16, nd2_previous_objects[i].signature >> 24 };
			nd2_event(ND2_RECORD_OBJECT_DESTROY, p, sizeof(p));
		} else if (nd2_state_encode_object(&b, &Objects[i], old_active ? &nd2_previous_objects[i] : NULL)) {
			unsigned char head[4] = { i, i >> 8, i >> 16, i >> 24 };
			nd2_event_parts(old_active ? ND2_RECORD_OBJECT_UPDATE : ND2_RECORD_OBJECT_CREATE,
				head, sizeof(head), b.data, (unsigned)b.size);
			nupd++;
		}
	}
	last_len = nd2_chunk_len;
	for (i = 0; i != MAX_PLAYERS; ++i) {
		if (nd2_state_encode_player(&b, &Players[i], nd2_previous_valid ? &nd2_previous_players[i] : NULL)) {
			unsigned char head[1] = { i };
			nd2_event_parts(ND2_RECORD_PLAYER_UPDATE, head, sizeof(head), b.data, (unsigned)b.size);
		}
	}
	last_len = nd2_chunk_len;
	nd2_record_muzzle_deltas();
	last_len = nd2_chunk_len;
	nd2_state_buffer_free(&b);
	nd2_snapshot_current();
}

static void nd2_u16(unsigned v) { PHYSFS_writeULE16(nd2_file, (PHYSFS_uint16)v); }
static void nd2_u32(unsigned v) { PHYSFS_writeULE32(nd2_file, (PHYSFS_uint32)v); }
static void nd2_u64(PHYSFS_uint64 v) { unsigned char p[8]; int i; for (i=0;i<8;i++) p[i]=(unsigned char)(v>>(i*8)); PHYSFS_write(nd2_file,p,1,8); }
static int nd2_read(void *p, size_t n) { return nd2_file && PHYSFS_read(nd2_file, p, 1, n) == n; }
static int nd2_r16(unsigned short *v) { return PHYSFS_readULE16(nd2_file, (PHYSFS_uint16 *)v) == 1; }
static int nd2_r32(unsigned *v) { return PHYSFS_readULE32(nd2_file, (PHYSFS_uint32 *)v) == 1; }
static int nd2_r64(PHYSFS_uint64 *v) { unsigned char p[8]; int i; *v=0; if (!nd2_read(p,8)) return 0; for(i=0;i<8;i++) *v |= (PHYSFS_uint64)p[i] << (i*8); return 1; }
static void nd2_put(unsigned v)
{
	while (v >= 0x80) { unsigned char c = (unsigned char)(v | 0x80); nd2_mem(&c, 1); v >>= 7; }
	{ unsigned char c = (unsigned char)v; nd2_mem(&c, 1); }
}
static void nd2_mem(const void *p, size_t n)
{
	if (nd2_chunk_len + n > nd2_chunk_cap) {
		while (nd2_chunk_len + n > nd2_chunk_cap) nd2_chunk_cap = nd2_chunk_cap ? nd2_chunk_cap * 2 : 4096;
		nd2_chunk = realloc(nd2_chunk, nd2_chunk_cap);
	}
	memcpy(nd2_chunk + nd2_chunk_len, p, n); nd2_chunk_len += n;
}
static void nd2_event(unsigned type, const void *payload, unsigned len)
{
	if (!nd2_file) return;
	if (nd2_tick - nd2_chunk_start >= ND2_CHUNK_TICKS) {
		/* A chunk always starts with a keyframe boundary.  The current engine
		 * state is represented by the explicit state records emitted below. */
		newdemo2_record_start_frame(0);
	}
	nd2_put(type); nd2_put(len); if (len) nd2_mem(payload, len);
	if (nd2_tick_record_count_offset)
		++nd2_tick_record_count;
}
static void nd2_event_parts(unsigned type, const void *a, unsigned an, const void *b, unsigned bn)
{
	if (!nd2_file || an > UINT_MAX - bn) return;
	if (nd2_tick - nd2_chunk_start >= ND2_CHUNK_TICKS) newdemo2_record_start_frame(0);
	nd2_put(type); nd2_put(an + bn); if (an) nd2_mem(a, an); if (bn) nd2_mem(b, bn);
	if (nd2_tick_record_count_offset) ++nd2_tick_record_count;
}
static void nd2_i(int type, int value) { unsigned char p[4] = {value, value>>8, value>>16, value>>24}; nd2_event(type,p,4); }
static void nd2_ii(int type, int a, int b) { unsigned char p[8] = {a,a>>8,a>>16,a>>24,b,b>>8,b>>16,b>>24}; nd2_event(type,p,8); }

static void nd2_flush(void)
{
	void *compressed = NULL;
	size_t compressed_size = 0;
	if (!nd2_file || !nd2_chunk_len) return;
	if (nd2_index_count == nd2_index_cap) { nd2_index_cap = nd2_index_cap ? nd2_index_cap * 2 : 16; nd2_index = realloc(nd2_index, nd2_index_cap * sizeof(*nd2_index)); }
	nd2_index[nd2_index_count].tick = nd2_chunk_start;
	nd2_index[nd2_index_count++].offset = (PHYSFS_uint64)PHYSFS_tell(nd2_file);
	compressed = malloc(ZSTD_compressBound(nd2_chunk_len));
	if (compressed) {
		compressed_size = ZSTD_compress(compressed, ZSTD_compressBound(nd2_chunk_len), nd2_chunk, nd2_chunk_len, 3);
		if (ZSTD_isError(compressed_size) || compressed_size >= nd2_chunk_len) compressed_size = 0;
	}
	if (compressed_size) nd2_chunk_flags |= ND2_CHUNK_ZSTD;
	nd2_u64(nd2_chunk_start); nd2_u32((unsigned)(nd2_tick - nd2_chunk_start)); nd2_u32(nd2_chunk_flags); nd2_u32((unsigned)nd2_chunk_len); nd2_u32((unsigned)(compressed_size ? compressed_size : nd2_chunk_len));
	PHYSFS_write(nd2_file, compressed_size ? compressed : nd2_chunk, 1, compressed_size ? compressed_size : nd2_chunk_len);
	free(compressed); nd2_chunk_len = 0; nd2_chunk_start = nd2_tick;
	nd2_chunk_flags = 0;
}

static void nd2_keyframe(void)
{
	nd2_state_buffer state;
	nd2_state_buffer_init(&state);
	if (nd2_state_encode_current(&state, nd2_tick)) {
		PHYSFS_uint64 hash = nd2_state_hash(state.data, state.size);
		unsigned char hash_bytes[8]; int i;
		for (i = 0; i != 8; ++i) hash_bytes[i] = (unsigned char)(hash >> (i * 8));
		nd2_chunk_flags |= ND2_CHUNK_HAS_KEYFRAME;
		nd2_event(ND2_RECORD_KEYFRAME, state.data, (unsigned)state.size);
		nd2_event(ND2_RECORD_STATE_HASH, hash_bytes, sizeof(hash_bytes));
	}
	nd2_state_buffer_free(&state);
}

static fix nd2_rec_dt;
static void nd2_finish_tick(void)
{
	if (nd2_tick_record_count_offset) {
		unsigned v = nd2_tick_record_count;
		nd2_chunk[nd2_tick_record_count_offset + 0] = (unsigned char)v;
		nd2_chunk[nd2_tick_record_count_offset + 1] = (unsigned char)(v >> 8);
		nd2_chunk[nd2_tick_record_count_offset + 2] = (unsigned char)(v >> 16);
		nd2_chunk[nd2_tick_record_count_offset + 3] = (unsigned char)(v >> 24);
	}
	nd2_tick_record_count_offset = 0;
	nd2_tick_record_count = 0;
}

static void nd2_begin_tick(void)
{
	unsigned char payload[12] = { 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	payload[4] = (unsigned char)nd2_rec_dt; payload[5] = (unsigned char)(nd2_rec_dt >> 8); payload[6] = (unsigned char)(nd2_rec_dt >> 16); payload[7] = (unsigned char)(nd2_rec_dt >> 24);
	nd2_put(ND2_RECORD_TICK); nd2_put(sizeof(payload));
	nd2_tick_record_count_offset = nd2_chunk_len + 8;
	nd2_mem(payload, sizeof(payload));
}

int newdemo2_is_file(const char *filename) { size_t n = filename ? strlen(filename) : 0; return n >= 5 && !strcmp(filename+n-5, ".dem2"); }
void newdemo2_start_recording(int is_autorecord)
{
	(void)is_autorecord; PHYSFS_mkdir(DEMO_DIR); nd2_file = PHYSFSX_openWriteBuffered(DEMO_DIR "tmpdemo.dem2");
	if (!nd2_file) { Newdemo_state = ND_STATE_NORMAL; return; }
	nd2_recorded_game_mode = Game_mode & ~GM_OBSERVER;
	nd2_player_time_level_offset = (fix64)Players[Player_num].time_level - GameTime64;
	nd2_player_time_total_offset = (fix64)Players[Player_num].time_total - GameTime64;
	nd2_player_time_offsets_valid = 1;
	{
		const char magic[8] = ND2_MAGIC;
		unsigned char pad = 0;
		PHYSFS_write(nd2_file, magic, 1, 8);
		nd2_u16(ND2_VERSION);
		nd2_u16(ND2_HEADER_SIZE);
		nd2_u32(0);
		PHYSFS_write(nd2_file, "dxx-redux", 1, 10);
		PHYSFS_write(nd2_file, &pad, 1, 1);
		PHYSFS_write(nd2_file, "D", 1, 1);
		nd2_u32(60);
		nd2_u32((unsigned)Current_level_num);
		nd2_u64(60);
		nd2_u64(0);
		nd2_u64(0);
		PHYSFS_write(nd2_file, "META", 1, 4);
		{
			const char *mission_name = Current_mission ? Current_mission->filename : "";
			const unsigned mission_name_len = (unsigned)strlen(mission_name) + 1;
		nd2_u32(sizeof(nd2_metadata_prefix) + 4 + 4 + 4 + mission_name_len + 20);
		}
		PHYSFS_write(nd2_file, nd2_metadata_prefix, 1, sizeof(nd2_metadata_prefix));
		PHYSFS_write(nd2_file, nd2_metadata_magic, 1, sizeof(nd2_metadata_magic));
		nd2_u32((unsigned)Current_level_num);
	{
		const char *mission_name = Current_mission ? Current_mission->filename : "";
		const unsigned mission_name_len = (unsigned)strlen(mission_name) + 1;
		nd2_u32(mission_name_len);
		PHYSFS_write(nd2_file, mission_name, 1, mission_name_len);
	}
	nd2_u32((unsigned)nd2_recorded_game_mode);
	nd2_u64((PHYSFS_uint64)nd2_player_time_level_offset);
	nd2_u64((PHYSFS_uint64)nd2_player_time_total_offset);
	}
	nd2_tick = nd2_chunk_start = 0; nd2_chunk_len = 0; nd2_chunk_flags = 0; nd2_tick_record_count_offset = 0; nd2_tick_record_count = 0; nd2_index_count = 0; nd2_previous_ai_valid = 0; Newdemo_state = ND_STATE_RECORDING; Newdemo_is_autorecord = is_autorecord; newdemo2_record_start_demo();
}
void newdemo2_record_start_demo(void) { nd2_last_bounty = -2; nd2_i(ND2_RECORD_START_DEMO, Current_level_num); nd2_keyframe(); nd2_snapshot_current(); nd2_snapshot_world(); }
/* nd2_rec_dt: FrameTime of the frame being recorded; written in the tick so playback keeps the recorded speed */
void newdemo2_record_start_frame(fix t)
{
	if (t > 0) nd2_rec_dt = t;
	nd2_finish_tick();
	nd2_tick++;
	if (nd2_tick - nd2_chunk_start >= ND2_CHUNK_TICKS) {
		nd2_flush();
		nd2_keyframe();
		nd2_snapshot_current();
		nd2_snapshot_world();
		nd2_last_bounty = -2;
	}
	nd2_begin_tick();
	if ((Game_mode & GM_BOUNTY) && Bounty_target != nd2_last_bounty) {
		nd2_last_bounty = Bounty_target;
		nd2_i(ND2_RECORD_BOUNTY_TARGET, Bounty_target);
	}
	size_t old_len = nd2_chunk_len;
	nd2_record_deltas();
	old_len = nd2_chunk_len;
	nd2_record_world_deltas();
}
void newdemo2_stop_recording(int manual, bool show_filename_ui)
{
	(void)manual;
	
	if (!nd2_file) return;
	nd2_finish_tick();
	nd2_flush();
	nd2_index_offset = PHYSFS_tell(nd2_file);
	PHYSFS_write(nd2_file,"INDX",1,4);
	nd2_u32((unsigned)nd2_index_count);
	for (size_t i=0;i<nd2_index_count;i++) {
		nd2_u64(nd2_index[i].tick);
		nd2_u64(nd2_index[i].offset);
	}

	nd2_footer_offset = PHYSFS_tell(nd2_file);
	PHYSFS_write(nd2_file,"D2END",1,5);
	nd2_u64(nd2_index_offset);
	nd2_u64(nd2_footer_offset);
	PHYSFS_seek(nd2_file,36);
	nd2_u64(60);
	nd2_u64(nd2_index_offset);
	nd2_u64(nd2_footer_offset);
	PHYSFS_close(nd2_file);
	nd2_file = NULL;
	free(nd2_chunk);
	nd2_chunk = NULL;
	nd2_chunk_cap = 0; // else the next recording thinks the freed buffer is still allocated and writes to NULL
	free(nd2_index);
	nd2_index = NULL;
	nd2_index_cap = 0;
	free(nd2_previous_objects);
	nd2_previous_objects = NULL;
	free(nd2_previous_players);
	nd2_previous_players = NULL;
	nd2_free_world_snapshot();
	nd2_previous_valid = 0;
	nd2_player_time_offsets_valid = 0;
	Newdemo_state = ND_STATE_NORMAL;
	Newdemo_is_autorecord = 0;

	char demo_name[PATH_MAX] = "";
	char filename[PATH_MAX] = "";

	if (!Current_mission)
		return;
	newdemo_get_default_filename(demo_name, sizeof(demo_name));
	if (show_filename_ui && !newdemo_prompt_filename(demo_name, sizeof(demo_name)))
		return;
	sprintf_s(filename, sizeof(filename), DEMO_DIR "%s.dem2", demo_name);
	PHYSFS_delete(filename);
	PHYSFSX_rename(DEMO_DIR "tmpdemo.dem2", filename);
}

static size_t nd2_cached_chunk = (size_t)-1;   /* the chunk held in nd2_play_chunk (a seek back to the same one needs no re-read) */
static int nd2_seeking;                       /* a seek is loading a keyframe: skip the full-state hash check */

static int nd2_load_chunk(size_t index)
{
	unsigned char header[8]; unsigned tick_count, flags, raw_size, compressed_size;
	if (index == nd2_cached_chunk && nd2_play_chunk) { nd2_play_index = index; return 1; }
	nd2_cached_chunk = (size_t)-1;
	if (index >= nd2_index_count || !PHYSFS_seek(nd2_file, nd2_index[index].offset)) return 0;
	if (!nd2_read(header, 8) || !nd2_r32(&tick_count) || !nd2_r32(&flags) || !nd2_r32(&raw_size) || !nd2_r32(&compressed_size)) return 0;
	if (raw_size > 64 * 1024 * 1024 || compressed_size > 64 * 1024 * 1024) return 0;
	free(nd2_play_chunk); nd2_play_chunk = malloc(raw_size ? raw_size : 1);
	if (!nd2_play_chunk) return 0;
	if (flags & ND2_CHUNK_ZSTD) {
		void *compressed = malloc(compressed_size ? compressed_size : 1); size_t result;
		if (!compressed || !nd2_read(compressed, compressed_size)) { free(compressed); return 0; }
		result = ZSTD_decompress(nd2_play_chunk, raw_size, compressed, compressed_size); free(compressed);
		if (ZSTD_isError(result) || result != raw_size) return 0;
	} else if (compressed_size != raw_size || !nd2_read(nd2_play_chunk, raw_size)) return 0;
	nd2_play_chunk_size = raw_size; nd2_play_index = index; nd2_cached_chunk = index;
	if (nd2_index[index].tick + tick_count > nd2_play_end_tick) nd2_play_end_tick = nd2_index[index].tick + tick_count;
	(void)flags;
	return 1;
}

void newdemo2_set_playback_skip_level_load(int skip) { nd2_skip_mission_level_load = skip; }

static int nd2_read_metadata(unsigned metadata_size)
{
	unsigned char prefix[sizeof(nd2_metadata_prefix)];
	unsigned char magic[4];
	unsigned level_num;
	unsigned mission_name_len;
	PHYSFS_uint64 u64;
	memset(nd2_metadata_mission, 0, sizeof(nd2_metadata_mission));
	nd2_metadata_has_mission_level = 0;
	nd2_metadata_game_mode_valid = 0;
	if (!nd2_read(prefix, sizeof(prefix)) || memcmp(prefix, nd2_metadata_prefix, sizeof(prefix)) ||
		!nd2_read(magic, sizeof(magic)) || memcmp(magic, nd2_metadata_magic, sizeof(magic)))
		return 0;
	if (metadata_size == sizeof(nd2_metadata_prefix) + 4 + 20) {
		if (!nd2_r64(&u64) || !nd2_r64(&u64) || !nd2_r32((unsigned *)&nd2_metadata_game_mode))
			return 0;
		nd2_player_time_level_offset = (fix64)u64;
		nd2_player_time_total_offset = (fix64)u64;
		nd2_metadata_game_mode_valid = 1;
		nd2_player_time_offsets_valid = 1;
		return 1;
	}
	if (!nd2_r32(&level_num) || !nd2_r32(&mission_name_len) || !mission_name_len || mission_name_len > sizeof(nd2_metadata_mission) ||
		metadata_size != sizeof(nd2_metadata_prefix) + 4 + 4 + 4 + mission_name_len + 20 ||
		!nd2_read(nd2_metadata_mission, mission_name_len) ||
		!nd2_r32((unsigned *)&nd2_metadata_game_mode) ||
		!nd2_r64(&u64))
		return 0;
	nd2_metadata_level_num = (int)level_num;
	nd2_metadata_has_mission_level = 1;
	nd2_metadata_game_mode_valid = 1;
	nd2_player_time_level_offset = (fix64)u64;
	if (!nd2_r64(&u64))
		return 0;
	nd2_player_time_total_offset = (fix64)u64;
	nd2_player_time_offsets_valid = 1;
	return 1;
}

static int nd2_interp_valid; /* playback smoothing state, see nd2_interp_* below: a keyframe load is a jump */
static int nd2_load_keyframe(size_t index)
{
	nd2_interp_valid = 0;
	size_t p = 0; unsigned type, len; uint64_t tick;
	if (!nd2_load_chunk(index)) return 0;
	while (p < nd2_play_chunk_size) {
		size_t start = p;
		type = 0; len = 0;
		for (unsigned shift = 0; p < nd2_play_chunk_size && shift < 32; shift += 7) { unsigned char c = nd2_play_chunk[p++]; type |= (unsigned)(c & 127) << shift; if (!(c & 128)) break; }
		for (unsigned shift = 0; p < nd2_play_chunk_size && shift < 32; shift += 7) { unsigned char c = nd2_play_chunk[p++]; len |= (unsigned)(c & 127) << shift; if (!(c & 128)) break; }
		if (p > nd2_play_chunk_size || len > nd2_play_chunk_size - p) return 0;
		if (type == ND2_RECORD_KEYFRAME) {
			if (!nd2_state_decode_current(nd2_play_chunk + p, len, &tick)) return 0;
			nd2_tick = tick;
			nd2_play_offset = p + len;
			if (!nd2_verify_keyframe_hash(&nd2_play_offset))
				return 0;
			nd2_apply_player_time_offsets();
			return 1;
		}
		p += len;
		if (p <= start) return 0;
	}
	return 0;
}

static int nd2_next_varint(size_t *offset, unsigned *value)
{
	unsigned shift;
	*value = 0;
	for (shift = 0; shift < 32 && *offset < nd2_play_chunk_size; shift += 7) {
		unsigned char c = nd2_play_chunk[(*offset)++];
		*value |= (unsigned)(c & 127) << shift;
		if (!(c & 128)) return 1;
	}
	return 0;
}

static int nd2_verify_keyframe_hash(size_t *offset)
{
	size_t p = *offset; unsigned type, length; PHYSFS_uint64 expected, actual; nd2_state_buffer state;
	if (!nd2_next_varint(&p, &type) || !nd2_next_varint(&p, &length)) return 0;
	if (type != ND2_RECORD_STATE_HASH || length != 8 || length > nd2_play_chunk_size - p) return 0;
	if (nd2_seeking) { *offset = p + length; return 1; }   /* seeking (rewind, skips): the integrity check costs a full state encode each time */
	expected = 0;
	for (unsigned i = 0; i != 8; ++i) expected |= (PHYSFS_uint64)nd2_play_chunk[p + i] << (i * 8);
	nd2_state_buffer_init(&state);
	if (!nd2_state_encode_current(&state, nd2_tick)) { nd2_state_buffer_free(&state); return 0; }
	actual = nd2_state_hash(state.data, state.size);
	nd2_state_buffer_free(&state);
	if (actual != expected) { fprintf(stderr, "DEM2 keyframe hash mismatch: expected %llx, got %llx\n", (unsigned long long)expected, (unsigned long long)actual); return 0; }
	*offset = p + length;
	return 1;
}

static unsigned nd2_u32_at(const unsigned char *p)
{
	return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}

static unsigned short nd2_u16_at(const unsigned char *p)
{
	return (unsigned short)p[0] | ((unsigned short)p[1] << 8);
}

static int nd2_apply_record(unsigned type, const unsigned char *payload, unsigned length)
{
	object decoded_object;
	player decoded_player;
	unsigned slot;
	int soundno, angle, volume;
	if (type == ND2_RECORD_BOUNTY_TARGET) {
		if (length != 4) return 0;
		Bounty_target = (int)nd2_u32_at(payload);
		return 1;
	}
	if (type == ND2_RECORD_CENTER_COUNTS_UPDATE) {
		if (length != 20) return 0;
		Num_walls = (int)nd2_u32_at(payload); Num_open_doors = (int)nd2_u32_at(payload + 4);
		Num_triggers = (int)nd2_u32_at(payload + 8); Num_robot_centers = (int)nd2_u32_at(payload + 12);
		Num_fuelcenters = (int)nd2_u32_at(payload + 16);
		return Num_walls >= 0 && Num_walls <= MAX_WALLS && Num_open_doors >= 0 && Num_open_doors <= MAX_DOORS &&
			Num_triggers >= 0 && Num_triggers <= MAX_TRIGGERS && Num_robot_centers >= 0 && Num_robot_centers <= MAX_ROBOT_CENTERS &&
			Num_fuelcenters >= 0 && Num_fuelcenters <= MAX_NUM_FUELCENS;
	}
	if (type >= ND2_RECORD_WALL_UPDATE && type <= ND2_RECORD_MORPH_UPDATE) {
		if (length < 8 || nd2_u32_at(payload + 4) != length - 8) return 0;
		slot = nd2_u32_at(payload);
		if (type == ND2_RECORD_WALL_UPDATE) return slot < MAX_WALLS && nd2_state_decode_wall(payload + 8, length - 8, &Walls[slot]);
		if (type == ND2_RECORD_ACTIVE_DOOR_UPDATE) return slot < MAX_DOORS && nd2_state_decode_active_door(payload + 8, length - 8, &ActiveDoors[slot]);
		if (type == ND2_RECORD_TRIGGER_UPDATE) return slot < MAX_TRIGGERS && nd2_state_decode_trigger(payload + 8, length - 8, &Triggers[slot]);
		if (type == ND2_RECORD_MATCEN_UPDATE) return slot < MAX_ROBOT_CENTERS && nd2_state_decode_matcen(payload + 8, length - 8, &RobotCenters[slot]);
		if (type == ND2_RECORD_FUELCEN_UPDATE) return slot < MAX_NUM_FUELCENS && nd2_state_decode_fuelcen(payload + 8, length - 8, &Station[slot]);
		if (type == ND2_RECORD_AI_LOCAL_UPDATE) return slot < MAX_OBJECTS && nd2_state_decode_ai_local(payload + 8, length - 8, &Ai_local_info[slot], &Ai_local_info[slot]);
		return slot < MAX_MORPH_OBJECTS && nd2_state_decode_morph(payload + 8, length - 8, &morph_objects[slot]);
	}
	if (type == ND2_RECORD_MUZZLE_UPDATE)
		return nd2_state_decode_muzzle(payload, length, &Muzzle_queue_index, Muzzle_data, MUZZLE_QUEUE_MAX);
	if (type == ND2_RECORD_OBJECT_CREATE || type == ND2_RECORD_OBJECT_UPDATE) {
		if (length < 4 || (slot = nd2_u32_at(payload)) >= MAX_OBJECTS ||
			!nd2_state_decode_object(payload + 4, length - 4, &decoded_object,
				type == ND2_RECORD_OBJECT_UPDATE ? &Objects[slot] : NULL)) return 0;
		if (type == ND2_RECORD_OBJECT_UPDATE) {
			if (decoded_object.segnum != Objects[slot].segnum)
				obj_relink(slot, decoded_object.segnum);
		} else
			obj_link(slot, decoded_object.segnum);
		decoded_object.prev = Objects[slot].prev;
		decoded_object.next = Objects[slot].next;
		Objects[slot] = decoded_object;
		if ((int)slot > Highest_object_index) Highest_object_index = (int)slot;
		return 1;
	}
	if (type == ND2_RECORD_OBJECT_DESTROY) {
		if (length != 8 || (slot = nd2_u32_at(payload)) >= MAX_OBJECTS) return 0;
		if (Objects[slot].type != OBJ_NONE && Objects[slot].signature == (int)nd2_u32_at(payload + 4)) {
			obj_unlink(slot);
			memset(&Objects[slot], 0, sizeof(Objects[slot]));
			Objects[slot].type = OBJ_NONE;
			Objects[slot].signature = -1;
			Objects[slot].segnum = Objects[slot].prev = Objects[slot].next = -1;
		}
		return 1;
	}
	if (type == ND2_RECORD_OBJECT_VCLIP_FRAME) {
		if (length != 3 || (slot = nd2_u16_at(payload)) >= MAX_OBJECTS) return 0;
		if (RTYPE_IS_VCLIP(Objects[slot].render_type))
			Objects[slot].rtype.vclip_info.framenum = payload[2];
		return 1;
	}
	if (type == ND2_RECORD_OBJECT_POS_VEL) {
		if (length != 28 || (slot = nd2_u32_at(payload)) >= MAX_OBJECTS) return 0;
		if (Objects[slot].movement_type == MT_PHYSICS) {
			Objects[slot].pos.x = nd2_u32_at(payload + 4);
			Objects[slot].pos.y = nd2_u32_at(payload + 8);
			Objects[slot].pos.z = nd2_u32_at(payload + 12);
			Objects[slot].mtype.phys_info.velocity.x = nd2_u32_at(payload + 16);
			Objects[slot].mtype.phys_info.velocity.y = nd2_u32_at(payload + 20);
			Objects[slot].mtype.phys_info.velocity.z = nd2_u32_at(payload + 24);
		}
		return 1;
	}
	if (type == ND2_RECORD_PLAYER_UPDATE) {
		if (length < 1 || payload[0] >= MAX_PLAYERS ||
			!nd2_state_decode_player(payload + 1, length - 1, &decoded_player, &Players[payload[0]])) return 0;
		Players[payload[0]] = decoded_player;
		return 1;
	}
	if (type == ND2_RECORD_HUD_MESSAGE) {
		char hud_msg[HUD_MESSAGE_LENGTH];

		if (!length || length > sizeof(hud_msg)) return 0;
		memcpy(hud_msg, payload, length);
		hud_msg[sizeof(hud_msg) - 1] = 0;
		HUD_init_message_literal(HM_DEFAULT, hud_msg);
		return 1;
	}
	if (type == ND2_RECORD_PALETTE_EFFECT) {
		short r, g, b;

		if (length != 6) return 0;
		r = (short)nd2_u16_at(payload);
		g = (short)nd2_u16_at(payload + 2);
		b = (short)nd2_u16_at(payload + 4);
		PALETTE_FLASH_SET(r, g, b);
		return 1;
	}
	if (type == ND2_RECORD_SOUND) {
		if (length != 4) return 0;
		soundno = (int)nd2_u32_at(payload);
		digi_play_sample(soundno, F1_0);
		return 1;
	}
	if (type == ND2_RECORD_SOUND_ONCE) {
		if (length != 4) return 0;
		soundno = (int)nd2_u32_at(payload);
		digi_play_sample_once(soundno, F1_0);
		return 1;
	}
	if (type == ND2_RECORD_SOUND_3D || type == ND2_RECORD_SOUND_3D_ONCE) {
		if (length != 12 && length != 8) return 0; // 8: demos recorded before the volume was written
		soundno = (int)nd2_u32_at(payload);
		angle = (int)nd2_u32_at(payload + 4);
		volume = length == 12 ? (int)nd2_u32_at(payload + 8) : F1_0;
		digi_play_sample_3d(soundno, angle, volume, type == ND2_RECORD_SOUND_3D_ONCE);
		return 1;
	}
	if (type == ND2_RECORD_SOUND_AT) {
		vms_vector spos;
		if (length != 28) return 0;
		spos.x = (fix)nd2_u32_at(payload + 8); spos.y = (fix)nd2_u32_at(payload + 12); spos.z = (fix)nd2_u32_at(payload + 16);
		digi_play_sound_at((int)nd2_u32_at(payload), (short)(int)nd2_u32_at(payload + 4), &spos, (fix)nd2_u32_at(payload + 20), (fix)nd2_u32_at(payload + 24));
		return 1;
	}
	if (type == ND2_RECORD_LINK_SOUND) {
		int objnum;

		if (length != 8 && length != 24) return 0;
		soundno = (int)nd2_u32_at(payload);
		objnum = newdemo_v1_find_object((int)nd2_u32_at(payload + 4));
		if (objnum > -1) {
			int max_volume = F1_0;
			int max_distance = F1_0 * 256;
			int loop_start = -1;
			int loop_end = -1;

			if (length == 24) {
				max_volume = (int)nd2_u32_at(payload + 8);
				max_distance = (int)nd2_u32_at(payload + 12);
				loop_start = (int)nd2_u32_at(payload + 16);
				loop_end = (int)nd2_u32_at(payload + 20);
			}
			digi_link_sound_to_object3(soundno, objnum, 1, max_volume, max_distance, loop_start, loop_end);
		}
		return 1;
	}
	if (type == ND2_RECORD_KILL_SOUND_LINKED) {
		int objnum;

		if (length != 4) return 0;
		objnum = newdemo_v1_find_object((int)nd2_u32_at(payload));
		if (objnum > -1)
			digi_kill_sound_linked_to_object(objnum);
		return 1;
	}
	return 1;
}

static fix nd2_auto_obs_time; static int nd2_auto_obs_done; /* a multiplayer demo switches itself to player 1 after a couple of seconds */
static fix nd2_pb_dt, nd2_pb_acc; /* recorded duration of the tick just read (0 = demo from before it was stored); time owed to playback */
static int nd2_consume_tick(void)
{
	unsigned type, length, count;
	size_t offset = nd2_play_offset;
	/* Records written before the first tick of a chunk (events fired between the keyframe
	 * and the first frame) sit outside any tick: apply them and carry on to the tick. */
	for (;;) {
		size_t at = offset;
		if (!nd2_next_varint(&offset, &type) || !nd2_next_varint(&offset, &length) ||
			length > nd2_play_chunk_size - offset) return 0;
		if (type == ND2_RECORD_TICK) break;
		if (type == ND2_RECORD_KEYFRAME || !nd2_apply_record(type, nd2_play_chunk + offset, length)) return 0;
		offset += length;
		(void)at;
	}
	if (length != 12) return 0;
	nd2_pb_dt = (fix)((unsigned)nd2_play_chunk[offset + 4] | ((unsigned)nd2_play_chunk[offset + 5] << 8) | ((unsigned)nd2_play_chunk[offset + 6] << 16) | ((unsigned)nd2_play_chunk[offset + 7] << 24));
	/* The first eight bytes are the encoded tick delta.  The engine advances
	 * one simulation frame at a time; validate the envelope without trusting
	 * its count to overrun the chunk. */
	count = (unsigned)nd2_play_chunk[offset + 8] |
		((unsigned)nd2_play_chunk[offset + 9] << 8) |
		((unsigned)nd2_play_chunk[offset + 10] << 16) |
		((unsigned)nd2_play_chunk[offset + 11] << 24);
	offset += length;
	while (count--) {
		unsigned record_type, record_length;
		if (!nd2_next_varint(&offset, &record_type) || !nd2_next_varint(&offset, &record_length) ||
			record_length > nd2_play_chunk_size - offset ||
			!nd2_apply_record(record_type, nd2_play_chunk + offset, record_length)) return 0;
		offset += record_length;
	}
	nd2_play_offset = offset;
	return 1;
}

void newdemo2_start_playback(char *filename)
{
	char path[PATH_MAX]; unsigned char magic[8], metadata_magic[4], index_magic[4], footer_magic[5]; unsigned short version, header_size; PHYSFS_uint64 metadata_offset, index_offset, footer_offset, file_length; unsigned metadata_size, count;
	if (!filename) return;
	nd2_loaded_mission_level = 0;
	snprintf(path,sizeof(path),DEMO_DIR "%s",filename); nd2_file=PHYSFSX_openReadBuffered(path);
	if (!nd2_file || PHYSFS_read(nd2_file,magic,1,8)!=8 || memcmp(magic,ND2_MAGIC,8)) { if(nd2_file) PHYSFS_close(nd2_file); nd2_file=NULL; return; }
	nd2_player_time_offsets_valid = 0;
	file_length = (PHYSFS_uint64)PHYSFS_fileLength(nd2_file);
	if (file_length < ND2_HEADER_SIZE || !PHYSFS_seek(nd2_file, 8) || !nd2_r16(&version) || !nd2_r16(&header_size) || (version != 5 && version != ND2_VERSION) || header_size != ND2_HEADER_SIZE ||
		!PHYSFS_seek(nd2_file, 36) || !nd2_r64(&metadata_offset) || !nd2_r64(&index_offset) || !nd2_r64(&footer_offset) ||
		metadata_offset < ND2_HEADER_SIZE || metadata_offset >= file_length || index_offset <= metadata_offset || index_offset >= file_length || footer_offset <= index_offset || footer_offset + 21 > file_length ||
		!PHYSFS_seek(nd2_file, metadata_offset) || !nd2_read(metadata_magic,4) || memcmp(metadata_magic,"META",4) || !nd2_r32(&metadata_size) || metadata_size > file_length - PHYSFS_tell(nd2_file) ||
		!nd2_read_metadata(metadata_size)) { goto fail; }
	if (!nd2_skip_mission_level_load && nd2_metadata_has_mission_level) {
		if (!load_mission_by_name(nd2_metadata_mission))
			{ goto fail; }
		nd2_loaded_mission_level = 1;
		LoadLevel(nd2_metadata_level_num, 1);
		if (Current_level_num != nd2_metadata_level_num)
			{ goto fail; }
	}
	if (nd2_metadata_game_mode_valid)
		nd2_recorded_game_mode = nd2_metadata_game_mode & ~GM_OBSERVER;
	else
		nd2_recorded_game_mode = Game_mode & ~GM_OBSERVER;
	nd2_preplayback_game_mode = Game_mode;
	nd2_preplayback_observer_mode = Game_mode & GM_OBSERVER;
	nd2_preplayback_current_obs_player = Current_obs_player;
	nd2_preplayback_obs_at_distance = Obs_at_distance;
	Game_mode = nd2_recorded_game_mode;
	Newdemo_game_mode = nd2_recorded_game_mode;
	Newdemo_state = ND_STATE_PLAYBACK;
	Newdemo_vcr_state = ND_STATE_PLAYBACK;
	HUD_clear_messages();
	if (!Game_wind)
		hide_menus();
	if (!PHYSFS_seek(nd2_file, index_offset) || !nd2_read(index_magic,4) || memcmp(index_magic,"INDX",4) || !nd2_r32(&count) || !count || count > 1000000) { goto fail; }
	free(nd2_index); nd2_index = calloc(count, sizeof(*nd2_index)); if (!nd2_index) { goto fail; }
	nd2_index_count = count;
	for (size_t i=0; i<count; ++i) if (!nd2_r64(&nd2_index[i].tick) || !nd2_r64(&nd2_index[i].offset)) { goto fail; }
	if (!PHYSFS_seek(nd2_file, footer_offset) || !nd2_read(footer_magic,5) || memcmp(footer_magic,"D2END",5)) { goto fail; }
	nd2_play_end_tick = 0; nd2_tick = 0; nd2_play_offset = 0; nd2_pb_acc = 0; nd2_pb_dt = 0; nd2_auto_obs_time = 0; nd2_auto_obs_done = 0;
	if (!nd2_load_chunk(count - 1) || !nd2_load_keyframe(0)) { goto fail; }
	if (!Game_wind && grd_curscreen)
		Game_wind = game_setup();
	if (!Game_wind && grd_curscreen)
		{ goto fail; }
	nd2_capture_authoritative_camera();
	nd2_observer_playback_active = 0;
	nd2_observer_free_camera = 0;
	nd2_observer_target_player = OBSERVER_PLAYER_ID;
	return;
fail:
	if (nd2_loaded_mission_level)
		free_mission();
	nd2_loaded_mission_level = 0;
	Newdemo_state = ND_STATE_NORMAL;
	Newdemo_vcr_state = ND_STATE_NORMAL;
	Game_mode = nd2_preplayback_game_mode;
	Newdemo_game_mode = nd2_recorded_game_mode;
	Current_obs_player = nd2_preplayback_current_obs_player;
	Obs_at_distance = nd2_preplayback_obs_at_distance;
	if (nd2_file) PHYSFS_close(nd2_file); nd2_file=NULL; free(nd2_index); nd2_index=NULL; nd2_index_count=0;
	free(nd2_play_chunk); nd2_play_chunk=NULL; nd2_play_chunk_size=0; nd2_cached_chunk=(size_t)-1;
	nd2_player_time_offsets_valid = 0;
}
void newdemo2_stop_playback(void)
{
	if (nd2_file) { PHYSFS_close(nd2_file); nd2_file=NULL; }
	free(nd2_play_chunk); nd2_play_chunk=NULL; nd2_play_chunk_size=0; nd2_cached_chunk=(size_t)-1; nd2_play_offset=0;
	free(nd2_index); nd2_index=NULL; nd2_index_count=0;
	nd2_player_time_offsets_valid=0;
	nd2_loaded_mission_level=0;
	nd2_observer_playback_active=0;
	nd2_restore_authoritative_camera();
	Game_mode = nd2_preplayback_game_mode;
	Newdemo_game_mode = nd2_recorded_game_mode;
	Current_obs_player = nd2_preplayback_current_obs_player;
	Obs_at_distance = nd2_preplayback_obs_at_distance;
	Newdemo_state=ND_STATE_NORMAL;
	Newdemo_vcr_state=ND_STATE_NORMAL;
}

void newdemo2_stop_playback_to_menu(void)
{
	newdemo2_stop_playback();
	Newdemo_game_mode = Game_mode = GM_GAME_OVER;
	if (Game_wind)
		window_close(Game_wind);
}
/* Playback smoothing, the same idea as the live remote-ship smoothing (multi.c): objects are drawn between the last
 * recorded frame and the current one, over the time the current frame lasted, so a demo recorded at a low frame rate
 * does not step when played on a faster machine. Nothing is extrapolated. Frames are deltas, so the exact recorded
 * positions are put back before the next frame is read. Only ships, robots and shots, and only when the object is in
 * both frames, in the same segment, and did not jump. */
typedef struct nd2_snap {
	unsigned char valid, type;
	short segnum;
	int signature;
	vms_vector pos;
	vms_matrix orient;
} nd2_snap;
static nd2_snap nd2_snap_prev[MAX_OBJECTS], nd2_snap_cur[MAX_OBJECTS];
static int nd2_interp_valid; /* nd2_snap_cur holds the exact recorded state that Objects[] had after the last frame read */

static int nd2_interp_kind(const object *o)
{
	return o->type == OBJ_PLAYER || o->type == OBJ_GHOST || o->type == OBJ_ROBOT || o->type == OBJ_WEAPON;
}

static void nd2_interp_take(nd2_snap *dst)
{
	int i;
	for (i = 0; i < MAX_OBJECTS; i++) {
		dst[i].valid = 0;
		if (i <= Highest_object_index && Objects[i].type != OBJ_NONE && nd2_interp_kind(&Objects[i])) {
			dst[i].valid = 1;
			dst[i].type = Objects[i].type;
			dst[i].segnum = Objects[i].segnum;
			dst[i].signature = Objects[i].signature;
			dst[i].pos = Objects[i].pos;
			dst[i].orient = Objects[i].orient;
		}
	}
}

/* Put the exact recorded positions back (before reading the next frame). */
static void nd2_interp_restore(void)
{
	int i;
	if (!nd2_interp_valid)
		return;
	for (i = 0; i <= Highest_object_index && i < MAX_OBJECTS; i++) {
		if (nd2_snap_cur[i].valid && Objects[i].type == nd2_snap_cur[i].type && Objects[i].signature == nd2_snap_cur[i].signature) {
			Objects[i].pos = nd2_snap_cur[i].pos;
			Objects[i].orient = nd2_snap_cur[i].orient;
		}
	}
}

/* The frame just read is now the current one; the one before it becomes the previous. A keyframe (seek, first frame)
 * is a jump: previous = current, so nothing is blended across it. */
static void nd2_interp_advance(int jump)
{
	if (!jump && nd2_interp_valid)
		memcpy(nd2_snap_prev, nd2_snap_cur, sizeof(nd2_snap_prev));
	nd2_interp_take(nd2_snap_cur);
	if (jump || !nd2_interp_valid)
		memcpy(nd2_snap_prev, nd2_snap_cur, sizeof(nd2_snap_prev));
	nd2_interp_valid = 1;
}

/* Blend prev -> cur by how far into the current frame we are (f 0..F1_0), for drawing. */
static void nd2_interp_blend(fix f)
{
	int i;
	if (!nd2_interp_valid || f <= 0)
		return;
	if (f > F1_0)
		f = F1_0;
	for (i = 0; i <= Highest_object_index && i < MAX_OBJECTS; i++) {
		const nd2_snap *a = &nd2_snap_prev[i], *b = &nd2_snap_cur[i];
		vms_vector d, fvec, rvec, tmp;
		vms_matrix m;
		if (!a->valid || !b->valid || a->type != b->type || a->signature != b->signature || a->segnum != b->segnum)
			continue;
		if (Objects[i].type != b->type || Objects[i].signature != b->signature)
			continue;
		vm_vec_sub(&d, &b->pos, &a->pos);
		if (vm_vec_mag_quick(&d) > F1_0 * 40)
			continue; /* a teleport or respawn, not a move */
		vm_vec_scale(&d, f);
		vm_vec_add(&Objects[i].pos, &a->pos, &d);
		fvec = a->orient.fvec;
		vm_vec_scale(&fvec, F1_0 - f);
		tmp = b->orient.fvec;
		vm_vec_scale(&tmp, f);
		vm_vec_add2(&fvec, &tmp);
		if (vm_vec_normalize_quick(&fvec) > F1_0 / 256) {
			rvec = a->orient.rvec;
			vm_vec_scale(&rvec, F1_0 - f);
			tmp = b->orient.rvec;
			vm_vec_scale(&tmp, f);
			vm_vec_add2(&rvec, &tmp);
			vm_vec_normalize_quick(&rvec);
			vm_vector_2_matrix(&m, &fvec, NULL, &rvec);
			Objects[i].orient = m;
		}
	}
}

// One recorded tick forward, the same way playback takes it (a keyframe when the tick reaches one, else
// the tick's records). 0 at the end of the demo or on a bad read.
static int nd2_step_one(int *at_end)
{
	++nd2_tick;
	if (nd2_play_index + 1 < nd2_index_count && nd2_tick >= nd2_index[nd2_play_index + 1].tick) {
		if (!nd2_load_keyframe(++nd2_play_index)) { *at_end = 0; return 0; }
		nd2_interp_advance(1);
	} else if (!nd2_consume_tick()) {
		--nd2_tick;
		*at_end = 1;
		return 0;
	} else {
		nd2_apply_player_time_offsets();
		nd2_interp_advance(0);
	}
	return 1;
}

// The demo reached its end: stay on the last picture, paused, so it can be played back or rewound.
// (It used to leave for the menu here.)
static void nd2_hold_at_end(void)
{
	if (Newdemo_vcr_state != ND_STATE_PAUSED)
		HUD_init_message_literal(HM_DEFAULT, "End of demo. Rewind or tap Left to go back, Esc to leave.");
	Newdemo_vcr_state = ND_STATE_PAUSED;
	nd2_pb_acc = 0;
}

// Jump to a tick: the keyframe before it, then the ticks up to it. Rewinding works this way.
static int nd2_seek_tick(unsigned long long target)
{
	size_t k = 0, i;
	int at_end = 0;
	for (i = 0; i < nd2_index_count; i++)
		if (nd2_index[i].tick <= target)
			k = i;
		else
			break;
	nd2_restore_authoritative_camera();
	nd2_seeking = 1;
	if (!nd2_load_keyframe(k)) {
		nd2_seeking = 0;
		return 0;
	}
	nd2_seeking = 0;
	nd2_play_index = k;
	nd2_tick = nd2_index[k].tick;
	nd2_interp_advance(1);
	while (nd2_tick < target)
		if (!nd2_step_one(&at_end))
			break;
	nd2_pb_acc = 0;
	return 1;
}

int Newdemo_skip_secs = 5;
static int nd2_ff_mult = 1, nd2_ff_was_paused;
static fix nd2_rw_acc;                            /* rewind: recorded time owed to the next step back */                       /* fast forward: times the playback speed this frame */
static int nd2_last_stable = ND_STATE_PLAYBACK;   // playing or paused, to go back to after a skip

// ticks in Newdemo_skip_secs of the demo's own speed
static unsigned long long nd2_skip_ticks(void)
{
	unsigned long long n = nd2_pb_dt > 0 ? (unsigned long long)(((fix64)Newdemo_skip_secs * F1_0) / nd2_pb_dt) : 300;
	return n < 1 ? 1 : n;
}

void newdemo2_playback_one_frame(void)
{
	if (Newdemo_state == ND_STATE_PLAYBACK) {
		int steps = 0, advance = 1, at_end = 0;
		if (!nd2_ff_was_paused && (Newdemo_vcr_state == ND_STATE_PLAYBACK || Newdemo_vcr_state == ND_STATE_PAUSED))
			nd2_last_stable = Newdemo_vcr_state;
		nd2_restore_authoritative_camera();
		nd2_interp_restore();
		if (nd2_observer_playback_active)
			nd2_auto_obs_done = 1; // the viewer already chose a view
		else if (!nd2_auto_obs_done && (nd2_auto_obs_time += FrameTime) >= 2 * F1_0) {
			nd2_auto_obs_done = 1;
			if (nd2_recorded_game_mode & GM_MULTI) {
				newdemo2_begin_observer_playback();
				Obs_at_distance = 1;                 // third person
				nd2_set_observer_target(0); // player 1 (falls back to the free camera if absent)
			}
		}
		/* The pilot's demo binds (Controls > Observer controls): Play / Pause is an event; FF and RW are read while held:
		 * held they fast forward / rewind, and with the Modifier held they step one frame (slow). */
		{
			int fly = newdemo2_observer_flying();             /* free flight: a key that is also a flight key flies instead */
			int ff = kconfig_observer_held(OBSERVER_CONTROL_DEMO_FF, fly), rw = kconfig_observer_held(OBSERVER_CONTROL_DEMO_RW, fly);
			int mod = kconfig_observer_held(OBSERVER_CONTROL_DEMO_MODIFIER, fly);
			static fix64 nd2_step_next;            /* when a held frame-step key may step again */
			static int nd2_step_held;

			if (!rw)
				nd2_rw_acc = 0;
			if (!(ff || rw)) {
				nd2_step_held = 0;
				if (nd2_ff_was_paused) {                   /* fast forward let go: back to the pause it started from */
					nd2_ff_was_paused = 0;
					Newdemo_vcr_state = ND_STATE_PAUSED;
				}
			} else if (mod && (!nd2_step_held || timer_query() < nd2_step_next)) {
				/* Modifier (Shift) = slow. A tap steps exactly one frame; held longer than 0.4 s it carries on at normal
				 * speed (forward or back), below. */
				advance = 0;
				if (!nd2_step_held) {
					if (ff) {
						if (!nd2_step_one(&at_end) && at_end)
							nd2_hold_at_end();
					} else {
						nd2_seek_tick(nd2_tick > 0 ? nd2_tick - 1 : 0);
					}
					nd2_step_held = 1;
					nd2_step_next = timer_query() + (F1_0 * 4) / 10;   /* real time: game time stands still while paused */
				}
				Newdemo_vcr_state = ND_STATE_PAUSED;       /* a frame step leaves it paused */
				nd2_pb_acc = 0;
			} else if (rw) {
				/* rewind: 4 times the speed it was recorded at (normal speed with the Modifier), in steps about 20 times a
				 * second. A seek replays up to a keyframe's worth of ticks, so one every frame at 180 fps could not keep up. */
				unsigned long long owed;
				advance = 0;
				nd2_rw_acc += FrameTime * (mod ? 1 : 4);               /* recorded time owed to the picture */
				owed = nd2_pb_dt > 0 ? (unsigned long long)(nd2_rw_acc / nd2_pb_dt) : (unsigned long long)(nd2_rw_acc / (F1_0 / 60));
				if (owed >= (nd2_pb_dt > 0 ? (unsigned long long)((F1_0 / 20) / nd2_pb_dt) : 3ULL) || owed >= 1 && !nd2_tick) {   /* a step about every 0.05 s, however many ticks that owes */
					nd2_rw_acc -= (fix)(owed * (nd2_pb_dt > 0 ? nd2_pb_dt : F1_0 / 60));
					nd2_seek_tick(nd2_tick > owed ? nd2_tick - owed : 0);
				}
				nd2_pb_acc = 0;
			} else {
				/* fast forward: 6 times the speed (normal with the Modifier), also from a pause while held */
				nd2_ff_mult = mod ? 1 : 6;
				if (Newdemo_vcr_state == ND_STATE_PAUSED) {
					nd2_ff_was_paused = 1;
					Newdemo_vcr_state = ND_STATE_PLAYBACK;
				}
			}
		}
		if (advance && Newdemo_vcr_state == ND_STATE_PAUSED) {
			advance = 0;
		} else if (Newdemo_vcr_state == ND_STATE_ONEFRAMEFORWARD) {
			/* Right: skip forward about 5 seconds (one tick was too short to see); play or pause as before */
			unsigned long long target = nd2_tick + nd2_skip_ticks();
			advance = 0;
			if (target >= nd2_play_end_tick) {
				newdemo2_goto_end(0);
			} else {
				nd2_seek_tick(target);
				Newdemo_vcr_state = nd2_last_stable;
			}
			nd2_pb_acc = 0;
		} else if (Newdemo_vcr_state == ND_STATE_ONEFRAMEBACKWARD || Newdemo_vcr_state == ND_STATE_REWINDING) {
			/* Left: skip back about 5 seconds */
			unsigned long long skip = nd2_skip_ticks();
			advance = 0;
			nd2_seek_tick(nd2_tick > skip ? nd2_tick - skip : 0);
			Newdemo_vcr_state = nd2_last_stable;
		}
		/* One recorded tick is one frame of the recording's own speed. Play them by the time each one
		 * took, so a demo recorded at a low frame rate is not played fast on a faster machine. */
		if (advance)
			nd2_pb_acc += FrameTime * nd2_ff_mult;
		nd2_ff_mult = 1;
		for (; advance;) {
			/* The tick on screen stays until its recorded time is used up; only then the next one is read.
			 * (Reading a tick on every frame made a demo recorded at a low frame rate play fast.) */
			if (nd2_tick > 0 && nd2_pb_dt > 0) {
				if (nd2_pb_acc < nd2_pb_dt)
					break;
				nd2_pb_acc -= nd2_pb_dt;
			}
			if (!nd2_step_one(&at_end)) {
				if (at_end) {
					nd2_hold_at_end();
					break;
				}
				newdemo2_stop_playback_to_menu();
				return;
			}
			if (nd2_pb_dt > 0)
				Newdemo_recorded_fps = (F1_0 + nd2_pb_dt / 2) / nd2_pb_dt; // shown as DEMO: nn next to FPS
			if (nd2_pb_dt <= 0) { nd2_pb_acc = 0; break; } // no recorded time: one tick per frame, as before
			if (++steps >= 16) { nd2_pb_acc = 0; break; } // far behind: catch up in small steps, never owe more
		}
		if (nd2_pb_dt > 0 && advance)
			nd2_interp_blend((fix)(((fix64)nd2_pb_acc * F1_0) / nd2_pb_dt));
		nd2_capture_authoritative_camera();
		nd2_apply_observer_mode();
	}
}
void newdemo2_object_move_all(void) {}
void newdemo2_goto_end(int x)
{
	(void)x;
	if (nd2_file && nd2_index_count) {
		nd2_restore_authoritative_camera();
		if (nd2_load_keyframe(nd2_index_count - 1)) {
			nd2_play_index = nd2_index_count - 1;
			nd2_tick = nd2_play_end_tick;
			nd2_capture_authoritative_camera();
			nd2_apply_observer_mode();
			nd2_hold_at_end();
		}
	}
}
void newdemo2_goto_beginning(void)
{
	if (nd2_file && nd2_index_count) {
		nd2_restore_authoritative_camera();
		if (nd2_load_keyframe(0)) {
			nd2_play_index = 0;
			nd2_tick = 0;
			nd2_capture_authoritative_camera();
			nd2_apply_observer_mode();
		}
	}
}
int newdemo2_get_percent_done(void) { return nd2_file ? (int)(PHYSFS_tell(nd2_file)*100/PHYSFS_fileLength(nd2_file)) : 0; }
int newdemo2_swap_endian(char *f) { (void)f; return 0; }
extern int newdemo_v1_find_object(int);
int newdemo2_find_object(int signature) { return newdemo_v1_find_object(signature); }
void newdemo2_begin_observer_playback(void)
{
	if (Newdemo_state != ND_STATE_PLAYBACK)
		return;
	nd2_observer_playback_active = 1;
	nd2_observer_free_camera = 1;
	nd2_observer_target_player = OBSERVER_PLAYER_ID;
	Game_mode = nd2_recorded_game_mode | GM_OBSERVER;
	Newdemo_game_mode = nd2_recorded_game_mode | GM_OBSERVER;
	if (ConsoleObject)
		nd2_observer_camera = *ConsoleObject;
	nd2_set_observer_free_camera();
	nd2_apply_observer_mode();
}

void newdemo2_end_observer_playback(void)
{
	nd2_observer_playback_active = 0;
	nd2_restore_authoritative_camera();
}

int newdemo2_observer_playback_active(void)
{
	return nd2_observer_playback_active;
}

void newdemo2_restore_observer_camera(void)
{
	nd2_restore_authoritative_camera();
}

void newdemo2_apply_observer_camera(void)
{
	nd2_apply_observer_mode();
}

void newdemo2_update_observer_camera(object *camera)
{
	if (!camera)
		return;
	nd2_capture_observer_camera(camera);
	if (nd2_observer_playback_active && nd2_observer_free_camera)
		ConsoleObject = Viewer = &nd2_observer_camera;
}

void newdemo2_move_observer_camera(object *camera)
{
	int save_id;

	if (!camera || !nd2_observer_playback_active || !nd2_observer_free_camera)
		return;
	nd2_set_observer_physics_thrust(camera);
	camera->movement_type = MT_PHYSICS;
	camera->last_pos = camera->pos;
	save_id = camera->id;
	camera->id = Player_num;
	do_physics_sim(camera);
	camera->id = save_id;
	nd2_capture_observer_camera(camera);
}

int newdemo2_handle_observer_key(int key)
{
	int pnum;
	if (!nd2_observer_playback_active) {
		/* Any observer key starts the observer view in a multiplayer demo (a player-versus-player demo too), then
		 * is handled as usual below; Ctrl+8 is the free camera. */
		if (!(nd2_recorded_game_mode & GM_MULTI))
			return 0;
		if (key != KEY_CTRLED + KEY_8 && !(key >= KEY_CTRLED + KEY_1 && key <= KEY_CTRLED + KEY_7) &&
			key != KEY_CTRLED + KEY_9 && key != KEY_CTRLED + KEY_0)
			return 0;
		newdemo2_begin_observer_playback();
		if (!nd2_observer_playback_active || key == KEY_CTRLED + KEY_8)
			return nd2_observer_playback_active;
	}
	switch (key) {
		case KEY_CTRLED + KEY_8:
			newdemo2_begin_observer_playback();
			return 1;
		case KEY_CTRLED + KEY_1:
		case KEY_CTRLED + KEY_2:
		case KEY_CTRLED + KEY_3:
		case KEY_CTRLED + KEY_4:
		case KEY_CTRLED + KEY_5:
		case KEY_CTRLED + KEY_6:
		case KEY_CTRLED + KEY_7:
			pnum = key - (KEY_CTRLED + KEY_1);
			if (!nd2_player_object(pnum))
				newdemo2_begin_observer_playback();
			else {
				nd2_observer_free_camera = 0;
				nd2_set_observer_target(pnum);
			}
			return 1;
		case KEY_CTRLED + KEY_9:
			pnum = nd2_observer_target_player;
			while (1) {
				pnum = (MAX_PLAYERS + pnum - 1) % MAX_PLAYERS;
				if (pnum == OBSERVER_PLAYER_ID) {
					newdemo2_begin_observer_playback();
					break;
				}
				if (nd2_player_object(pnum)) {
					nd2_observer_free_camera = 0;
					nd2_set_observer_target(pnum);
					break;
				}
				if (pnum == nd2_observer_target_player) {
					newdemo2_begin_observer_playback();
					break;
				}
			}
			return 1;
		case KEY_CTRLED + KEY_0:
			pnum = nd2_observer_target_player;
			while (1) {
				pnum = (pnum + 1) % MAX_PLAYERS;
				if (pnum == OBSERVER_PLAYER_ID) {
					newdemo2_begin_observer_playback();
					break;
				}
				if (nd2_player_object(pnum)) {
					nd2_observer_free_camera = 0;
					nd2_set_observer_target(pnum);
					break;
				}
				if (pnum == nd2_observer_target_player) {
					newdemo2_begin_observer_playback();
					break;
				}
			}
			return 1;
		case KEY_CTRLED + KEY_MINUS:
			if (nd2_observer_playback_active && !nd2_observer_free_camera) {
				Obs_at_distance = 0;
				nd2_set_observer_target(nd2_observer_target_player);
				return 1;
			}
			return 0;
		case KEY_CTRLED + KEY_EQUAL:
			if (nd2_observer_playback_active && !nd2_observer_free_camera) {
				Obs_at_distance = 1;
				nd2_set_observer_target(nd2_observer_target_player);
				return 1;
			}
			return 0;
		default:
			return 0;
	}
}

/* The pilot's observer binds (Controls > Observer: previous player, next player, first/third person), the same
 * as in a live observer game. Returns 1 when the action was used. */
int newdemo2_playing(void) { return Newdemo_state == ND_STATE_PLAYBACK && nd2_file != NULL; }
/* the ship the viewer sits in (first person in a demo), so it is not drawn around the camera; NULL otherwise */
object *newdemo2_first_person_ship(void)
{
	if (!nd2_observer_playback_active || nd2_observer_free_camera || Obs_at_distance)
		return NULL;
	return nd2_observer_target_object();
}

int newdemo2_observer_flying(void) { return nd2_observer_playback_active && nd2_observer_free_camera; }

int newdemo2_handle_observer_action(int action)
{
	if (action == OBSERVER_CONTROL_NONE || Newdemo_state != ND_STATE_PLAYBACK)
		return 0; // (no bind pressed: nothing to do; it used to fall through and act as "next player" on every key)
	if (action == OBSERVER_CONTROL_DEMO_PLAY) {
		Newdemo_vcr_state = (Newdemo_vcr_state == ND_STATE_PAUSED) ? ND_STATE_PLAYBACK : ND_STATE_PAUSED;
		return 1;
	}
	if (action == OBSERVER_CONTROL_DEMO_FF || action == OBSERVER_CONTROL_DEMO_RW || action == OBSERVER_CONTROL_DEMO_MODIFIER)
		return 1; // held keys: read every frame in newdemo2_playback_one_frame
	if (!(nd2_recorded_game_mode & GM_MULTI))
		return 0;
	con_printf(CON_NORMAL, "dem2 observer bind %d: active %d, free %d, target %d, distance %d\n", action, nd2_observer_playback_active, nd2_observer_free_camera, nd2_observer_target_player, Obs_at_distance);
	if (!nd2_observer_playback_active) {
		if (action != OBSERVER_CONTROL_TOGGLE_MODE)
			return 0;
		newdemo2_begin_observer_playback();          /* free camera first, then follow a player below */
	}
	if (action == OBSERVER_CONTROL_TOGGLE_MODE) {
		if (!nd2_observer_free_camera) {
			if (!Obs_at_distance) {
				Obs_at_distance = 1;
				nd2_set_observer_target(nd2_observer_target_player);
				HUD_init_message_literal(HM_MULTI, "Observing third person.");
			} else {
				newdemo2_begin_observer_playback();      /* third person -> free camera */
				HUD_init_message_literal(HM_MULTI, "Observing freely.");
			}
		} else {
			Obs_at_distance = 0;
			newdemo2_handle_observer_key(KEY_CTRLED + KEY_0);   /* free camera -> first player, first person */
			HUD_init_message_literal(HM_MULTI, "Observing first person.");
		}
		return 1;
	}
	return newdemo2_handle_observer_key(action == OBSERVER_CONTROL_PREVIOUS_PLAYER ? KEY_CTRLED + KEY_9 : KEY_CTRLED + KEY_0);
}

/* Event records are deliberately length-delimited.  This keeps unknown API
 * events skippable and gives v2 a stable wire representation while the
 * engine-specific authoritative keyframe schema is filled in. */
#define E0(n,id) void newdemo2_##n(void) { nd2_event(id,NULL,0); }
static void nd2_iii(int type, int a, int b, int c) { unsigned char p[12] = {a,a>>8,a>>16,a>>24,b,b>>8,b>>16,b>>24,c,c>>8,c>>16,c>>24}; nd2_event(type,p,12); }
void newdemo2_record_sound_3d(int soundno, int angle, int volume) { nd2_iii(ND2_RECORD_SOUND_3D, soundno, angle, volume); }
void newdemo2_record_sound_3d_once(int soundno, int angle, int volume) { nd2_iii(ND2_RECORD_SOUND_3D_ONCE, soundno, angle, volume); }
#define E1(n,id,t,a) void newdemo2_##n(t a) { nd2_i(id,(int)a); }
#define E2(n,id,t,a,u,b) void newdemo2_##n(t a,u b) { nd2_ii(id,(int)a,(int)b); }
#define E3(n,id,t,a,u,b,v,c) void newdemo2_##n(t a,u b,v c) { nd2_ii(id,(int)a,(int)b); (void)c; }
#define E4(n,id,t,a,u,b,v,c,w,d) void newdemo2_##n(t a,u b,v c,w d) { nd2_ii(id,(int)a,(int)b); (void)c; (void)d; }
E1(record_sound,ND2_RECORD_SOUND,int,soundno) E1(record_sound_once,ND2_RECORD_SOUND_ONCE,int,soundno) 
E4(record_wall_hit_process,ND2_RECORD_WALL_HIT,int,seg,int,side,int,damage,int,player)
E1(record_hostage_rescued,ND2_RECORD_HOSTAGE_RESCUED,int,n)
E2(record_wall_toggle,ND2_RECORD_WALL_TOGGLE,int,seg,int,side) E0(record_control_center_destroyed,ND2_RECORD_CONTROL_CENTER_DESTROYED) E0(record_letterbox,ND2_RECORD_LETTERBOX) E0(record_rearview,ND2_RECORD_REARVIEW) E0(record_restore_cockpit,ND2_RECORD_RESTORE_COCKPIT) E0(record_restore_rearview,ND2_RECORD_RESTORE_REARVIEW)
E1(record_player_energy,ND2_RECORD_PLAYER_ENERGY,int,x) E1(record_player_shields,ND2_RECORD_PLAYER_SHIELDS,int,x) E1(record_player_flags,ND2_RECORD_PLAYER_FLAGS,uint,x) E2(record_player_weapon,ND2_RECORD_PLAYER_WEAPON,int,a,int,b)
E1(record_homing_distance,ND2_RECORD_HOMING_DISTANCE,fix,x) E1(record_multi_cloak,ND2_RECORD_MULTI_CLOAK,int,a) E1(record_multi_decloak,ND2_RECORD_MULTI_DECLOAK,int,a) E1(record_multi_death,ND2_RECORD_MULTI_DEATH,int,a) E2(record_multi_kill,ND2_RECORD_MULTI_KILL,int,a,sbyte,b)
E1(record_player_score,ND2_RECORD_PLAYER_SCORE,int,x) E2(record_multi_score,ND2_RECORD_MULTI_SCORE,int,a,int,b) E1(record_primary_ammo,ND2_RECORD_PRIMARY_AMMO,int,x) E1(record_secondary_ammo,ND2_RECORD_SECONDARY_AMMO,int,x) E2(record_door_opening,ND2_RECORD_DOOR_OPENING,int,a,int,b) E2(record_laser_level,ND2_RECORD_LASER_LEVEL,sbyte,a,sbyte,b) E1(set_new_level,ND2_RECORD_NEW_LEVEL,int,x)
void newdemo2_record_render_object(object *o) { nd2_ii(ND2_RECORD_RENDER_OBJECT,o->signature,o->type); } void newdemo2_record_viewer_object(object *o) { nd2_ii(ND2_RECORD_VIEWER_OBJECT,o->signature,o->type); }
void newdemo2_record_morph_frame(struct morph_data *m) { (void)m; nd2_event(ND2_RECORD_MORPH_FRAME,NULL,0); }
void newdemo2_record_player_stats(int a,int b,int c) { nd2_i(ND2_RECORD_PLAYER_STATS,a); nd2_i(ND2_RECORD_PLAYER_STATS_2,b); nd2_i(ND2_RECORD_PLAYER_STATS_3,c); }
void newdemo2_record_hud_message(const char *s) { nd2_event(ND2_RECORD_HUD_MESSAGE,s,(unsigned)strlen(s)+1); }
void newdemo2_record_palette_effect(short a,short b,short c) { unsigned char p[6]={a,a>>8,b,b>>8,c,c>>8}; nd2_event(ND2_RECORD_PALETTE_EFFECT,p,6); }
void newdemo2_record_effect_blowup(short a,int b,vms_vector *c) { (void)c; nd2_ii(ND2_RECORD_EFFECT_BLOWUP,a,b); }
void newdemo2_record_link_sound_to_object3(int a,short b,fix c,fix d,int e,int f)
{
	unsigned char p[24];

	nd2_put_s32_at(p + 0, a);
	nd2_put_s32_at(p + 4, Objects[b].signature);
	nd2_put_s32_at(p + 8, c);
	nd2_put_s32_at(p + 12, d);
	nd2_put_s32_at(p + 16, e);
	nd2_put_s32_at(p + 20, f);
	nd2_event(ND2_RECORD_LINK_SOUND, p, sizeof(p));
}
int newdemo2_record_sound_at(int soundno, short segnum, vms_vector *pos, fix max_volume, fix max_distance)
{
	unsigned char p[28];

	nd2_put_s32_at(p + 0, soundno);
	nd2_put_s32_at(p + 4, segnum);
	nd2_put_s32_at(p + 8, pos->x);
	nd2_put_s32_at(p + 12, pos->y);
	nd2_put_s32_at(p + 16, pos->z);
	nd2_put_s32_at(p + 20, max_volume);
	nd2_put_s32_at(p + 24, max_distance);
	nd2_event(ND2_RECORD_SOUND_AT, p, sizeof(p));
	return 1;
}
void newdemo2_record_kill_sound_linked_to_object(int a) { nd2_i(ND2_RECORD_KILL_SOUND_LINKED,a); }
void newdemo2_record_wall_set_tmap_num1(short a,ubyte b,short c,ubyte d,short e) { (void)d;(void)e;nd2_ii(ND2_RECORD_WALL_SET_TMAP_NUM1,a,b);(void)c; }
void newdemo2_record_wall_set_tmap_num2(short a,ubyte b,short c,ubyte d,short e) { (void)d;(void)e;nd2_ii(ND2_RECORD_WALL_SET_TMAP_NUM2,a,b);(void)c; }
void newdemo2_record_multi_connect(int a,int b,char *c) { (void)c; nd2_ii(ND2_RECORD_MULTI_CONNECT,a,b); }
void newdemo2_record_multi_reconnect(int a) { nd2_i(ND2_RECORD_MULTI_RECONNECT,a); } void newdemo2_record_multi_disconnect(int a) { nd2_i(ND2_RECORD_MULTI_DISCONNECT,a); }
