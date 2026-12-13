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
 * Game Controls Stuff
 *
 */

//#define DOOR_DEBUGGING

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "pstypes.h"
#include "window.h"
#include "console.h"
#include "inferno.h"
#include "game.h"
#include "player.h"
#include "key.h"
#include "object.h"
#include "menu.h"
#include "physics.h"
#include "dxxerror.h"
#include "joy.h"
#include "iff.h"
#include "pcx.h"
#include "timer.h"
#include "render.h"
#include "laser.h"
#include "screens.h"
#include "textures.h"
#include "slew.h"
#include "gauges.h"
#include "texmap.h"
#include "3d.h"
#include "effects.h"
#include "gameseg.h"
#include "fvi.h"
#include "wall.h"
#include "ai.h"
#include "rbaudio.h"
#include "digi.h"
#include "u_mem.h"
#include "palette.h"
#include "morph.h"
#include "lighting.h"
#include "newdemo.h"
#include "newdemo2.h"
#include "weapon.h"
#include "sounds.h"
#include "args.h"
#include "gameseq.h"
#include "mission.h"
#include "automap.h"
#include "text.h"
#include "powerup.h"
#include "songs.h"
#include "newmenu.h"
#include "gamefont.h"
#include "endlevel.h"
#include "config.h"
#include "kconfig.h"
#include "mouse.h"
#include "titles.h"
#include "gr.h"
#include "playsave.h"
#include "scores.h"

#include "multi.h"
#include "cntrlcen.h"
#include "fuelcen.h"
#include "pcx.h"
#include "state.h"
#include "piggy.h"
#include "multibot.h"
#include "ai.h"
#include "rbaudio.h"
#include "switch.h"
#include "window.h"

#ifdef EDITOR
#include "editor/editor.h"
#include "editor/esegment.h"
#endif

#include <SDL.h>

// Global Variables -----------------------------------------------------------

int	Debug_spew;

//	External Variables ---------------------------------------------------------

extern char WaitForRefuseAnswer,RefuseThisPlayer,RefuseTeam;

#ifndef NDEBUG
extern int	Mark_count;
#endif

extern int	Global_missile_firing_count;

extern int	*Toggle_var;

extern fix	Show_view_text_timer;

//	Function prototypes --------------------------------------------------------


extern void CyclePrimary();
extern void CycleSecondary();
extern int	allowed_to_fire_missile(void);
extern int	allowed_to_fire_flare(void);
extern void	check_rear_view(void);
extern int	create_special_path(void);
extern void move_player_2_segment(segment *seg, int side);
extern void newdemo_strip_frames(char *, int);
extern void toggle_cockpit(void);
extern void dump_used_textures_all();

int FinalCheats(unsigned char ch);

void do_cheat_menu(void); // the cheat menu: reached only with -cheatmenu in d1x.ini, single player

int HandleGameKey(int key);
int HandleSystemKey(int key);
int HandleTestKey(int key);
void advance_sound(void);
void play_test_sound(void);

#define key_isfunc(k) (((k&0xff)>=KEY_F1 && (k&0xff)<=KEY_F10) || (k&0xff)==KEY_F11 || (k&0xff)==KEY_F12)

void update_vcr_state();
void do_weapon_n_item_stuff(void);


// Control Functions

fix64 newdemo_single_frame_time;

void update_vcr_state(void)
{
    if (newdemo2_playing())
        return; // dem2 demos use the pilot's own demo binds; the classic Shift/arrow VCR keys fired on flight keys
    if ((keyd_pressed[KEY_LSHIFT] || keyd_pressed[KEY_RSHIFT]) && keyd_pressed[KEY_RIGHT] && d_tick_step)
        Newdemo_vcr_state = ND_STATE_FASTFORWARD;
    else if ((keyd_pressed[KEY_LSHIFT] || keyd_pressed[KEY_RSHIFT]) && keyd_pressed[KEY_LEFT] && d_tick_step)
        Newdemo_vcr_state = ND_STATE_REWINDING;
    else if (!(keyd_pressed[KEY_LCTRL] || keyd_pressed[KEY_RCTRL]) && keyd_pressed[KEY_RIGHT] && ((GameTime64 - newdemo_single_frame_time) >= F1_0) && d_tick_step)
        Newdemo_vcr_state = ND_STATE_ONEFRAMEFORWARD;
    else if (!(keyd_pressed[KEY_LCTRL] || keyd_pressed[KEY_RCTRL]) && keyd_pressed[KEY_LEFT] && ((GameTime64 - newdemo_single_frame_time) >= F1_0) && d_tick_step)
        Newdemo_vcr_state = ND_STATE_ONEFRAMEBACKWARD;
    else if ((Newdemo_vcr_state == ND_STATE_FASTFORWARD) || (Newdemo_vcr_state == ND_STATE_REWINDING))
        Newdemo_vcr_state = ND_STATE_PLAYBACK;
}

void do_weapon_n_item_stuff()
{
    int i;

    if (Controls.fire_flare_count > 0)
    {
        Controls.fire_flare_count = 0;
        if (allowed_to_fire_flare())
            Flare_create(ConsoleObject);
    }

    if (allowed_to_fire_missile() && Controls.fire_secondary_state)
        Global_missile_firing_count += Weapon_info[Secondary_weapon_to_weapon_info[Players[Player_num].secondary_weapon]].fire_count;

    if (Global_missile_firing_count) {
        do_missile_firing(0);
        Global_missile_firing_count--;
    }

    if (Controls.cycle_primary_count > 0)
    {
        for (i=0;i<Controls.cycle_primary_count;i++)
            CyclePrimary ();
        Controls.cycle_primary_count = 0;
    }
    if (Controls.cycle_secondary_count > 0)
    {
        for (i=0;i<Controls.cycle_secondary_count;i++)
            CycleSecondary ();
        Controls.cycle_secondary_count = 0;
    }
    if (Controls.select_weapon_count > 0)
    {
        Controls.select_weapon_count--;
        do_weapon_select(Controls.select_weapon_count>4?Controls.select_weapon_count-5:Controls.select_weapon_count,Controls.select_weapon_count>4?1:0);
        Controls.select_weapon_count = 0;
    }
    if (Global_missile_firing_count < 0)
        Global_missile_firing_count = 0;

    //	Drop proximity bombs.
    while (Controls.drop_bomb_count > 0)
    {
        do_missile_firing(1);
        Controls.drop_bomb_count--;
    }
}


extern void game_render_frame();

void format_time(char *str, int secs_int)
{
    int h, m, s;

    h = secs_int/3600;
    s = secs_int%3600;
    m = s / 60;
    s = s % 60;
    sprintf(str, "%1d:%02d:%02d", h, m, s );
}

extern int netplayerinfo_on;

//Process selected keys until game unpaused
int pause_handler(window *wind, d_event *event, char *msg)
{
    int key;

    switch (event->type)
    {
        case EVENT_WINDOW_ACTIVATED:
            game_flush_inputs();
            speedrun_set_gameplay(0);
            speedrun_pause_menu_set(1);
            break;

        case EVENT_KEY_COMMAND:
            key = event_key_get(event);

            switch (key)
            {
                case 0:
                    break;
                case KEY_ESC:
                    window_close(wind);
                    return 1;
                case KEY_F1:
                    show_help();
                    return 1;
                case KEY_PAUSE:
                    window_close(wind);
                    return 1;
                default:
                    break;
            }
            break;

        case EVENT_IDLE:
            menu_frame_delay();
            break;

        case EVENT_WINDOW_DRAW:
            show_boxed_message(msg, 1);
            break;

        case EVENT_WINDOW_CLOSE:
            speedrun_pause_menu_set(0);
            songs_resume();
            d_free(msg);
            break;

        default:
            break;
    }

    return 0;
}

