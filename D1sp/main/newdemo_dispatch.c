#include <string.h>
#include "inferno.h"
#include "object.h"
#include "vecmat.h"
#define newdemo_record_start_demo newdemo_v1_record_start_demo
#define newdemo_record_start_frame newdemo_v1_record_start_frame
#define newdemo_record_render_object newdemo_v1_record_render_object
#define newdemo_record_viewer_object newdemo_v1_record_viewer_object
#define newdemo_record_sound_3d newdemo_v1_record_sound_3d
#define newdemo_record_sound_3d_once newdemo_v1_record_sound_3d_once
#define newdemo_record_sound_once newdemo_v1_record_sound_once
#define newdemo_record_sound newdemo_v1_record_sound
#define newdemo_record_wall_hit_process newdemo_v1_record_wall_hit_process
#define newdemo_record_hostage_rescued newdemo_v1_record_hostage_rescued
#define newdemo_record_morph_frame newdemo_v1_record_morph_frame
#define newdemo_record_player_stats newdemo_v1_record_player_stats
#define newdemo_record_wall_toggle newdemo_v1_record_wall_toggle
#define newdemo_record_control_center_destroyed newdemo_v1_record_control_center_destroyed
#define newdemo_record_hud_message newdemo_v1_record_hud_message
#define newdemo_record_palette_effect newdemo_v1_record_palette_effect
#define newdemo_record_player_energy newdemo_v1_record_player_energy
#define newdemo_record_player_shields newdemo_v1_record_player_shields
#define newdemo_record_player_flags newdemo_v1_record_player_flags
#define newdemo_record_player_weapon newdemo_v1_record_player_weapon
#define newdemo_record_effect_blowup newdemo_v1_record_effect_blowup
#define newdemo_record_homing_distance newdemo_v1_record_homing_distance
#define newdemo_record_letterbox newdemo_v1_record_letterbox
#define newdemo_record_rearview newdemo_v1_record_rearview
#define newdemo_record_restore_cockpit newdemo_v1_record_restore_cockpit
#define newdemo_record_wall_set_tmap_num1 newdemo_v1_record_wall_set_tmap_num1
#define newdemo_record_wall_set_tmap_num2 newdemo_v1_record_wall_set_tmap_num2
#define newdemo_record_multi_cloak newdemo_v1_record_multi_cloak
#define newdemo_record_multi_decloak newdemo_v1_record_multi_decloak
#define newdemo_set_new_level newdemo_v1_set_new_level
#define newdemo_record_restore_rearview newdemo_v1_record_restore_rearview
#define newdemo_record_multi_death newdemo_v1_record_multi_death
#define newdemo_record_multi_kill newdemo_v1_record_multi_kill
#define newdemo_record_multi_connect newdemo_v1_record_multi_connect
#define newdemo_record_multi_reconnect newdemo_v1_record_multi_reconnect
#define newdemo_record_multi_disconnect newdemo_v1_record_multi_disconnect
#define newdemo_record_player_score newdemo_v1_record_player_score
#define newdemo_record_multi_score newdemo_v1_record_multi_score
#define newdemo_record_primary_ammo newdemo_v1_record_primary_ammo
#define newdemo_record_secondary_ammo newdemo_v1_record_secondary_ammo
#define newdemo_record_door_opening newdemo_v1_record_door_opening
#define newdemo_record_laser_level newdemo_v1_record_laser_level
#define newdemo_object_move_all newdemo_v1_object_move_all
#define newdemo_playback_one_frame newdemo_v1_playback_one_frame
#define newdemo_goto_end newdemo_v1_goto_end
#define newdemo_goto_beginning newdemo_v1_goto_beginning
#define newdemo_start_playback newdemo_v1_start_playback
#define newdemo_stop_playback newdemo_v1_stop_playback
#define newdemo_start_recording newdemo_v1_start_recording
#define newdemo_stop_recording newdemo_v1_stop_recording
#define newdemo_swap_endian newdemo_v1_swap_endian
#define newdemo_get_percent_done newdemo_v1_get_percent_done
#define newdemo_record_link_sound_to_object3 newdemo_v1_record_link_sound_to_object3
#define newdemo_find_object newdemo_v1_find_object
#define newdemo_record_kill_sound_linked_to_object newdemo_v1_record_kill_sound_linked_to_object
#include "newdemo.h"
#undef newdemo_record_start_demo
#undef newdemo_record_start_frame
#undef newdemo_record_render_object
#undef newdemo_record_viewer_object
#undef newdemo_record_sound_3d
#undef newdemo_record_sound_3d_once
#undef newdemo_record_sound_once
#undef newdemo_record_sound
#undef newdemo_record_wall_hit_process
#undef newdemo_record_hostage_rescued
#undef newdemo_record_morph_frame
#undef newdemo_record_player_stats
#undef newdemo_record_wall_toggle
#undef newdemo_record_control_center_destroyed
#undef newdemo_record_hud_message
#undef newdemo_record_palette_effect
#undef newdemo_record_player_energy
#undef newdemo_record_player_shields
#undef newdemo_record_player_flags
#undef newdemo_record_player_weapon
#undef newdemo_record_effect_blowup
#undef newdemo_record_homing_distance
#undef newdemo_record_letterbox
#undef newdemo_record_rearview
#undef newdemo_record_restore_cockpit
#undef newdemo_record_wall_set_tmap_num1
#undef newdemo_record_wall_set_tmap_num2
#undef newdemo_record_multi_cloak
#undef newdemo_record_multi_decloak
#undef newdemo_set_new_level
#undef newdemo_record_restore_rearview
#undef newdemo_record_multi_death
#undef newdemo_record_multi_kill
#undef newdemo_record_multi_connect
#undef newdemo_record_multi_reconnect
#undef newdemo_record_multi_disconnect
#undef newdemo_record_player_score
#undef newdemo_record_multi_score
#undef newdemo_record_primary_ammo
#undef newdemo_record_secondary_ammo
#undef newdemo_record_door_opening
#undef newdemo_record_laser_level
#undef newdemo_object_move_all
#undef newdemo_playback_one_frame
#undef newdemo_goto_end
#undef newdemo_goto_beginning
#undef newdemo_start_playback
#undef newdemo_stop_playback
#undef newdemo_start_recording
#undef newdemo_stop_recording
#undef newdemo_swap_endian
#undef newdemo_get_percent_done
#undef newdemo_record_link_sound_to_object3
#undef newdemo_find_object
#undef newdemo_record_kill_sound_linked_to_object

