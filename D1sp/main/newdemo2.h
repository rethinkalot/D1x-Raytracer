#ifndef DXX_NEWDEMO2_H
#define DXX_NEWDEMO2_H

#include "newdemo.h"

int newdemo2_is_file(const char *filename);
void newdemo2_start_recording(int is_autorecord);
void newdemo2_stop_recording(int is_manual, bool show_filename_ui);
void newdemo2_start_playback(char *filename);
void newdemo2_set_playback_skip_level_load(int skip);
void newdemo2_stop_playback(void);
void newdemo2_stop_playback_to_menu(void);
void newdemo2_playback_one_frame(void);
void newdemo2_object_move_all(void);
void newdemo2_begin_observer_playback(void);
void newdemo2_end_observer_playback(void);
int newdemo2_observer_playback_active(void);
void newdemo2_restore_observer_camera(void);
void newdemo2_apply_observer_camera(void);
void newdemo2_update_observer_camera(object *camera);
int newdemo2_handle_observer_key(int key);
int newdemo2_playing(void); /* a dem2 demo is being played back */
object *newdemo2_first_person_ship(void); /* the ship the demo viewer sits in, NULL if not first person */
int newdemo2_observer_flying(void); /* the demo viewer is flying the free camera */
int newdemo2_handle_observer_action(int action); /* OBSERVER_CONTROL_* from the pilot's observer binds */
void newdemo2_move_observer_camera(object *camera);
void newdemo2_goto_end(int to_rewrite);
void newdemo2_goto_beginning(void);
int newdemo2_get_percent_done(void);
int newdemo2_swap_endian(char *filename);
int newdemo2_find_object(int signature);

#define ND2_DECLARE_RECORDERS \
void newdemo2_record_start_demo(void); \
void newdemo2_record_start_frame(fix); \
void newdemo2_record_render_object(object *); \
void newdemo2_record_viewer_object(object *); \
void newdemo2_record_sound_3d(int,int,int); \
void newdemo2_record_sound_3d_once(int,int,int); \
void newdemo2_record_sound_once(int); \
void newdemo2_record_sound(int); \
void newdemo2_record_wall_hit_process(int,int,int,int); \
void newdemo2_record_hostage_rescued(int); \
void newdemo2_record_morph_frame(struct morph_data *); \
void newdemo2_record_player_stats(int,int,int); \
void newdemo2_record_wall_toggle(int,int); \
void newdemo2_record_control_center_destroyed(void); \
void newdemo2_record_hud_message(const char *); \
void newdemo2_record_palette_effect(short,short,short); \
void newdemo2_record_player_energy(int); \
void newdemo2_record_player_shields(int); \
void newdemo2_record_player_flags(uint); \
void newdemo2_record_player_weapon(int,int); \
void newdemo2_record_effect_blowup(short,int,vms_vector *); \
void newdemo2_record_homing_distance(fix); \
void newdemo2_record_letterbox(void); \
void newdemo2_record_rearview(void); \
void newdemo2_record_restore_cockpit(void); \
void newdemo2_record_restore_rearview(void); \
void newdemo2_record_wall_set_tmap_num1(short,ubyte,short,ubyte,short); \
void newdemo2_record_wall_set_tmap_num2(short,ubyte,short,ubyte,short); \
void newdemo2_record_multi_cloak(int); \
void newdemo2_record_multi_decloak(int); \
void newdemo2_set_new_level(int); \
void newdemo2_record_multi_death(int); \
void newdemo2_record_multi_kill(int,sbyte); \
void newdemo2_record_multi_connect(int,int,char *); \
void newdemo2_record_multi_reconnect(int); \
void newdemo2_record_multi_disconnect(int); \
void newdemo2_record_player_score(int); \
void newdemo2_record_multi_score(int,int); \
void newdemo2_record_primary_ammo(int); \
void newdemo2_record_secondary_ammo(int); \
void newdemo2_record_door_opening(int,int); \
void newdemo2_record_laser_level(sbyte,sbyte); \
void newdemo2_record_link_sound_to_object3(int,short,fix,fix,int,int); \
void newdemo2_record_kill_sound_linked_to_object(int)

ND2_DECLARE_RECORDERS;

#endif