int do_game_pause()
{
    char *msg;
    char total_time[9],level_time[9];

#ifdef NETWORK
    if (Game_mode & GM_MULTI)
    {
        netplayerinfo_on= !netplayerinfo_on;
        return(KEY_PAUSE);
    }
#endif

    MALLOC(msg, char, 1024);
    if (!msg)
        return 0;

    songs_pause();

    format_time(total_time, f2i(Players[Player_num].time_total) + Players[Player_num].hours_total*3600);
    format_time(level_time, f2i(Players[Player_num].time_level) + Players[Player_num].hours_level*3600);
    if (Newdemo_state!=ND_STATE_PLAYBACK)
        snprintf(msg,1024,"PAUSE\n\nSkill level:  %s\nHostages on board:  %d\nTime on level: %s\nTotal time in game: %s",MENU_DIFFICULTY_TEXT(Difficulty_level),Players[Player_num].hostages_on_board,level_time,total_time);
    else
          snprintf(msg,1024,"PAUSE\n\nSkill level:  %s\nHostages on board:  %d\n",MENU_DIFFICULTY_TEXT(Difficulty_level),Players[Player_num].hostages_on_board);
    set_screen_mode(SCREEN_MENU);

    if (!window_create(&grd_curscreen->sc_canvas, 0, 0, SWIDTH, SHEIGHT, (int (*)(window *, d_event *, void *))pause_handler, msg))
        d_free(msg);

    return 0 /*key*/;	// Keycode returning ripped out (kreatordxx)
}

int HandleEndlevelKey(int key)
{
    switch (key)
    {
        case KEY_COMMAND+KEY_P:
        case KEY_PAUSE:
            do_game_pause();
            return 1;

        case KEY_ESC:
            stop_endlevel_sequence();
            last_drawn_cockpit=-1;
            return 1;
    }

    return 0;
}

int is_key_rotate_event(d_event *event); 

int HandleDeathInput(d_event *event)
{
    if (event->type == EVENT_KEY_COMMAND)
    {
        int key = event_key_get(event);

        if (Player_exploded && !key_isfunc(key) && key != KEY_PAUSE && key)
            Death_sequence_aborted  = 1;		//Any key but func or modifier aborts
        if (key == KEY_ESC)
            if (ConsoleObject->flags & OF_EXPLODING)
                Death_sequence_aborted = 1;
    }

    if (Player_exploded && (event->type == EVENT_JOYSTICK_BUTTON_UP || event->type == EVENT_MOUSE_BUTTON_UP))
        Death_sequence_aborted = 1;

#ifdef NETWORK
    if((Game_mode & GM_NETWORK) && (Netgame.SpawnStyle == SPAWN_STYLE_PREVIEW)) {
        if(is_key_rotate_event(event)) {
            Death_sequence_aborted = 0; 
        }		
    }
#endif

    if (Death_sequence_aborted)
    {
        // Causes problems with joystick throttle -- joy_axis data is cleared, and will only
        // be updated when joystick moves (could be long enough for player to notice)
        //game_flush_inputs();
        return 1;
    }

    return 0;
}

// Alt+F7: Standard HUD -> Alternative #1 -> Alternative #2 -> No HUD (gameplay and demo playback)
static void cycle_hud_mode(void)
{
    PlayerCfg.HudMode=(PlayerCfg.HudMode+1)%GAUGE_HUD_NUMMODES;
    write_player_file();
    switch (PlayerCfg.HudMode)
    {
        case 0: HUD_init_message_literal(HM_DEFAULT, "Standard HUD"); break;
        case 1: HUD_init_message_literal(HM_DEFAULT, "Alternative HUD #1"); break;
        case 2: HUD_init_message_literal(HM_DEFAULT, "Alternative HUD #2"); break;
        case 3: HUD_init_message_literal(HM_DEFAULT, "No HUD"); break;
    }
}

int HandleDemoKey(int key)
{
    switch (key) {
        KEY_MAC(case KEY_COMMAND+KEY_1:)
        case KEY_F1:	show_newdemo_help();	break;
        KEY_MAC(case KEY_COMMAND+KEY_2:)
        case KEY_F2:	do_options_menu();	break;
        KEY_MAC(case KEY_COMMAND+KEY_3:)
        case KEY_F3:	toggle_cockpit();	break;
        case KEY_ALTED+KEY_F7:
        KEY_MAC(case KEY_COMMAND+KEY_ALTED+KEY_7:)
            cycle_hud_mode();	break;
        KEY_MAC(case KEY_COMMAND+KEY_4:)
        case KEY_F4:	Newdemo_show_percentage = !Newdemo_show_percentage; break;

        case KEY_F6:    Show_network_stats = ! Show_network_stats; break;

        KEY_MAC(case KEY_COMMAND+KEY_7:)
        case KEY_F7:
#ifdef NETWORK
            Show_kill_list = (Show_kill_list+1) % ((Newdemo_game_mode & GM_TEAM) ? 4 : 3);
#endif
            break;
        case KEY_ESC:
            if (GameArg.SysAutoDemo)
            {
                int choice;
                choice = nm_messagebox( NULL, 2, TXT_YES, TXT_NO, TXT_ABORT_AUTODEMO );
                if (choice == 0)
                    GameArg.SysAutoDemo = 0;
                else
                    break;
            }
            {
                int choice = nm_messagebox( NULL, 2, TXT_YES, TXT_NO, "Exit Demo Playback?" );
                if (choice == 0)
                    newdemo_stop_playback();
            }
            break;
        // Demo playback keys (play / pause, fast forward, rewind, frame modifier) are the pilot's own binds:
        // Controls > Observer controls. No fixed keys here, so no flight key is taken.

        KEY_MAC(case KEY_COMMAND+KEY_P:)
        case KEY_PAUSE:
            do_game_pause();
            break;

#ifdef macintosh
        case KEY_COMMAND + KEY_SHIFTED + KEY_3:
#endif
        case KEY_PRINT_SCREEN:
        {
            if (PlayerCfg.PRShot)
            {
                gr_set_current_canvas(NULL);
                render_frame(0);
                //gr_set_curfont(MEDIUM2_FONT);
                //gr_printf(SWIDTH-FSPACX(92),SHEIGHT-LINE_SPACING,"DXX-Rebirth\n");
                gr_flip();
                save_screen_shot(0);
            }
            else
            {
                int old_state;
                old_state = Newdemo_show_percentage;
                Newdemo_show_percentage = 0;
                game_render_frame_mono(0);
                if (GameArg.DbgUseDoubleBuffer)
                    gr_flip();
                save_screen_shot(0);
                Newdemo_show_percentage = old_state;
            }
            break;
        }
#ifndef NDEBUG
        case KEY_DEBUGGED + KEY_I:
            Newdemo_do_interpolate = !Newdemo_do_interpolate;
            HUD_init_message(HM_DEFAULT, "Demo playback interpolation %s", Newdemo_do_interpolate?"ON":"OFF");
            break;
        case KEY_DEBUGGED + KEY_K: {
            int how_many, c;
            char filename[FILENAME_LEN], num[16];
            newmenu_item m[6];

            filename[0] = '\0';
            m[ 0].type = NM_TYPE_TEXT; m[ 0].text = "output file name";
            m[ 1].type = NM_TYPE_INPUT;m[ 1].text_len = 8; m[1].text = filename;
            c = newmenu_do( NULL, NULL, 2, m, NULL, NULL );
            if (c == -2)
                break;
            strcat(filename, DEMO_EXT);
            num[0] = '\0';
            m[ 0].type = NM_TYPE_TEXT; m[ 0].text = "strip how many bytes";
            m[ 1].type = NM_TYPE_INPUT;m[ 1].text_len = 16; m[1].text = num;
            c = newmenu_do( NULL, NULL, 2, m, NULL, NULL );
            if (c == -2)
                break;
            how_many = atoi(num);
            if (how_many <= 0)
                break;
            newdemo_strip_frames(filename, how_many);

            break;
        }
#endif

        default:
            return 0;
    }

    return 1;
}