#include "newdemo2.h"

static int nd2_selected = 1;
void newdemo_start_recording_v2(int a) { nd2_selected=1; newdemo2_start_recording(a); }

#define D0(n) void newdemo_##n(void) { if (nd2_selected) newdemo2_##n(); else newdemo_v1_##n(); }
#define D1(n,t,a) void newdemo_##n(t a) { if (nd2_selected) newdemo2_##n(a); else newdemo_v1_##n(a); }
#define D2(n,t,a,u,b) void newdemo_##n(t a,u b) { if (nd2_selected) newdemo2_##n(a,b); else newdemo_v1_##n(a,b); }
#define D3(n,t,a,u,b,v,c) void newdemo_##n(t a,u b,v c) { if (nd2_selected) newdemo2_##n(a,b,c); else newdemo_v1_##n(a,b,c); }
D0(record_start_demo) D1(record_start_frame,fix,t) D1(record_render_object,object *,o) D1(record_viewer_object,object *,o)
D1(record_sound,int,n) D3(record_sound_3d,int,n,int,a,int,v) D3(record_sound_3d_once,int,n,int,a,int,v)
D1(record_sound_once,int,n)
void newdemo_record_wall_hit_process(int a,int b,int c,int d) { if (nd2_selected) newdemo2_record_wall_hit_process(a,b,c,d); else newdemo_v1_record_wall_hit_process(a,b,c,d); }
D1(record_hostage_rescued,int,n) D1(record_morph_frame,struct morph_data *,m)
D2(record_wall_toggle,int,a,int,b) D0(record_control_center_destroyed) D1(record_hud_message,const char *,s)
void newdemo_record_palette_effect(short a,short b,short c) { if (nd2_selected) newdemo2_record_palette_effect(a,b,c); else newdemo_v1_record_palette_effect(a,b,c); }
D1(record_player_energy,int,n) D1(record_player_shields,int,n) D1(record_player_flags,uint,n) D2(record_player_weapon,int,a,int,b)
void newdemo_record_effect_blowup(short a,int b,vms_vector *c) { if (nd2_selected) newdemo2_record_effect_blowup(a,b,c); else newdemo_v1_record_effect_blowup(a,b,c); }
D1(record_homing_distance,fix,n) D0(record_letterbox) D0(record_rearview) D0(record_restore_cockpit) D0(record_restore_rearview)
void newdemo_record_wall_set_tmap_num1(short a,ubyte b,short c,ubyte d,short e) { if (nd2_selected) newdemo2_record_wall_set_tmap_num1(a,b,c,d,e); else newdemo_v1_record_wall_set_tmap_num1(a,b,c,d,e); }
void newdemo_record_wall_set_tmap_num2(short a,ubyte b,short c,ubyte d,short e) { if (nd2_selected) newdemo2_record_wall_set_tmap_num2(a,b,c,d,e); else newdemo_v1_record_wall_set_tmap_num2(a,b,c,d,e); }
D1(record_multi_cloak,int,n) D1(record_multi_decloak,int,n) D1(set_new_level,int,n)
D1(record_multi_death,int,n) D2(record_multi_kill,int,a,sbyte,b)
void newdemo_record_multi_connect(int a,int b,char *c) { if (nd2_selected) newdemo2_record_multi_connect(a,b,c); else newdemo_v1_record_multi_connect(a,b,c); }
D1(record_multi_reconnect,int,n) D1(record_multi_disconnect,int,n) D1(record_player_score,int,n) D2(record_multi_score,int,a,int,b)
D1(record_primary_ammo,int,n) D1(record_secondary_ammo,int,n) D2(record_door_opening,int,a,int,b) D2(record_laser_level,sbyte,a,sbyte,b)
void newdemo_record_link_sound_to_object3(int a,short b,fix c,fix d,int e,int f) { if (nd2_selected) newdemo2_record_link_sound_to_object3(a,b,c,d,e,f); else newdemo_v1_record_link_sound_to_object3(a,b,c,d,e,f); }
D1(record_kill_sound_linked_to_object,int,n)

