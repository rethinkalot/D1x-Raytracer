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
COPYRIGHT 1993-1998 PARALLAX SOFTWARE CORPORATION.  ALL RIGHTS RESERVED.
*/

/*
 *
 * Prototypes for reading controls
 *
 */


#ifndef _KCONFIG_H
#define _KCONFIG_H

#include "config.h"
#include "event.h"
#include "key.h"
#include "joy.h"
#include "mouse.h"

typedef struct _control_info {
	float key_pitch_forward_down_time, key_pitch_backward_down_time, key_heading_left_down_time, key_heading_right_down_time, key_slide_left_down_time, key_slide_right_down_time, key_slide_up_down_time, key_slide_down_down_time, key_bank_left_down_time, key_bank_right_down_time; // to scale movement depending on how long the key is pressed
	fix pitch_time, vertical_thrust_time, heading_time, sideways_thrust_time, bank_time, forward_thrust_time;
    fix pitch_time_overrun, vertical_thrust_time_overrun, heading_time_overrun, sideways_thrust_time_overrun, bank_time_overrun, forward_thrust_time_overrun;
	ubyte key_pitch_forward_state, key_pitch_backward_state, key_heading_left_state, key_heading_right_state, key_slide_left_state, key_slide_right_state, key_slide_up_state, key_slide_down_state, key_bank_left_state, key_bank_right_state; // to scale movement for keys only we need them to be seperate from joystick/mouse buttons
	ubyte btn_slide_left_state, btn_slide_right_state, btn_slide_up_state, btn_slide_down_state, btn_bank_left_state, btn_bank_right_state;
	ubyte slide_on_state, bank_on_state;
	ubyte accelerate_state, reverse_state, cruise_plus_state, cruise_minus_state, cruise_off_count;
	ubyte rear_view_state, rear_view_count;
	ubyte fire_primary_state, fire_primary_count, fire_secondary_state, fire_secondary_count, fire_flare_count, drop_bomb_count;
	ubyte automap_state, automap_count;
	ubyte cycle_primary_count, cycle_secondary_count, select_weapon_count;
	fix joy_axis[JOY_MAX_AXES], raw_joy_axis[JOY_MAX_AXES], mouse_axis[3], raw_mouse_axis[3];
} control_info;

#define CONTROL_USING_JOYSTICK	1
#define CONTROL_USING_MOUSE		2
#define MOUSEFS_DELTA_RANGE 512
#define NUM_D1X_CONTROLS    30
#define MAX_D1X_CONTROLS    30
#define NUM_KEY_CONTROLS 50
#define NUM_JOYSTICK_CONTROLS 48
#define NUM_MOUSE_CONTROLS 29
#define MAX_CONTROLS 50
#define NUM_OBSERVER_CONTROLS 7
#define NUM_OBSERVER_BINDINGS_PER_ACTION 2
#define NUM_OBSERVER_BINDING_SLOTS (NUM_OBSERVER_CONTROLS * NUM_OBSERVER_BINDINGS_PER_ACTION) /* bindings of one device, all actions */
#define NUM_OBSERVER_BINDING_TYPES 3
#define NUM_OBSERVER_ROW_SLOTS (NUM_OBSERVER_BINDING_TYPES * NUM_OBSERVER_BINDINGS_PER_ACTION) /* items on one menu row */
#define NUM_VR_RECENTER_BINDINGS 2      // "Recenter VR": two bindings each for keyboard, joystick and mouse

enum observer_control_action {
	OBSERVER_CONTROL_NONE,
	OBSERVER_CONTROL_PREVIOUS_PLAYER,
	OBSERVER_CONTROL_NEXT_PLAYER,
	OBSERVER_CONTROL_TOGGLE_MODE,
	OBSERVER_CONTROL_DEMO_PLAY,      /* demo playback: play / pause */
	OBSERVER_CONTROL_DEMO_FF,        /* demo playback: fast forward while held (one frame step with the modifier) */
	OBSERVER_CONTROL_DEMO_RW,        /* demo playback: rewind while held (one frame step back with the modifier) */
	OBSERVER_CONTROL_DEMO_MODIFIER   /* demo playback: held with FF / RW = single frames */
};

extern control_info Controls;
extern void kconfig_read_controls(d_event *event, int automap_flag);
extern void kconfig(int n, char *title);
extern int kconfig_observer_action(d_event *event);
extern int kconfig_observer_held(int action, int flight_wins); // an observer bind (keyboard or mouse button) is held down right now; flight_wins: a key that is also a flight key does not count
extern int kconfig_key_is_flight(d_event *event); // the key is bound to a flight control
extern int kconfig_vr_recenter_event(d_event *event);

extern const ubyte DefaultKeySettingsD1X[MAX_D1X_CONTROLS];
extern const ubyte DefaultKeySettings[3][MAX_CONTROLS];

extern void kc_set_controls();

//set the cruise speed to zero
extern void reset_cruise(void);

#endif /* _KCONFIG_H */