// Esc menu "Change Map" in single player (RETHINK): the same mission list and level prompt as the
// multiplayer host's; the picked level starts like New Game (fresh ship and stats, same difficulty)
static void single_change_map_picked(const char *filename, int num_levels)
{
	newmenu_item m[2];
	char info_text[80], num_text[10], mission[64];
	int choice, level;

	for (;;)
	{
		memset(m, 0, sizeof(m));
		if (num_levels > 0)
			sprintf(info_text, "%s %d", TXT_START_ANY_LEVEL, num_levels);
		else
			strcpy(info_text, TXT_SELECT_START_LEV);
		strcpy(num_text, "1");
		m[0].type = NM_TYPE_TEXT; m[0].text = info_text;
		m[1].type = NM_TYPE_INPUT; m[1].text_len = 10; m[1].text = num_text;

		choice = newmenu_do(NULL, TXT_SELECT_START_LEV, 2, m, NULL, NULL);
		if (choice == -1 || num_text[0] == 0)
			return;
		level = atoi(num_text);
		if (level > 0 && (num_levels <= 0 || level <= num_levels) && level <= MAX_LEVELS_PER_MISSION)
			break;
		nm_messagebox(NULL, 1, TXT_OK, TXT_INVALID_LEVEL);
	}

	if (Endlevel_sequence || (Game_mode & GM_MULTI) || !Game_wind)
		return;
	memset(mission, 0, sizeof(mission));
	strncpy(mission, filename, sizeof(mission) - 1);	// the mission list is freed when this menu closes
	if (d_stricmp(mission, Current_mission_filename) && !load_mission_by_name(mission))
	{
		nm_messagebox(NULL, 1, TXT_OK, "Mission '%s' not found.", mission);
		return;	// (the current mission stays loaded)
	}
	if (level > Last_level)
		level = Last_level;
	// hidden while loading, as the level warp cheat does
	window_set_visible(Game_wind, 0);
	StartNewGame(level);
	window_set_visible(Game_wind, 1);
}

static void single_change_map_start(void)
{
	select_mission_for_change_map("Change Map\n\nSelect mission", single_change_map_picked);
}

//this is for system-level keys, such as help, etc.
//returns 1 if screen changed
int HandleSystemKey(int key)
{
    if (!Player_is_dead)
        switch (key)
        {
            case KEY_ESC:
            {
                int choice;
                int allow_loadsave = !(Game_mode & GM_MULTI) || (Game_mode & GM_MULTI_COOP);
                // The host of a multiplayer game also gets "Change Map" (pick a mission and level), and so
                // does single player (not while a demo plays)
                int allow_change_map = ((Game_mode & GM_MULTI) ? multi_i_am_master() : Newdemo_state != ND_STATE_PLAYBACK) && !Endlevel_sequence;
                if (allow_change_map)
                    choice = allow_loadsave ?
                        nm_messagebox(NULL, 5, "Abort Game", TXT_OPTIONS_, "Save Game...", TXT_LOAD_GAME, "Change Map", "Game Menu") :
                        nm_messagebox(NULL, 3, "Abort Game", TXT_OPTIONS_, "Change Map", "Game Menu");
                else
                    choice = allow_loadsave ?
                        nm_messagebox(NULL, 4, "Abort Game", TXT_OPTIONS_, "Save Game...", TXT_LOAD_GAME, "Game Menu") :
                        nm_messagebox(NULL, 2, "Abort Game", TXT_OPTIONS_, "Game Menu");
                if (allow_change_map && choice == (allow_loadsave ? 4 : 2))
                {
                    if (Game_mode & GM_MULTI)
                        multi_change_map_start();
                    else
                        single_change_map_start();
                    return 1;
                }
                switch(choice)
                {
                    case 0: // Abort Game
                        speedrun_quit_to_menu();
                        window_close(Game_wind);
                        break;
                    case 1: // Options
                        HandleSystemKey(KEY_F2);
                        break;
                    case 2: // Save Game
                        HandleSystemKey(KEY_ALTED | KEY_F2);
                        break;
                    case 3: // Load Game
                        HandleSystemKey(KEY_ALTED | KEY_F3);
                        break;
                }
                return 1;
            }
        }

    switch (key)
    {
        KEY_MAC( case KEY_COMMAND+KEY_P: )
        case KEY_PAUSE:
            do_game_pause();	break;


#ifdef macintosh
        case KEY_COMMAND + KEY_SHIFTED + KEY_3:
#endif
        case KEY_PRINT_SCREEN:
        {
            if (PlayerCfg.PRShot)
            {
                gr_set_current_canvas(NULL);
                render_frame(0);
                //gr_set_curfont(MEDIUM2_FONT);
                //gr_printf(SWIDTH-FSPACX(92),SHEIGHT-LINE_SPACING,"DXX-Rebirth\n");
                gr_flip();
                save_screen_shot(0);
            }
            else
            {
                game_render_frame_mono(0);
                if(GameArg.DbgUseDoubleBuffer)
                    gr_flip();
                save_screen_shot(0);
            }
            break;
        }

        KEY_MAC(case KEY_COMMAND+KEY_1:)
        case KEY_F1:				if (Game_mode & GM_MULTI) show_netgame_help(); else show_help();	break;

        KEY_MAC(case KEY_COMMAND+KEY_2:)
        case KEY_F2:
            {
                do_options_menu();
                break;
            }


        KEY_MAC(case KEY_COMMAND+KEY_3:)
        case KEY_F3:
            if ((!Player_is_dead && Viewer->type == OBJ_PLAYER) ||
                // Alternatively, we can also toggle the cockpit while observing in first-person mode.
                (is_observer() && can_draw_observer_cockpit()))
            {
                toggle_cockpit();
            }
            break;

        KEY_MAC(case KEY_COMMAND+KEY_5:)
        case KEY_F5:
            if ( Newdemo_state == ND_STATE_RECORDING )
                newdemo_stop_recording(1, 1);
            else if ( Newdemo_state == ND_STATE_NORMAL )
                newdemo_start_recording(0);
            break;
#ifdef NETWORK
        KEY_MAC(case KEY_COMMAND+KEY_ALTED+KEY_4:)
        case KEY_ALTED + KEY_F4:
            Show_reticle_name = (Show_reticle_name+1)%2;
            break;

        KEY_MAC(case KEY_COMMAND+KEY_7:)
        case KEY_F7:
            Show_kill_list = (Show_kill_list+1) % ((Game_mode & GM_TEAM) ? 4 : 3);
            if (Game_mode & GM_MULTI)
                multi_sort_kill_list();
            break;

        KEY_MAC(case KEY_COMMAND+KEY_8:)
        case KEY_F8:
            multi_send_message_start();
            break;

        case KEY_F9:
        case KEY_F10:
        case KEY_F11:
        case KEY_F12:
            multi_send_macro(key);
            break;		// send taunt macros

#if defined(__APPLE__) || defined(macintosh)
        case KEY_9 + KEY_COMMAND:
            multi_send_macro(KEY_F9);
            break;
        case KEY_0 + KEY_COMMAND:
            multi_send_macro(KEY_F10);
            break;
        case KEY_1 + KEY_COMMAND + KEY_CTRLED:
            multi_send_macro(KEY_F11);
            break;
        case KEY_2 + KEY_COMMAND + KEY_CTRLED:
            multi_send_macro(KEY_F12);
            break;
#endif

        case KEY_SHIFTED + KEY_F9:
        case KEY_SHIFTED + KEY_F10:
        case KEY_SHIFTED + KEY_F11:
        case KEY_SHIFTED + KEY_F12:
            multi_define_macro(key);
            break;		// redefine taunt macros

#if defined(__APPLE__) || defined(macintosh)
        case KEY_9 + KEY_SHIFTED + KEY_COMMAND:
            multi_define_macro(KEY_F9);
            break;
        case KEY_0 + KEY_SHIFTED + KEY_COMMAND:
            multi_define_macro(KEY_F10);
            break;
        case KEY_1 + KEY_SHIFTED + KEY_COMMAND + KEY_CTRLED:
            multi_define_macro(KEY_F11);
            break;
        case KEY_2 + KEY_SHIFTED + KEY_COMMAND + KEY_CTRLED:
            multi_define_macro(KEY_F12);
            break;
#endif

#endif

        KEY_MAC(case KEY_COMMAND+KEY_SHIFTED+KEY_S:)
        KEY_MAC(case KEY_COMMAND+KEY_ALTED+KEY_2:)
        case KEY_ALTED+KEY_F2:
            if (!Player_is_dead)
                state_save_all( 0 );
            break;

        KEY_MAC(case KEY_COMMAND+KEY_S:)
        case KEY_ALTED+KEY_F1:
            if (!Player_is_dead)
                state_save_all(1);
            break;
        KEY_MAC(case KEY_COMMAND+KEY_O:)
        KEY_MAC(case KEY_COMMAND+KEY_ALTED+KEY_3:)
        case KEY_ALTED+KEY_F3:
            if (!((Game_mode & GM_MULTI) && !(Game_mode & GM_MULTI_COOP)))
                state_restore_all(1);
            break;

            /*
             * Jukebox hotkeys -- MD2211, 2007
             * Now for all music
             * ==============================================
             */
        case KEY_ALTED + KEY_SHIFTED + KEY_F9:
        KEY_MAC(case KEY_COMMAND+KEY_E:)
            if (GameCfg.MusicType == MUSIC_TYPE_REDBOOK)
            {
                songs_stop_all();
                RBAEjectDisk();
            }
            break;

        case KEY_ALTED + KEY_SHIFTED + KEY_F10:
        KEY_MAC(case KEY_COMMAND+KEY_UP:)
        KEY_MAC(case KEY_COMMAND+KEY_DOWN:)
            songs_pause_resume();
            break;

        case KEY_MINUS + KEY_ALTED:
        case KEY_ALTED + KEY_SHIFTED + KEY_F11:
        KEY_MAC(case KEY_COMMAND+KEY_LEFT:)
            songs_play_level_song( Current_level_num, -1 );
            break;
        case KEY_EQUAL + KEY_ALTED:
        case KEY_ALTED + KEY_SHIFTED + KEY_F12:
        KEY_MAC(case KEY_COMMAND+KEY_RIGHT:)
            songs_play_level_song( Current_level_num, 1 );
            break;

        default:
            return 0;
            break;
    }

    return 1;
}