/* These three declarations exist in the public header for historical
 * callers, but v1 never implemented them.  Keep them harmless in v1 and
 * preserve the v2 event stream when selected. */
void newdemo_record_sound_once(int n); /* already defined above */
void newdemo_record_player_stats(int a,int b,int c) { if (nd2_selected) newdemo2_record_player_stats(a,b,c); }
void newdemo_object_move_all(void) { if (nd2_selected) newdemo2_object_move_all(); else newdemo_v1_object_move_all(); }
void newdemo_playback_one_frame(void) { if (nd2_selected) newdemo2_playback_one_frame(); else newdemo_v1_playback_one_frame(); }
void newdemo_goto_end(int a) { if (nd2_selected) newdemo2_goto_end(a); else newdemo_v1_goto_end(a); }
void newdemo_goto_beginning(void) { if (nd2_selected) newdemo2_goto_beginning(); else newdemo_v1_goto_beginning(); }
extern int newdemo2_record_sound_at(int soundno, short segnum, vms_vector *pos, fix max_volume, fix max_distance);
// a one-shot sound at a place: recorded by place (dem2 only) so playback hears it from the viewer, not from the recorder
int newdemo_record_sound_at(int soundno, short segnum, vms_vector *pos, fix max_volume, fix max_distance) { return nd2_selected ? newdemo2_record_sound_at(soundno, segnum, pos, max_volume, max_distance) : 0; }
int Newdemo_is_obs_demo = 0;
void newdemo_start_playback(char *f) { Newdemo_is_obs_demo = (f && strstr(f, "_OBS")) ? 1 : 0; nd2_selected = newdemo2_is_file(f); if (nd2_selected) newdemo2_start_playback(f); else newdemo_v1_start_playback(f); }
void newdemo_stop_playback(void) { if (nd2_selected) newdemo2_stop_playback_to_menu(); else newdemo_v1_stop_playback(); nd2_selected=0; }
void newdemo_start_recording(int a) { nd2_selected=1; if (nd2_selected) newdemo2_start_recording(a); else newdemo_v1_start_recording(a); }
void newdemo_stop_recording(int a, bool show_filename_ui) { if (nd2_selected) newdemo2_stop_recording(a, show_filename_ui); else newdemo_v1_stop_recording(a, show_filename_ui); nd2_selected=0; }
int newdemo_swap_endian(char *f) { return newdemo2_is_file(f) ? newdemo2_swap_endian(f) : newdemo_v1_swap_endian(f); }
int newdemo_get_percent_done(void) { return nd2_selected ? newdemo2_get_percent_done() : newdemo_v1_get_percent_done(); }
int newdemo_find_object(int s) { return nd2_selected ? newdemo2_find_object(s) : newdemo_v1_find_object(s); }