static void cycle_observed_player(int direction, int allow_free_observer)
{
    int new_obs = Current_obs_player;
    int i;

    for (i = 0; i < MAX_PLAYERS; i++)
    {
        new_obs = (MAX_PLAYERS + new_obs + direction) % MAX_PLAYERS;
        if (new_obs == OBSERVER_PLAYER_ID)
        {
            if (allow_free_observer) {
                reset_obs();
                return;
            }
            continue;
        }
        if (Players[new_obs].connected == CONNECT_PLAYING &&
            !(Netgame.host_is_obs && new_obs == 0))
        {
            set_obs(new_obs);
            return;
        }
    }

    if (allow_free_observer)
        reset_obs();
}

static int handle_observer_control_event(d_event *event)
{
    int action = kconfig_observer_action(event);

    if (!action || !is_observer() || action > OBSERVER_CONTROL_TOGGLE_MODE)
        return 0;
    // free flight: a key that is also a flight key flies, it does not act as an observer bind
    if (!is_observing_player() && kconfig_key_is_flight(event))
        return 0;

    if (action == OBSERVER_CONTROL_TOGGLE_MODE)
    {
        if (is_observing_player())
        {
            if (Obs_at_distance == 0)
            {
                HUD_init_message_literal(HM_MULTI, "Observing third person.");
                Obs_at_distance = 1;
                last_drawn_cockpit = -1;
                init_cockpit();
            }
            else
            {
                reset_obs();
            }
        }
        else
        {
            cycle_observed_player(1, 0);
            HUD_init_message_literal(HM_MULTI, "Observing first person.");
            Obs_at_distance = 0;
            last_drawn_cockpit = -1;
            init_cockpit();
        }
        return 1;
    }

    // Previous / Next player: always, also from free flight (it then picks a player to follow)
    cycle_observed_player(action == OBSERVER_CONTROL_PREVIOUS_PLAYER ? -1 : 1, 0);
    return 1;
}

int HandleGameKey(int key)
{
    switch (key) {
        case KEY_DEBUGGED + KEY_C:
            // the cheat menu (Delete+C): only with -cheatmenu in d1x.ini, and never in a netgame
            if (GameArg.DbgCheatMenu && !(Game_mode & GM_MULTI))
                do_cheat_menu();
            else
                return 0;
            break;
        case KEY_ALTED+KEY_F7:
        KEY_MAC(case KEY_COMMAND+KEY_ALTED+KEY_7:)
            cycle_hud_mode();
            break;

#ifdef NETWORK
        KEY_MAC(case KEY_COMMAND+KEY_6:)
        case KEY_F6:
            if (Netgame.RefusePlayers && WaitForRefuseAnswer)
            {
                RefuseThisPlayer=1;
                HUD_init_message_literal(HM_MULTI, "Player accepted!");
            } else {
                Show_network_stats = ! Show_network_stats; 
            }
            break;
        case KEY_ALTED + KEY_1:
            if (Netgame.RefusePlayers && WaitForRefuseAnswer && (Game_mode & GM_TEAM))
                {
                    RefuseThisPlayer=1;
                    HUD_init_message_literal(HM_MULTI, "Player accepted!");
                    RefuseTeam=1;
                    game_flush_inputs();
                }
            break;
        case KEY_ALTED + KEY_2:
            if (Netgame.RefusePlayers && WaitForRefuseAnswer && (Game_mode & GM_TEAM))
                {
                    RefuseThisPlayer=1;
                    HUD_init_message_literal(HM_MULTI, "Player accepted!");
                    RefuseTeam=2;
                    game_flush_inputs();
                }
            break;
        case KEY_CTRLED + KEY_1:
        case KEY_CTRLED + KEY_2:
        case KEY_CTRLED + KEY_3:
        case KEY_CTRLED + KEY_4:
        case KEY_CTRLED + KEY_5:
        case KEY_CTRLED + KEY_6:
        case KEY_CTRLED + KEY_7:
            if (Newdemo_state == ND_STATE_PLAYBACK && is_observer())
                return newdemo2_handle_observer_key(key);
            if (is_observer())
                set_obs(key - KEY_CTRLED - KEY_1);
            break;
        case KEY_CTRLED + KEY_8:
            if (Newdemo_state == ND_STATE_PLAYBACK && is_observer())
                return newdemo2_handle_observer_key(key);
            if (is_observer())
                reset_obs();
            break;
        case KEY_CTRLED + KEY_9:
            if (Newdemo_state == ND_STATE_PLAYBACK && is_observer())
                return newdemo2_handle_observer_key(key);
            if (is_observer())
                cycle_observed_player(-1, 1);
            break;
        case KEY_CTRLED + KEY_0:
            if (Newdemo_state == ND_STATE_PLAYBACK && is_observer())
                return newdemo2_handle_observer_key(key);
            if (is_observer())
                cycle_observed_player(1, 1);
            break;
        case KEY_CTRLED + KEY_MINUS:
            if (Newdemo_state == ND_STATE_PLAYBACK && is_observer())
                return newdemo2_handle_observer_key(key);
            if (is_observer())
                if (Obs_at_distance && is_observing_player()) {
                    HUD_init_message_literal(HM_MULTI, "Observing first person.");
                    Obs_at_distance = 0;
                    init_cockpit();
                }
            break;
        case KEY_CTRLED + KEY_EQUAL:
            if (Newdemo_state == ND_STATE_PLAYBACK && is_observer())
                return newdemo2_handle_observer_key(key);
            if (is_observer())
                if (!Obs_at_distance && is_observing_player()) {
                    HUD_init_message_literal(HM_MULTI, "Observing third person.");
                    Obs_at_distance = 1;
                    init_cockpit();
                }
            break;
#endif

        default:
            return 0;
            break;

    }	 //switch (key)

    return 1;
}

//	--------------------------------------------------------------------------
//	Detonate reactor.
//	Award player all powerups in mine.
//	Place player just outside exit.
//	Kill all bots in mine.
//	Yippee!!
void kill_and_so_forth(void)
{
    int     i, j;
    vms_vector exit_fvec;

    HUD_init_message_literal(HM_DEFAULT, "Killing, awarding, etc.!");

    for (i=0; i<=Highest_object_index; i++) {
        switch (Objects[i].type) {
            case OBJ_ROBOT:
                Objects[i].flags |= OF_EXPLODING|OF_SHOULD_BE_DEAD;
                break;
            case OBJ_POWERUP:
                do_powerup(&Objects[i]);
                break;
        }
    }

    do_controlcen_destroyed_stuff(NULL);

    for (i=0; i<Num_triggers; i++) {
        if (Triggers[i].flags == TRIGGER_EXIT) {
            for (j=0; j<Num_walls; j++) {
                if (Walls[j].trigger == i) {
                    compute_segment_center(&ConsoleObject->pos, &Segments[Walls[j].segnum]);
#ifdef COMPACT_SEGS
                    get_side_normal(&Segments[Walls[j].segnum], Walls[j].sidenum, 0, &exit_fvec);
#else
                    exit_fvec = Segments[Walls[j].segnum].sides[Walls[j].sidenum].normals[0];
#endif
                    vm_vec_negate(&exit_fvec);
                    vm_vector_2_matrix(&ConsoleObject->orient, &exit_fvec, NULL, NULL);
                    obj_relink(ConsoleObject-Objects,Walls[j].segnum);
                    goto kasf_done;
                }
            }
        }
    }

kasf_done: ;

}

//#ifndef RELEASE
//int HandleTestKey(int key)
//{
//	switch (key)
//	{
//
//#ifdef SHOW_EXIT_PATH
//		case KEY_DEBUGGED+KEY_1:	create_special_path();	break;
//#endif
//
//		case KEY_DEBUGGED+KEY_Y:
//			do_controlcen_destroyed_stuff(NULL);
//			break;
//		case KEY_BACKSP:
//		case KEY_CTRLED+KEY_BACKSP:
//		case KEY_ALTED+KEY_BACKSP:
//		case KEY_SHIFTED+KEY_BACKSP:
//		case KEY_SHIFTED+KEY_ALTED+KEY_BACKSP:
//		case KEY_CTRLED+KEY_ALTED+KEY_BACKSP:
//		case KEY_SHIFTED+KEY_CTRLED+KEY_BACKSP:
//		case KEY_SHIFTED+KEY_CTRLED+KEY_ALTED+KEY_BACKSP:
//
//			Int3(); break;
//
//		case KEY_DEBUGGED+KEY_S:				digi_reset(); break;
//
//		case KEY_DEBUGGED+KEY_P:
//			if (Game_suspended & SUSP_ROBOTS)
//				Game_suspended &= ~SUSP_ROBOTS;		//robots move
//			else
//				Game_suspended |= SUSP_ROBOTS;		//robots don't move
//			break;
//
//
//
//		case KEY_DEBUGGED+KEY_K:	Players[Player_num].shields = 1;	break;							//	a virtual kill
//		case KEY_DEBUGGED+KEY_SHIFTED + KEY_K:  Players[Player_num].shields = -1;	 break;  //	an actual kill
//		case KEY_DEBUGGED+KEY_X: Players[Player_num].lives++; break; // Extra life cheat key.
//		case KEY_DEBUGGED+KEY_H:
//			if (Player_is_dead)
//				return 0;
//
//			Players[Player_num].flags ^= PLAYER_FLAGS_CLOAKED;
//			if (Players[Player_num].flags & PLAYER_FLAGS_CLOAKED) {
//#ifdef NETWORK
//				if (Game_mode & GM_MULTI)
//					multi_send_cloak();
//#endif
//				ai_do_cloak_stuff();
//				Players[Player_num].cloak_time = GameTime64;
//			}
//			break;
//
//
//		case KEY_DEBUGGED+KEY_R:
//			cheats.robotfiringsuspended = !cheats.robotfiringsuspended;
//			break;
//
//#ifdef EDITOR		//editor-specific functions
//
//		case KEY_E + KEY_DEBUGGED:
//			window_set_visible(Game_wind, 0);	// don't let the game do anything while we set the editor up
//			init_editor();
//			window_close(Game_wind);
//			break;
//		case KEY_C + KEY_SHIFTED + KEY_DEBUGGED:
//			if (!Player_is_dead && !( Game_mode & GM_MULTI ))
//				move_player_2_segment(Cursegp,Curside);
//			break;   //move eye to curseg
//
//
//		case KEY_DEBUGGED+KEY_W:	draw_world_from_game(); break;
//
//		#endif  //#ifdef EDITOR
//
//		case KEY_DEBUGGED+KEY_LAPOSTRO: Show_view_text_timer = 0x30000; object_goto_next_viewer(); break;
//		case KEY_DEBUGGED+KEY_SHIFTED+KEY_LAPOSTRO: Viewer=ConsoleObject; break;
//		case KEY_DEBUGGED+KEY_O: toggle_outline_mode(); break;
//		case KEY_DEBUGGED+KEY_T:
//			*Toggle_var = !*Toggle_var;
//			break;
//		case KEY_DEBUGGED + KEY_L:
//			if (++Lighting_on >= 2) Lighting_on = 0; break;
//		case KEY_DEBUGGED + KEY_SHIFTED + KEY_L:
//			Beam_brightness=0x38000-Beam_brightness; break;
//		case KEY_PAD5: slew_stop(); break;
//
//#ifndef NDEBUG
//		case KEY_DEBUGGED + KEY_F11: play_test_sound(); break;
//		case KEY_DEBUGGED + KEY_SHIFTED+KEY_F11: advance_sound(); play_test_sound(); break;
//#endif
//
//		case KEY_DEBUGGED + KEY_M:
//			Debug_spew = !Debug_spew;
//			if (Debug_spew) {
//				HUD_init_message_literal(HM_DEFAULT,  "Debug Spew: ON" );
//			} else {
//				HUD_init_message_literal(HM_DEFAULT,  "Debug Spew: OFF" );
//			}
//			break;
//
//		case KEY_DEBUGGED + KEY_C:
//			do_cheat_menu();
//			break;
//		case KEY_DEBUGGED + KEY_SHIFTED + KEY_A:
//			do_megawow_powerup(10);
//			break;
//		case KEY_DEBUGGED + KEY_A:	{
//			do_megawow_powerup(200);
//				break;
//		}
//
//		case KEY_DEBUGGED+KEY_SPACEBAR:		//KEY_F7:				// Toggle physics flying
//			slew_stop();
//		
//			game_flush_inputs();
//			if ( ConsoleObject->control_type != CT_FLYING ) {
//				fly_init(ConsoleObject);
//				Game_suspended &= ~SUSP_ROBOTS;	//robots move
//			} else {
//				slew_init(ConsoleObject);			//start player slewing
//				Game_suspended |= SUSP_ROBOTS;	//robots don't move
//			}
//			break;
//
//		case KEY_DEBUGGED+KEY_COMMA: Render_zoom = fixmul(Render_zoom,62259); break;
//		case KEY_DEBUGGED+KEY_PERIOD: Render_zoom = fixmul(Render_zoom,68985); break;
//
//		#ifndef NDEBUG
//		case KEY_DEBUGGED+KEY_D:
//			if ((GameArg.DbgUseDoubleBuffer = !GameArg.DbgUseDoubleBuffer)!=0)
//				init_cockpit();
//			break;
//		#endif
//
//#ifdef EDITOR
//		case KEY_DEBUGGED+KEY_Q:
//			stop_time();
//			dump_used_textures_all();
//			start_time();
//			break;
//#endif
//
//		case KEY_DEBUGGED+KEY_B: {
//			newmenu_item m;
//			char text[FILENAME_LEN]="";
//			int item;
//			m.type=NM_TYPE_INPUT; m.text_len = FILENAME_LEN; m.text = text;
//			item = newmenu_do( NULL, "Briefing to play?", 1, &m, NULL, NULL );
//			if (item != -1) {
//				do_briefing_screens(text,1);
//			}
//			break;
//		}
//
//		case KEY_DEBUGGED+KEY_SHIFTED+KEY_B:
//			if (Player_is_dead)
//				return 0;
//
//			kill_and_so_forth();
//			break;
//		case KEY_DEBUGGED+KEY_G:
//			GameTime64 = (0x7fffffffffffffffLL) - (F1_0*10);
//			HUD_init_message(HM_DEFAULT, "GameTime %li - Reset in 10 seconds!", GameTime64);
//			break;
//		default:
//			return 0;
//			break;
//	}
//
//	return 1;
//}
//#endif		//#ifndef RELEASE

//	Cheat functions ------------------------------------------------------------
#define CHEAT_MAX_LEN 15
#define NUM_CHEATS    16

typedef struct cheat_code
{
    char *string;
    int *stateptr;
} __pack__ cheat_code;

cheat_code cheat_codes[NUM_CHEATS] = {
    { "gabbagabbahey", &cheats.enabled },
    { "scourge", &cheats.wowie },
    { "bigred", &cheats.wowie2 },
    { "mitzi", &cheats.allkeys },
    { "racerx", &cheats.invul },
    { "guile", &cheats.cloak },
    { "twilight", &cheats.shields },
    { "poboys", &cheats.killreactor },
    { "flash", &cheats.exitpath },
    { "farmerjoe", &cheats.levelwarp },
    { "bruin", &cheats.extralife },
    { "astral", &cheats.ghostphysics },
    { "porgys", &cheats.rapidfire },
    { "buggin", &cheats.turbo },
    { "ahimsa", &cheats.robotfiringsuspended },
    { "bittersweet", &cheats.acid },
};

// Typing "frametime" toggles the FPS counter (the Graphics menu "FPS Counter" option). Not a cheat: no cheat
// flag, score kept, and it works in single player, multiplayer and demo playback.
static int frametime_code(unsigned char ch)
{
    static const char code[] = "frametime";
    enum { len = sizeof(code) - 1 };
    static char buf[len];

    memmove(buf, buf + 1, len - 1);
    buf[len - 1] = ch;
    if (d_strnicmp(buf, code, len) != 0)
        return 0;

    memset(buf, 0, len);
    GameCfg.FPSIndicator = !GameCfg.FPSIndicator;
    HUD_init_message(HM_DEFAULT, "FPS Counter %s", GameCfg.FPSIndicator ? TXT_ON : TXT_OFF);
    return 1;
}

int FinalCheats(unsigned char ch)
{
    static char cheat_buffer[CHEAT_MAX_LEN] = "AAAAAAAAAAAAAAA";
    int i = 0, gotcha = 0;

    if (Game_mode & GM_MULTI)
        return 0;

    for (i = 1; i < CHEAT_MAX_LEN; i++)
        cheat_buffer[i-1] = cheat_buffer[i];
    cheat_buffer[CHEAT_MAX_LEN-1] = ch;
    for (i = 0; i < NUM_CHEATS; i++)
    {
        int cheatlen = strlen(cheat_codes[i].string);
        Assert(cheatlen <= CHEAT_MAX_LEN);
        if (d_strnicmp(cheat_codes[i].string, cheat_buffer+CHEAT_MAX_LEN-cheatlen, cheatlen)==0)
        {
            if (!cheats.enabled && *cheat_codes[i].stateptr != cheats.enabled)
                break;
            if (!cheats.enabled)
                HUD_init_message(HM_DEFAULT, TXT_CHEATS_ENABLED);
            *cheat_codes[i].stateptr = !*cheat_codes[i].stateptr;
            cheats.enabled = 1;
            digi_play_sample( SOUND_CHEATER, F1_0);
            Players[Player_num].score = 0;
            gotcha = i;
            break;
        }
    }
    
    if (!gotcha)
        return 0;

    if (cheat_codes[gotcha].stateptr == &cheats.wowie)
    {
        HUD_init_message_literal(HM_DEFAULT, TXT_WOWIE_ZOWIE);

        Players[Player_num].primary_weapon_flags |= 0xff ^ (HAS_PLASMA_FLAG | HAS_FUSION_FLAG);
        Players[Player_num].secondary_weapon_flags |= 0xff ^ (HAS_SMART_FLAG | HAS_MEGA_FLAG);

        for (i=0; i<3; i++)
            Players[Player_num].primary_ammo[i] = Primary_ammo_max[i];
        for (i=0; i<3; i++)
            Players[Player_num].secondary_ammo[i] = Secondary_ammo_max[i];

        if (Newdemo_state == ND_STATE_RECORDING)
            newdemo_record_laser_level(Players[Player_num].laser_level, MAX_LASER_LEVEL);

        Players[Player_num].energy = MAX_ENERGY;
        Players[Player_num].laser_level = MAX_LASER_LEVEL;
        Players[Player_num].flags |= PLAYER_FLAGS_QUAD_LASERS;
        update_laser_weapon_info();
    }

    if (cheat_codes[gotcha].stateptr == &cheats.wowie2)
    {
        HUD_init_message(HM_DEFAULT, "SUPER %s",TXT_WOWIE_ZOWIE);

        Players[Player_num].primary_weapon_flags = 0xff;
        Players[Player_num].secondary_weapon_flags = 0xff;

        for (i=0; i<MAX_PRIMARY_WEAPONS; i++)
            Players[Player_num].primary_ammo[i] = Primary_ammo_max[i];
        for (i=0; i<MAX_SECONDARY_WEAPONS; i++)
            Players[Player_num].secondary_ammo[i] = Secondary_ammo_max[i];

        if (Newdemo_state == ND_STATE_RECORDING)
            newdemo_record_laser_level(Players[Player_num].laser_level, MAX_LASER_LEVEL);

        Players[Player_num].energy = MAX_ENERGY;
        Players[Player_num].laser_level = MAX_LASER_LEVEL;
        Players[Player_num].flags |= PLAYER_FLAGS_QUAD_LASERS;
        update_laser_weapon_info();
    }

    if (cheat_codes[gotcha].stateptr == &cheats.allkeys)
    {
        HUD_init_message_literal(HM_DEFAULT, TXT_ALL_KEYS);
        Players[Player_num].flags |= PLAYER_FLAGS_BLUE_KEY | PLAYER_FLAGS_RED_KEY | PLAYER_FLAGS_GOLD_KEY;
    }

    if (cheat_codes[gotcha].stateptr == &cheats.invul)
    {
        Players[Player_num].flags ^= PLAYER_FLAGS_INVULNERABLE;
        HUD_init_message(HM_DEFAULT, "%s %s!", TXT_INVULNERABILITY, (Players[Player_num].flags&PLAYER_FLAGS_INVULNERABLE)?TXT_ON:TXT_OFF);
        Players[Player_num].invulnerable_time = GameTime64+i2f(1000);
    }

    if (cheat_codes[gotcha].stateptr == &cheats.cloak)
    {
        Players[Player_num].flags ^= PLAYER_FLAGS_CLOAKED;
        HUD_init_message(HM_DEFAULT, "%s %s!", TXT_CLOAK, (Players[Player_num].flags&PLAYER_FLAGS_CLOAKED)?TXT_ON:TXT_OFF);
        if (Players[Player_num].flags & PLAYER_FLAGS_CLOAKED)
        {
            ai_do_cloak_stuff();
            Players[Player_num].cloak_time = GameTime64;
        }
    }

    if (cheat_codes[gotcha].stateptr == &cheats.shields)
    {
        HUD_init_message_literal(HM_DEFAULT, TXT_FULL_SHIELDS);
        Players[Player_num].shields = MAX_SHIELDS;
    }

    if (cheat_codes[gotcha].stateptr == &cheats.extralife)
    {
        if (Players[Player_num].lives<50)
        {
            Players[Player_num].lives++;
            HUD_init_message_literal(HM_DEFAULT, "Extra life!");
        }
    }

    if (cheat_codes[gotcha].stateptr == &cheats.killreactor)
    {
        kill_and_so_forth();
    }

    if (cheat_codes[gotcha].stateptr == &cheats.exitpath)
    {
#ifdef SHOW_EXIT_PATH
        if (create_special_path())
            HUD_init_message_literal(HM_DEFAULT, "Exit path illuminated!");
#endif
    }

    if (cheat_codes[gotcha].stateptr == &cheats.levelwarp)
    {
        newmenu_item m;
        char text[10]="";
        int new_level_num;
        int item;
        *cheat_codes[gotcha].stateptr = 0;
        m.type=NM_TYPE_INPUT; m.text_len = 10; m.text = text;
        item = newmenu_do( NULL, TXT_WARP_TO_LEVEL, 1, &m, NULL, NULL );
        if (item != -1) {
            new_level_num = atoi(m.text);
            if (new_level_num!=0 && new_level_num>=0 && new_level_num<=Last_level)
            {
                window_set_visible(Game_wind, 0);
                StartNewLevel(new_level_num);
                window_set_visible(Game_wind, 1);
            }
        }
    }

    if (cheat_codes[gotcha].stateptr == &cheats.ghostphysics)
    {
        HUD_init_message(HM_DEFAULT, "%s %s!", "Ghosty mode", cheats.ghostphysics?TXT_ON:TXT_OFF);
    }

    if (cheat_codes[gotcha].stateptr == &cheats.rapidfire)
    {
        do_megawow_powerup(200);
    }

    if (cheat_codes[gotcha].stateptr == &cheats.turbo)
    {
        HUD_init_message(HM_DEFAULT, "%s %s!", "Turbo mode", cheats.turbo?TXT_ON:TXT_OFF);
    }

    if (cheat_codes[gotcha].stateptr == &cheats.robotfiringsuspended)
    {
        HUD_init_message(HM_DEFAULT, "Robot firing %s!", cheats.robotfiringsuspended?TXT_OFF:TXT_ON);
    }

    if (cheat_codes[gotcha].stateptr == &cheats.acid)
    {
        HUD_init_message_literal(HM_DEFAULT, cheats.acid?"Going up!":"Coming down!");
    }

    return 1;
}

// Internal Cheat Menu (-cheatmenu, Delete+C)
void do_cheat_menu()
{
	int mmn;
	newmenu_item mm[16];
	char score_text[21];

	sprintf( score_text, "%d", Players[Player_num].score );

	mm[0].type=NM_TYPE_CHECK; mm[0].value=Players[Player_num].flags & PLAYER_FLAGS_INVULNERABLE; mm[0].text="Invulnerability";
	mm[1].type=NM_TYPE_CHECK; mm[1].value=Players[Player_num].flags & PLAYER_FLAGS_CLOAKED; mm[1].text="Cloaked";
	mm[2].type=NM_TYPE_CHECK; mm[2].value=0; mm[2].text="All keys";
	mm[3].type=NM_TYPE_NUMBER; mm[3].value=f2i(Players[Player_num].energy); mm[3].text="% Energy"; mm[3].min_value=0; mm[3].max_value=200;
	mm[4].type=NM_TYPE_NUMBER; mm[4].value=f2i(Players[Player_num].shields); mm[4].text="% Shields"; mm[4].min_value=0; mm[4].max_value=200;
	mm[5].type=NM_TYPE_TEXT; mm[5].text = "Score:";
	mm[6].type=NM_TYPE_INPUT; mm[6].text_len = 10; mm[6].text = score_text;
	mm[7].type=NM_TYPE_RADIO; mm[7].value=(Players[Player_num].laser_level==0); mm[7].group=0; mm[7].text="Laser level 1";
	mm[8].type=NM_TYPE_RADIO; mm[8].value=(Players[Player_num].laser_level==1); mm[8].group=0; mm[8].text="Laser level 2";
	mm[9].type=NM_TYPE_RADIO; mm[9].value=(Players[Player_num].laser_level==2); mm[9].group=0; mm[9].text="Laser level 3";
	mm[10].type=NM_TYPE_RADIO; mm[10].value=(Players[Player_num].laser_level==3); mm[10].group=0; mm[10].text="Laser level 4";
	mm[11].type=NM_TYPE_NUMBER; mm[11].value=Players[Player_num].secondary_ammo[CONCUSSION_INDEX]; mm[11].text="Missiles"; mm[11].min_value=0; mm[11].max_value=200;

	mmn = newmenu_do("Wimp Menu",NULL,12, mm, NULL, NULL );

	if (mmn > -1 )  {
		if ( mm[0].value )  {
			Players[Player_num].flags |= PLAYER_FLAGS_INVULNERABLE;
			Players[Player_num].invulnerable_time = GameTime64+i2f(1000);
		} else
			Players[Player_num].flags &= ~PLAYER_FLAGS_INVULNERABLE;
		if ( mm[1].value )
		{
			Players[Player_num].flags |= PLAYER_FLAGS_CLOAKED;
			#ifdef NETWORK
			if (Game_mode & GM_MULTI)
				multi_send_cloak();
			#endif
			ai_do_cloak_stuff();
			Players[Player_num].cloak_time = GameTime64;
		}
		else
			Players[Player_num].flags &= ~PLAYER_FLAGS_CLOAKED;

		if (mm[2].value) Players[Player_num].flags |= PLAYER_FLAGS_BLUE_KEY | PLAYER_FLAGS_RED_KEY | PLAYER_FLAGS_GOLD_KEY;
		Players[Player_num].energy=i2f(mm[3].value);
		Players[Player_num].shields=i2f(mm[4].value);
		Players[Player_num].score = atoi(mm[6].text);
		if (mm[7].value) Players[Player_num].laser_level=0;
		if (mm[8].value) Players[Player_num].laser_level=1;
		if (mm[9].value) Players[Player_num].laser_level=2;
		if (mm[10].value) Players[Player_num].laser_level=3;
		Players[Player_num].secondary_ammo[CONCUSSION_INDEX] = mm[11].value;
		init_gauges();
	}
}



//	Testing functions ----------------------------------------------------------

#ifndef NDEBUG
//	Sounds for testing

int test_sound_num = 0;
int sound_nums[] = {10,11,20,21,30,31,32,33,40,41,50,51,60,61,62,70,80,81,82,83,90,91};

#define N_TEST_SOUNDS (sizeof(sound_nums) / sizeof(*sound_nums))


void advance_sound()
{
    if (++test_sound_num == N_TEST_SOUNDS)
        test_sound_num=0;

}


int     Test_sound = 251;

void play_test_sound()
{

    // -- digi_play_sample(sound_nums[test_sound_num], F1_0);
    digi_play_sample(Test_sound, F1_0);
}

#endif  //ifndef NDEBUG

// Place the observer camera. Run once per frame, after the frame's network and object updates and just before
// rendering, so the camera and the observed ship are both taken from the same final position.
void observer_camera_update(void)
{
    if (is_observer() && Newdemo_state < ND_STATE_PLAYBACK) {
        // Force the observer to a certain camera based on whether they are freely observing or observing a specific player.
        if (is_observing_player()) {
            // We're observing a player directly, and need to interpolate the position and orientation.  Check to see if the real position has updated, and accumulate Last_real_update time.
            if (vm_vec_equal(&Real_raw_pos, &Objects[Players[Current_obs_player].objnum].pos) && vm_mat_equal(&Real_raw_orient, &Objects[Players[Current_obs_player].objnum].orient)) {
                Last_real_update += FrameTime;
            } else {

                Real_raw_pos = Objects[Players[Current_obs_player].objnum].pos;
                Real_raw_orient = Objects[Players[Current_obs_player].objnum].orient;
                Real_pos = Real_raw_pos;
                Real_orient = Real_raw_orient;
                Last_real_update = 0;

                // If we're observing at a distance, move the camera accordingly.
                if (Obs_at_distance == 1) {
                    int dist = PlayerCfg.ObsIncreaseThirdPersonDist[get_observer_game_mode()] ? -30 : -20;
                    vms_vector move = ZERO_VECTOR;
                    vm_vec_copy_scale(&move, &Real_orient.fvec, F1_0 * dist);
                    Real_pos.x += move.x;
                    Real_pos.y += move.y;
                    Real_pos.z += move.z;
                    // and a little above the ship's back (4 units), like a chase cam (not straight behind its engines)
                    vm_vec_scale_add2(&Real_pos, &Real_orient.uvec, F1_0 * 4);

                    // Stop the camera at the first wall behind the ship, so it stays inside the mine.
                    object *obs_obj = &Objects[Players[Current_obs_player].objnum];
                    fvi_query fq;
                    fvi_info hit_data;
                    fq.p0 = &Real_raw_pos;
                    fq.p1 = &Real_pos;
                    fq.startseg = obs_obj->segnum;
                    fq.rad = F1_0;
                    fq.thisobjnum = obs_obj - Objects;
                    fq.ignore_obj_list = NULL;
                    fq.flags = FQ_TRANSWALL;
                    int hit_type = find_vector_intersection(&fq, &hit_data);
                    if (hit_type == HIT_WALL)
                        Real_pos = hit_data.hit_pnt;
                    else if (hit_type == HIT_BAD_P0)
                        Real_pos = Real_raw_pos;
                }
            }

            // The observed ship is already interpolated every frame (multi_interp_update_remote), so the camera follows it
            // rigidly. A lagging chase here made the ship and the camera move out of step (ghosting and jitter).
            fix sample_time = 0;
            
            if (sample_time <= Last_real_update) {
                // We haven't updated the real position within the sample time, so just update position and orientation as normal.
                ConsoleObject->pos = Real_pos;
                ConsoleObject->orient = Real_orient;
            } else {
                // Determine how close we should get to the real position and orientation, and update the console object accordingly.
                fix factor;
                fix remaining = sample_time - Last_real_update;
                if (remaining <= 0) {
                    factor = F1_0;
                } else {
                    factor = fixdiv(FrameTime, remaining);
                    if (factor > F1_0) {
                        factor = F1_0;
                    }
                    if (factor < 0) {
                        factor = 0;
                    }
                }

                vms_vector  fvec1, fvec2, rvec1, rvec2;
                fix         mag1;

                // Update orientation.
                fvec1 = ConsoleObject->orient.fvec;
                vm_vec_scale(&fvec1, F1_0-factor);
                fvec2 = Real_orient.fvec;
                vm_vec_scale(&fvec2, factor);
                vm_vec_add2(&fvec1, &fvec2);
                mag1 = vm_vec_normalize_quick(&fvec1);
                if (mag1 > F1_0/256) {
                    rvec1 = ConsoleObject->orient.rvec;
                    vm_vec_scale(&rvec1, F1_0-factor);
                    rvec2 = Real_orient.rvec;
                    vm_vec_scale(&rvec2, factor);
                    vm_vec_add2(&rvec1, &rvec2);
                    vm_vec_normalize_quick(&rvec1); // Note: Doesn't matter if this is null, if null, vm_vector_2_matrix will just use fvec1
                    vm_vector_2_matrix(&ConsoleObject->orient, &fvec1, NULL, &rvec1);
                }

                // Update position.
                vms_vector vec_diff;
                vm_vec_sub(&vec_diff, &Real_pos, &ConsoleObject->pos);
                vm_vec_scale(&vec_diff, factor);
                
                vm_vec_add2(&ConsoleObject->pos, &vec_diff);
            }

            // The camera moved, so its segment must follow or the view renders from the wrong place.
            if (Obs_at_distance == 1)
                update_object_seg(ConsoleObject);
            else {
                // First person: the camera sits on the ship, so it takes the ship's segment.
                const int ship_seg = Objects[Players[Current_obs_player].objnum].segnum;

                if (ship_seg >= 0 && ConsoleObject->segnum != ship_seg)
                    obj_relink(ConsoleObject - Objects, ship_seg);
            }
        } else {
            // If we're freely observing, just update position and orientation as normal.
            ConsoleObject->pos = Objects[Players[Current_obs_player].objnum].pos;
            ConsoleObject->orient = Objects[Players[Current_obs_player].objnum].orient;
            {
                const int ship_seg = Objects[Players[Current_obs_player].objnum].segnum;

                if (ship_seg >= 0 && ConsoleObject->segnum != ship_seg)
                    obj_relink(ConsoleObject - Objects, ship_seg);
            }
        }
    }
}

int ReadControls(d_event *event)
{
    int key;
    static ubyte exploding_flag=0;

    Player_fired_laser_this_frame=-1;

    if (Player_exploded) {
        if (exploding_flag==0)  {
            exploding_flag = 1;			// When player starts exploding, clear all input devices...
            game_flush_inputs();
        }
    } else {
        exploding_flag=0;
    }
    if (Player_is_dead && !( (Game_mode & GM_MULTI) && (multi_sending_message[Player_num] || multi_defining_message) ))
        if (HandleDeathInput(event)) {
            if( (Game_mode & GM_MULTI) && (Netgame.SpawnStyle == SPAWN_STYLE_PREVIEW) ) {
                // fall through to normal key handler

                // Make sure flares/shots go in direction of preview
                ConsoleObject->orient = Dead_player_camera->orient;
            } else {

                return 1;
            }
        }



    if (Newdemo_state == ND_STATE_PLAYBACK)
        update_vcr_state();

    if (event->type == EVENT_KEY_COMMAND)
    {
        key = event_key_get(event);

#ifdef NETWORK
        if ( (Game_mode & GM_MULTI) && (multi_sending_message[Player_num] || multi_defining_message) )
        {
            return multi_message_input_sub(key);
        }
#endif

#ifndef RELEASE
#ifdef NETWORK
        if ((key&KEY_DEBUGGED)&&(Game_mode&GM_MULTI))   {
            Network_message_reciever = 100;		// Send to everyone...
            sprintf( Network_message, "%s %s", TXT_I_AM_A, TXT_CHEATER);
        }
#endif
#endif

        if (Endlevel_sequence)
        {
            if (HandleEndlevelKey(key))
                return 1;
        }
        else if (Newdemo_state == ND_STATE_PLAYBACK )
        {
            if (newdemo2_handle_observer_key(key))
                return 1;
            if (newdemo2_handle_observer_action((newdemo2_observer_flying() && kconfig_key_is_flight(event)) ? 0 : kconfig_observer_action(event)))
                return 1;
            if (frametime_code(key_ascii())) return 1;
            if (HandleDemoKey(key))
                return 1;
        }
        else
        {
            unsigned char ch = key_ascii(); // read once: key_ascii() consumes the char, so a second read starved the cheat codes
            if (frametime_code(ch)) return 1;
            if (FinalCheats(ch)) return 1;
            if (HandleSystemKey(key)) return 1;
            if (HandleGameKey(key)) return 1;
            if (is_observer() && handle_observer_control_event(event)) return 1;
        }

#ifndef RELEASE
        if (HandleTestKey(key))
            return 1;
#endif

        if (call_default_handler(event))
            return 1;
    }

    if (event->type != EVENT_KEY_COMMAND && !Endlevel_sequence &&
        Newdemo_state != ND_STATE_PLAYBACK && is_observer() &&
        handle_observer_control_event(event))
        return 1;

    if (event->type != EVENT_KEY_COMMAND && Newdemo_state == ND_STATE_PLAYBACK &&
        newdemo2_handle_observer_action((newdemo2_observer_flying() && kconfig_key_is_flight(event)) ? 0 : kconfig_observer_action(event)))
        return 1;

    int should_read_controls;
    if (Newdemo_state == ND_STATE_PLAYBACK && newdemo2_observer_playback_active()) {
        should_read_controls = 1;
    } else if (!Endlevel_sequence && !Player_is_dead && Newdemo_state != ND_STATE_PLAYBACK) {
        should_read_controls = 1;
    } else {
        should_read_controls = 0; 
    }

    #ifdef NETWORK
    if((Game_mode & GM_NETWORK) && (Netgame.SpawnStyle == SPAWN_STYLE_PREVIEW) && Player_is_dead && Player_exploded) {
        if (Newdemo_state == ND_STATE_PLAYBACK && newdemo2_observer_playback_active()) {
            should_read_controls = 1; 
        } else if (!Endlevel_sequence && (Newdemo_state != ND_STATE_PLAYBACK)) {
            should_read_controls = 1; 
        }
    }
    #endif

    if (should_read_controls)
    {
        kconfig_read_controls(event, 0);

        if (Newdemo_state == ND_STATE_PLAYBACK && is_observer()) {
            newdemo2_move_observer_camera(ConsoleObject);
        } else {
            check_rear_view();

            // If automap key pressed, enable automap unless you are in network mode, control center destroyed and < 10 seconds left
            if ( Controls.automap_count > 0 )
            {
                Controls.automap_count = 0;
                if (!((Game_mode & GM_MULTI) && Control_center_destroyed && (Countdown_seconds_left < 10)))
                {
                    do_automap();
                    return 1;
                }
            }

            do_weapon_n_item_stuff();
        }
    }

    return 0;
}
