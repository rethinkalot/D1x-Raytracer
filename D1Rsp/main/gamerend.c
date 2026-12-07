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
 * Stuff for rendering the HUD
 *
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "timer.h"
#include "pstypes.h"
#include "console.h"
#include "inferno.h"
#include "dxxerror.h"
#include "gr.h"
#include "palette.h"
#include "bm.h"
#include "player.h"
#include "render.h"
#include "menu.h"
#include "newmenu.h"
#include "screens.h"
#include "fix.h"
#include "robot.h"
#include "game.h"
#include "gauges.h"
#include "gamefont.h"
#include "newdemo.h"
#include "text.h"
#include "multi.h"
#include "endlevel.h"
#include "cntrlcen.h"
#include "fuelcen.h"
#include "powerup.h"
#include "laser.h"
#include "playsave.h"
#include "automap.h"
#include "mission.h"
#include "gameseq.h"
#include "args.h"
#include "cockpit3d.h"
#include "vr.h"

#ifdef OGL
#include "ogl_init.h"
#endif

#ifdef RT_DX12
#include "dx12.h"
#include "piggy.h"
#include "GLTFLoader.h"
#include "Core/Arena.h"
#include "Core/MiniMath.h"
#define ogl_ubitmapm_cs dx12_ubitmapm_cs // cockpit art goes through the raytracer's 2D path
void show_reticle(int reticle_type, int secondary_display); // gauges.c
#endif

int netplayerinfo_on=0;

#ifdef NETWORK
void game_draw_multi_message()
{

	if ( (Game_mode&GM_MULTI) && (multi_sending_message[Player_num]))	{
		gr_set_curfont(GAME_FONT);
		gr_set_fontcolor(BM_XRGB(0,63,0),-1);
		gr_printf(0x8000, (LINE_SPACING*5)+Observer_message_y_start, "%s: %s_", TXT_MESSAGE, Network_message );
	}

	if ( (Game_mode&GM_MULTI) && (multi_defining_message))	{
		gr_set_curfont(GAME_FONT);
		gr_set_fontcolor(BM_XRGB(0,63,0),-1);
		gr_printf(0x8000, (LINE_SPACING*5)+Observer_message_y_start, "%s #%d: %s_", TXT_MACRO, multi_defining_message, Network_message );
	}
}
#endif

// Cache of the right-aligned x position for one of the two speedrun lines.
//
// The HUD font is PROPORTIONAL: get_char_width_f() (2d/font.c) returns an
// individual width per glyph, so '1' and '8' do not occupy the same number of
// pixels. Padding the digits to a constant character count is therefore NOT
// enough to stop the readout twitching -- right-aligning by the measured width
// of the live string moves the whole line every time a digit changes glyph,
// which is most visible in the hundredths field where all ten digits cycle
// twice a second.
//
// So the position is derived ONCE from a fixed reference string of all-widest
// digits ("88:88.88") and then reused for the life of the run. The live digits
// are drawn left-to-right into that box, so every character stays nailed to the
// same pixel column and only the glyph inside each column changes.
//
// cached_for_swidth allows the position to be recomputed if the screen
// resolution or scaling changes at runtime, which would otherwise leave stale.
struct speedrun_timer_pos {
	int pos;
	int cached_for_swidth;
};

static struct speedrun_timer_pos speedrun_timer_x[2];	// [0]=IGT, [1]=RTA

static int speedrun_timer_line_x(int which, const char *label)
{
	int sw, sh, aw;

	// Uninitialised (pos <= 0), or the screen geometry changed.
	if (speedrun_timer_x[which].pos <= 0 ||
		speedrun_timer_x[which].cached_for_swidth != SWIDTH)
	{
		char ref[16];

		snprintf(ref, sizeof(ref), "%s: 88:88.88", label);
		gr_get_string_size(ref, &sw, &sh, &aw);

		speedrun_timer_x[which].pos = SWIDTH - FSPACX(4) - sw;
		speedrun_timer_x[which].cached_for_swidth = SWIDTH;
	}

	return speedrun_timer_x[which].pos;
}

// Format a speedrun clock as "MM:SS.hh", rolling into minutes once the seconds
// field passes 59 -- the same shape as any normal stopwatch.
//
// NOTE: the zero-padded field widths below are for readability, NOT for
// anti-jitter. Character-count padding cannot stop jitter in a proportional
// font; the guarantee comes from speedrun_timer_line_x() pinning the draw
// position to a fixed box (see there).
static void speedrun_format_time(char *buf, size_t buflen, const char *label, fix64 ms)
{
	fix64 total_h = ms / 10;			// total hundredths
	fix64 mins = total_h / 6000;		// 6000 hundredths == 1 minute

	// NOTE: deliberately no clamp on `mins`. An earlier revision clamped it to
	// 99 to hold the string width constant, which meant a long session would
	// freeze at "99:59.99" and then sit there forever -- a silently wrong timer.
	// The minutes field is instead zero-padded to a minimum of two digits, so
	// width only ever grows (once, at 100 minutes) and never jitters frame to
	// frame during normal play.
	snprintf(buf, buflen, "%s: %02lld:%02lld.%02lld", label,
		(long long)mins,
		(long long)((total_h / 100) % 60),
		(long long)(total_h % 100));
}

// Vertical placement for the bottom-right readout stack. Shared by the FPS line,
// the speedrun timers and the velocity/rotation meter so they all stack
// consistently and never collide. Exported (not static) so gauges.c can put the
// velocity readout on the same baseline.
int hud_stack_y(void)
{
	int y = GHEIGHT;

	// Single player reserves the same space as multiplayer so these lines never
	// overlap the status bar or message text. In single-player FULL SCREEN
	// there is no netgame HUD stack at all, so one extra line of clearance is
	// kept to stop the readout crowding the bottom of the screen.
	if (CM_IS_FULLSCREEN_HUD(PlayerCfg.CurrentCockpitMode)) {
		if ((Game_mode & GM_MULTI) || (Newdemo_state == ND_STATE_PLAYBACK && Newdemo_game_mode & GM_MULTI))
			y -= LINE_SPACING * 15;
		else
			y -= LINE_SPACING * 11;
	} else if (PlayerCfg.CurrentCockpitMode == CM_STATUS_BAR)
		y -= LINE_SPACING * 7;
	else
		y -= LINE_SPACING * 8;

	return y;
}

// RTA is shown during gameplay and transitions. IGT is shown during gameplay
// only (and remains visible, frozen, over the Escape pause screen).

void show_speedrun_timers(void)
{
	int y;

	if (!PlayerCfg.ShowSpeedrunTimers)
		return;

	// Speedrun clocks are a single-player concept -- an IGT/RTA pair only means
	// anything for one player running one course without interruption. In
	// multiplayer the bottom-right corner is already carrying the player card
	// grid and scoreboard, so the clocks are suppressed there. As with the
	// option toggle above, this only hides the readout; the clocks keep
	// accumulating underneath.
	if (Game_mode & GM_MULTI)
		return;

	// Nothing meaningful to show before a run has started.
	if (!(Speedrun_rta_running || Speedrun_rta > 0))
		return;

	y = hud_stack_y();

	gr_set_curfont(GAME_FONT);
	gr_set_fontcolor((Speedrun_continued || cheats.enabled)
		? BM_XRGB(31,31,31) : BM_XRGB(0,31,0), -1);

	// NOTE: no per-frame gr_get_string_size() here on purpose. The font is
	// proportional, so measuring the live string and subtracting its width from
	// the right margin makes the whole line slide sideways every time a digit's
	// glyph changes width. speedrun_timer_line_x() returns a fixed position
	// computed once from an all-widest reference string, so each character stays
	// in the same pixel column while only its glyph changes.
	{
		char buf[32];

		speedrun_format_time(buf, sizeof(buf), "RTA", Speedrun_rta);
		gr_printf(speedrun_timer_line_x(1, "RTA"), y + LINE_SPACING * 2, "%s", buf);

		if (Speedrun_igt_running || speedrun_pause_menu_is_visible())
		{
			speedrun_format_time(buf, sizeof(buf), "IGT", Speedrun_igt);
			gr_printf(speedrun_timer_line_x(0, "IGT"), y + LINE_SPACING * 3, "%s", buf);
		}
	}
}

void show_framerate()
{
	static int fps_count = 0, fps_rate = 0, demo_rate = 0;
	int y;
	static fix64 fps_time = 0;

	gr_set_curfont(GAME_FONT);
	gr_set_fontcolor(BM_XRGB(0,31,0),-1);

	// Shared with show_speedrun_timers() so the FPS/DEMO lines and the RTA/IGT
	// lines always stack from the same baseline and never drift apart.
	y = hud_stack_y();

	fps_count++;
	if (timer_query() >= fps_time + F1_0)
	{
		demo_rate = Newdemo_recorded_fps; // the DEMO line steps once a second, like FPS
		fps_rate = fps_count;
		fps_count = 0;
		fps_time = timer_query();
	}
	// During demo playback also show the rate the demo was captured at, so the
	// viewer can compare it against the framerate they are currently running.
	// Purely informational -- playback speed is wall-clock based and does not
	// depend on the capture rate.
	//
	// Both lines are right-aligned to the same margin by measuring the actual
	// string width, rather than using a fixed pixel offset. The DEMO line is
	// longer than the FPS line, so a fixed offset sized for "FPS: 167" would let
	// it overhang the right edge of the screen.
	{
		char buf[32];
		int sw, sh, aw, x;

		if (Newdemo_state == ND_STATE_PLAYBACK && Newdemo_recorded_fps > 0)
		{
			if (!demo_rate)
				demo_rate = Newdemo_recorded_fps;
			snprintf(buf, sizeof(buf), "DEMO: %i", demo_rate);
			gr_get_string_size(buf, &sw, &sh, &aw);
			x = SWIDTH - FSPACX(4) - sw;
			gr_printf(x, y + LINE_SPACING, "%s", buf);
		}

		snprintf(buf, sizeof(buf), "FPS: %i", fps_rate);
		gr_get_string_size(buf, &sw, &sh, &aw);
		x = SWIDTH - FSPACX(4) - sw;
		gr_printf(x, y, "%s", buf);
	}

}

void set_font_present() { gr_set_fontcolor(BM_XRGB(25,25,25),-1); }
void set_font_absent() { gr_set_fontcolor(BM_XRGB(12,12,12),-1); }
void set_font_newline() { gr_set_fontcolor(255,-1); }
void draw_flag(const char* string, int present, int x, int y) {
	if(present) { set_font_present(); }
	else        { set_font_absent();  }

	gr_printf(x,y,string); 
}
void set_font_presence(int i) { if(i) set_font_present(); else set_font_absent(); }

#ifdef NETWORK
void show_netplayerinfo()
{
	int x=0, y=0, i=0, color=0, eff=0;
	static const char *const eff_strings[]={"trashing","really hurting","seriously affecting","hurting","affecting","tarnishing"};

	gr_set_current_canvas(NULL);
	gr_set_curfont(GAME_FONT);
	gr_set_fontcolor(255,-1);

	x=(SWIDTH/2)-FSPACX(120);
	y=(SHEIGHT/2)-FSPACY(90);

	gr_settransblend(14, GR_BLEND_NORMAL);
	gr_setcolor( BM_XRGB(0,0,0) );
	gr_rect((SWIDTH/2)-FSPACX(120),(SHEIGHT/2)-FSPACY(90),(SWIDTH/2)+FSPACX(120),(SHEIGHT/2)+FSPACY(90));
	gr_settransblend(GR_FADE_OFF, GR_BLEND_NORMAL);

	// general game information
	y+=LINE_SPACING;
	gr_printf(0x8000,y,"%s",Netgame.game_name);
#ifndef SHAREWARE
	y+=LINE_SPACING;
	gr_printf(0x8000,y,"%s - lvl: %i",Netgame.mission_title,Netgame.levelnum);
#endif

	x+=FSPACX(8);
	y+=LINE_SPACING*2;
	unsigned gamemode = Netgame.gamemode;
	gr_printf(x,y,"game mode: %s",gamemode < (sizeof(GMNames) / sizeof(GMNames[0])) ? GMNames[gamemode] : "INVALID");

	
	int base_flags_left = SWIDTH/2 - FSPACX(15);
	int flags_x = base_flags_left + FSPACX(30);
	int letter_spacing = FSPACX(7); 
	int word_spacing = FSPACX(46); 


	if(Netgame.RetroProtocol) {
		draw_flag("RetroP2P", 1,                         						 base_flags_left + word_spacing*0, y); 
	} else if(Netgame.ShortPackets) {
		draw_flag("ShortPkt", 1,                         						 base_flags_left + word_spacing*0, y); 
	} else {
		draw_flag("LongPkt", 1,                         						 base_flags_left + word_spacing*0, y); 
	}

	char pps_string[16];
	sprintf(pps_string, "PPS %d", Netgame.PacketsPerSec); 
	draw_flag(pps_string, 1,                         						 base_flags_left + word_spacing*1, y);

	if(Netgame.SpawnStyle == SPAWN_STYLE_NO_INVUL ) {
		draw_flag("NoInvul", 1,                            base_flags_left + word_spacing*2, y); 
	} else if (Netgame.SpawnStyle == SPAWN_STYLE_SHORT_INVUL ) {
		draw_flag("ShortInv", 1, base_flags_left + word_spacing*2, y); 
	}  else if (Netgame.SpawnStyle == SPAWN_STYLE_LONG_INVUL ) {
		draw_flag("LongInv", 1,                            base_flags_left + word_spacing*2, y); 
	} else {
		draw_flag("Preview", 1,                            base_flags_left + word_spacing*2, y); 
	}
	

	set_font_newline(); 

	y+=LINE_SPACING;
	gr_printf(x,y,"difficulty: %s",MENU_DIFFICULTY_TEXT(Netgame.difficulty));

	draw_flag("ColorLgt", Netgame.AllowColoredLighting,                            base_flags_left + word_spacing*0, y); 
	draw_flag("BrtShips", Netgame.BrightPlayers,                                   base_flags_left + word_spacing*1, y); 	
	draw_flag("ConcResp", Netgame.RespawnConcs,                                    base_flags_left + word_spacing*2, y); 

	set_font_newline(); 
	y+=LINE_SPACING;
	gr_printf(x,y,"level time: %i:%02i:%02i",Players[Player_num].hours_level,f2i(Players[Player_num].time_level) / 60 % 60,f2i(Players[Player_num].time_level) % 60);

	char disp_string[16];
	sprintf(disp_string, "Guns x%d", Netgame.PrimaryDupFactor == 0 ? 1 : Netgame.PrimaryDupFactor);
	draw_flag(disp_string, Netgame.PrimaryDupFactor > 1,                           base_flags_left + word_spacing*0, y); 

	sprintf(disp_string, "Msls x%d", Netgame.SecondaryDupFactor == 0 ? 1 : Netgame.SecondaryDupFactor);
	draw_flag(disp_string, Netgame.SecondaryDupFactor > 1,                         base_flags_left + word_spacing*1, y); 	

	sprintf(disp_string, "Mcap %s", Netgame.SecondaryCapFactor == 0 ? "ALL" : (Netgame.SecondaryCapFactor == 1 ? "6" : "2"));
	draw_flag(disp_string, Netgame.SecondaryCapFactor > 0,                         base_flags_left + word_spacing*2, y); 	


	set_font_newline(); 
	y+=LINE_SPACING;
	gr_printf(x,y,"total time: %i:%02i:%02i",Players[Player_num].hours_total,f2i(Players[Player_num].time_total) / 60 % 60,f2i(Players[Player_num].time_total) % 60);

	char hom_string[16];
	snprintf(hom_string, sizeof(hom_string), "Hom %d", Netgame.HomingUpdateRate);
	draw_flag(hom_string, Netgame.HomingUpdateRate != 25,                          base_flags_left + word_spacing*0, y);
	draw_flag("ConfrSprk", Netgame.RemoteHitSpark,                                  base_flags_left + word_spacing*1, y);
	draw_flag("CustMod",  Netgame.AllowCustomModelsTextures,                       base_flags_left + word_spacing*2, y);

	set_font_newline();
	y+=LINE_SPACING;
	if (Netgame.KillGoal)
		gr_printf(x,y,"Kill goal: %d",Netgame.KillGoal*10);

	draw_flag("ReduFlas", Netgame.ReducedFlash,                                    base_flags_left + word_spacing*0, y);
	const char *ammo_style[] = {"AmmoDupl", "AmmoDepl", "AmmoDrop", "AmmoSpaw"};
	draw_flag(ammo_style[Netgame.GaussAmmoStyle], Netgame.GaussAmmoStyle != 1,    base_flags_left + word_spacing*1, y);
	draw_flag("NewSpawn", Netgame.NewSpawnAlgorithm,                               base_flags_left + word_spacing*2, y);

	set_font_newline(); 
	y+=LINE_SPACING;

	gr_printf(base_flags_left, y, "Items: "); 
	draw_flag("L", Netgame.AllowedItems & NETFLAG_DOLASER,     flags_x, y);  flags_x += letter_spacing; 
	draw_flag("Q", Netgame.AllowedItems & NETFLAG_DOQUAD,      flags_x, y);  flags_x += letter_spacing; 
	draw_flag(gauss_mode() ? "G" : "V", Netgame.AllowedItems & NETFLAG_DOVULCAN,    flags_x, y);  flags_x += letter_spacing; 
	draw_flag("A", Netgame.AllowedItems & NETFLAG_DOVULCANAMMO,flags_x, y);  flags_x += letter_spacing; 
	draw_flag("S", Netgame.AllowedItems & NETFLAG_DOSPREAD,    flags_x, y);  flags_x += letter_spacing; 
	draw_flag("P", Netgame.AllowedItems & NETFLAG_DOPLASMA,    flags_x, y);  flags_x += letter_spacing; 
	draw_flag("F", Netgame.AllowedItems & NETFLAG_DOFUSION,    flags_x, y);  flags_x += letter_spacing; 
	draw_flag("C", 1,                                          flags_x, y);  flags_x += letter_spacing; 
	draw_flag("H", Netgame.AllowedItems & NETFLAG_DOHOMING,    flags_x, y);  flags_x += letter_spacing; 
	draw_flag("P", Netgame.AllowedItems & NETFLAG_DOPROXIM,    flags_x, y);  flags_x += letter_spacing; 
	draw_flag("S", Netgame.AllowedItems & NETFLAG_DOSMART,     flags_x, y);  flags_x += letter_spacing; 
	draw_flag("M", Netgame.AllowedItems & NETFLAG_DOMEGA,      flags_x, y);  flags_x += letter_spacing; 
	draw_flag("C", Netgame.AllowedItems & NETFLAG_DOCLOAK,     flags_x, y);  flags_x += letter_spacing; 
	draw_flag("I", Netgame.AllowedItems & NETFLAG_DOINVUL,     flags_x, y);  flags_x += letter_spacing; 

	// player information (name, kills, ping, game efficiency)
	set_font_newline(); 	
	y+=LINE_SPACING*3;
	gr_printf(x,y,"player");
	if (Game_mode & GM_MULTI_COOP)
		gr_printf(x+FSPACX(8)*7,y,"score");
	else
	{
		gr_printf(x+FSPACX(8)*7,y,"kills");
		gr_printf(x+FSPACX(8)*12,y,"deaths");
	}
	gr_printf(x+FSPACX(8)*18,y,"ping");
	gr_printf(x+FSPACX(8)*23,y,"efficiency");

	if(Netgame.FairColors)
		selected_player_rgb = player_rgb_all_blue; 
	else if(Netgame.BlackAndWhitePyros) 
		selected_player_rgb = player_rgb_alt; 
	else
		selected_player_rgb = player_rgb;

	// process players table
	for (i=0; i<MAX_PLAYERS; i++)
	{
		if (!Players[i].connected || i == 0 && Netgame.host_is_obs)
			continue;

		y+=LINE_SPACING;

		//if (Game_mode & GM_TEAM)
		//	color=get_team(i);
		//else
		//	color=Netgame.players[i].color;//i;
		color = get_color_for_player(i, 0); 
		gr_set_fontcolor( BM_XRGB(selected_player_rgb[color].r,selected_player_rgb[color].g,selected_player_rgb[color].b),-1 );
		gr_printf(x,y,"%s\n",Players[i].callsign);
		if (Game_mode & GM_MULTI_COOP)
			gr_printf(x+FSPACX(8)*7,y,"%-6d",Players[i].score);
		else
		{
			gr_printf(x+FSPACX(8)*7,y,"%-6d",Players[i].net_kills_total);
			gr_printf(x+FSPACX(8)*12,y,"%-6d",Players[i].net_killed_total);
		}

		gr_printf(x+FSPACX(8)*18,y,"%-6d",Netgame.players[i].ping + Netgame.players[Player_num].ping);
		if (i != Player_num)
			gr_printf(x+FSPACX(8)*23,y,"%d/%d",kill_matrix[Player_num][i],kill_matrix[i][Player_num]);
	}

	y+=LINE_SPACING*2+(LINE_SPACING*(MAX_PLAYERS-N_players));

	// printf team scores
	if (Game_mode & GM_TEAM)
	{
		gr_set_fontcolor(255,-1);
		gr_printf(x,y,"team");
		gr_printf(x+FSPACX(8)*8,y,"score");
		y+=LINE_SPACING;
		color = get_color_for_team(0);
		gr_set_fontcolor(BM_XRGB(selected_player_rgb[color].r,selected_player_rgb[color].g,selected_player_rgb[color].b),-1 );
		gr_printf(x,y,"%s:",Netgame.team_name[0]);
		gr_printf(x+FSPACX(8)*8,y,"%i",team_kills[0]);
		y+=LINE_SPACING;
		color = get_color_for_team(1);
		gr_set_fontcolor(BM_XRGB(selected_player_rgb[color].r,selected_player_rgb[color].g,selected_player_rgb[color].b),-1 );
		gr_printf(x,y,"%s:",Netgame.team_name[1]);
		gr_printf(x+FSPACX(8)*8,y,"%i",team_kills[1]);
		y+=LINE_SPACING*2;
	}
	else
		y+=LINE_SPACING*4;

	gr_set_fontcolor(255,-1);

	// additional information about game - ranking
	eff=(int)((float)((float)PlayerCfg.NetlifeKills/((float)PlayerCfg.NetlifeKilled+(float)PlayerCfg.NetlifeKills))*100.0);
	if (eff<0)
		eff=0;

	if (!PlayerCfg.NoRankings)
	{
		gr_printf(0x8000,y,"Your lifetime efficiency of %d%% (%d/%d)",eff,PlayerCfg.NetlifeKills,PlayerCfg.NetlifeKilled);
		y+=LINE_SPACING;
		if (eff<60)
			gr_printf(0x8000,y,"is %s your ranking.",eff_strings[eff/10]);
		else
			gr_printf(0x8000,y,"is serving you well.");
		y+=LINE_SPACING;
		gr_printf(0x8000,y,"your rank is: %s",RankStrings[GetMyNetRanking()]);
	}
}
#endif

#ifndef NDEBUG

fix Show_view_text_timer = -1;

void draw_window_label()
{
	if ( Show_view_text_timer > 0 )
	{
		char *viewer_name,*control_name;

		Show_view_text_timer -= FrameTime;

		switch( Viewer->type )
		{
			case OBJ_FIREBALL:	viewer_name = "Fireball"; break;
			case OBJ_ROBOT:		viewer_name = "Robot"; break;
			case OBJ_HOSTAGE:		viewer_name = "Hostage"; break;
			case OBJ_PLAYER:		viewer_name = "Player"; break;
			case OBJ_WEAPON:		viewer_name = "Weapon"; break;
			case OBJ_CAMERA:		viewer_name = "Camera"; break;
			case OBJ_POWERUP:	viewer_name = "Powerup"; break;
			case OBJ_DEBRIS:		viewer_name = "Debris"; break;
			case OBJ_CNTRLCEN:	viewer_name = "Control Center"; break;
			default:					viewer_name = "Unknown"; break;
		}

		switch ( Viewer->control_type) {
			case CT_NONE:			control_name = "Stopped"; break;
			case CT_AI:				control_name = "AI"; break;
			case CT_FLYING:		control_name = "Flying"; break;
			case CT_SLEW:			control_name = "Slew"; break;
			case CT_FLYTHROUGH:	control_name = "Flythrough"; break;
			case CT_MORPH:			control_name = "Morphing"; break;
			default:					control_name = "Unknown"; break;
		}
		gr_set_curfont(GAME_FONT);
		gr_set_fontcolor(BM_XRGB(31,0,0),-1);
		gr_printf( 0x8000, (SHEIGHT/10), "%s View - %s",viewer_name,control_name );
	}
}
#endif

void render_countdown_gauge()
{
	if (!Endlevel_sequence && Control_center_destroyed  && (Countdown_seconds_left>-1) && (Countdown_seconds_left<127))	{
		gr_set_curfont(GAME_FONT);
		gr_set_fontcolor(BM_XRGB(0,63,0),-1);
		gr_printf(0x8000, (LINE_SPACING*6)+FSPACY(1), "T-%d s", Countdown_seconds_left );
	}
}

#ifdef RT_DX12
#include "vr_graphics_hud.inl"
#endif
void game_draw_hud_stuff()
{
#ifdef RT_DX12
	vr_draw_graphics_timing();
#endif
#ifdef CROSSHAIR
	if ( Viewer->type == OBJ_PLAYER )
		laser_do_crosshair(Viewer);
#endif
	
#ifndef NDEBUG
	draw_window_label();
#endif

#ifdef NETWORK
	game_draw_multi_message();
#endif

	if ((Newdemo_state == ND_STATE_PLAYBACK) || (Newdemo_state == ND_STATE_RECORDING)) {
		char message[128];
		int y;

		if (Newdemo_state == ND_STATE_PLAYBACK) {
			if (Newdemo_show_percentage) {
			  	sprintf(message, "%s (%d%% %s)", TXT_DEMO_PLAYBACK, newdemo_get_percent_done(), TXT_DONE);
			} else {
				sprintf (message, " ");
			}
		} else {
			//extern int Newdemo_num_written;
			//sprintf (message, "%s (%dK)", TXT_DEMO_RECORDING, (Newdemo_num_written / 1024));
			sprintf (message, "%s", TXT_DEMO_RECORDING);
		}

		gr_set_curfont( GAME_FONT );
		gr_set_fontcolor( BM_XRGB(27,0,0), -1 );

		y = GHEIGHT-(LINE_SPACING*2);

		if (is_observer() && can_draw_observer_cockpit() && PlayerCfg.CurrentCockpitMode == CM_FULL_COCKPIT)
			y = grd_curcanv->cv_bitmap.bm_h / 1.2 ;

		if (PlayerCfg.CurrentCockpitMode != CM_REAR_VIEW &&
			(!PlayerCfg.AutoDemoHideUi || !Newdemo_is_autorecord)) {
			if (PlayerCfg.DemoRecordingIndicator == 0) {
				gr_string(0x8000, y, message );
			} else if (PlayerCfg.DemoRecordingIndicator == 1) {
				gr_setcolor(BM_XRGB(27, 0, 0));
				gr_disk(i2f(grd_curcanv->cv_bitmap.bm_w / 2), i2f(y + 8), i2f(8));
			}
		}
	}

	render_countdown_gauge();

	if (GameCfg.FPSIndicator && PlayerCfg.CurrentCockpitMode != CM_REAR_VIEW)
		show_framerate();

	// Keep both timer readouts independent from the FPS indicator. RTA remains
	// visible through transitions; IGT is drawn only while active gameplay runs.
	show_speedrun_timers();

	if (Newdemo_state == ND_STATE_PLAYBACK)
		Game_mode = Newdemo_game_mode;

	draw_hud();

	if (Newdemo_state == ND_STATE_PLAYBACK)
		Game_mode = GM_NORMAL | (Game_mode & GM_OBSERVER);

	if ( Player_is_dead )
		player_dead_message();
}

extern int gr_bitblt_dest_step_shift;
extern int gr_bitblt_double;
extern int force_cockpit_redraw;
void update_cockpits();

//render a frame for the game
void game_render_frame_mono(int flip)
{
#ifdef RT_DX12
	if(RT_VRActive()) {
		// Exit startup resets rear view and can restore the saved flat cockpit.
		// Keep the VR cinematic unobstructed without changing the saved preference.
		if(Endlevel_sequence) {
			select_cockpit(CM_FULL_SCREEN);
		} else if(!Rear_view && PlayerCfg.CurrentCockpitMode!=CM_MODEL_3D) {
			PlayerCfg.CurrentCockpitMode=CM_MODEL_3D;
			init_cockpit();
		}
	}
	if (RT_CheckWindowMinimized())
		return;
#endif
	gr_set_current_canvas(&Screen_3d_window);
	
	if (!VR_eyes_rendered)	// -OpenVR: the eyes drew the world; the panel only gets the HUD
		render_frame(0);

	update_cockpits();

	if (Newdemo_state == ND_STATE_PLAYBACK)
		Game_mode = Newdemo_game_mode;

	if (is_observer() && !can_draw_observer_cockpit()) {
		// Do not render gauges.
	} else {
		if (PlayerCfg.CurrentCockpitMode==CM_FULL_COCKPIT || PlayerCfg.CurrentCockpitMode==CM_STATUS_BAR ||
		    PlayerCfg.CurrentCockpitMode==CM_MODEL_3D)   // 3D cockpit: gauges go onto its screens
			render_gauges();
	}

	if (Newdemo_state == ND_STATE_PLAYBACK)
		Game_mode = GM_NORMAL | (Game_mode & GM_OBSERVER);

	gr_set_current_canvas(&Screen_3d_window);

	game_draw_hud_stuff();
#ifdef RT_DX12
	if (RT_VRActive() && !Player_is_dead && !Rear_view && Viewer == ConsoleObject) {
		// Fixed sight on the central laser barrel line. It does not follow
		// walls, target objects, weapon switching, or head orientation.
		vms_vector gun = Player_ship->gun_points[0];
		extern int last_width, last_height;
		int saved_width, saved_height;
		vm_vec_add2(&gun, &Player_ship->gun_points[1]);
		vm_vec_scale(&gun, F1_0/2);
		RT_RasterRender();
		dx12_set_render_target(RT_RESOURCE_HANDLE_NULL);
		RT_RasterSetViewport(0, 0, grd_curscreen->sc_w, grd_curscreen->sc_h);
		gr_set_current_canvas(NULL);
		saved_width = last_width; saved_height = last_height;
		last_width = grd_curscreen->sc_w; last_height = grd_curscreen->sc_h;
		RT_VRBeginReticle(RT_Vec3Make(f2fl(gun.x), f2fl(gun.y), f2fl(gun.z)+1000.0f));
		show_reticle(RET_TYPE_CLASSIC, 1);
		RT_VREndReticle();
		last_width = saved_width; last_height = saved_height;
	}
#endif

#ifdef NETWORK
	if (netplayerinfo_on && Game_mode & GM_MULTI)
		show_netplayerinfo();
#endif
}

void toggle_cockpit()
{
	int new_mode=CM_FULL_SCREEN;

	if (Rear_view || Player_is_dead)
		return;

	// -OpenVR: no 2D cockpit in the headset. F3 swaps between the 3D cockpit
	// and the full screen HUD only (see init_cockpit).
	if (vrsys_active())
		new_mode = (PlayerCfg.CurrentCockpitMode == CM_MODEL_3D || !cockpit3d_available()) ? CM_FULL_SCREEN : CM_MODEL_3D;
	else
	switch (PlayerCfg.PreferredCockpitMode)
	{
		case CM_FULL_COCKPIT:
			new_mode = CM_STATUS_BAR;
			break;
		case CM_STATUS_BAR:
			// F3 order: cockpit -> status bar -> 3D cockpit -> full screen
			new_mode = cockpit3d_available() ? CM_MODEL_3D : CM_FULL_SCREEN;
			break;
		case CM_MODEL_3D:
			new_mode = CM_FULL_SCREEN;
			break;
		case CM_FULL_SCREEN:
			if (PlayerCfg.DisableCockpit)
				new_mode = CM_STATUS_BAR;
			else
				new_mode = CM_FULL_COCKPIT;
			break;
	}

	select_cockpit(new_mode);
	HUD_clear_messages();
	PlayerCfg.PreferredCockpitMode = new_mode;
	write_player_file();
}

int last_drawn_cockpit = -1;
extern void ogl_loadbmtexture(grs_bitmap *bm, int filter_blueship_wing);

// RETHINK's "b" art is for the HUD bitmaps only (gauges, cockpit/status bar, weapon pictures). Level textures with a
// b name of their own (ceil024b, misc065b, blown06b, rbot051b...) are different art and must keep their plain names.
int hud_bitmap_takes_b(grs_bitmap *bm)
{
	int i, idx;
	if (bm < GameBitmaps || bm >= GameBitmaps + MAX_BITMAP_FILES)
		return 0;
	idx = (int)(bm - GameBitmaps);
	if (!idx)
		return 0;
	for (i = 0; i < MAX_GAUGE_BMS; i++)
		if (Gauges[i].index == idx)
			return 1;
	for (i = 0; i < N_COCKPIT_BITMAPS; i++)
		if (cockpit_bitmap[i].index == idx)
			return 1;
	for (i = 0; i < N_weapon_types; i++)
		if (Weapon_info[i].picture.index == idx)
			return 1;
	return 0;
}

// This actually renders the new cockpit onto the screen.
void update_cockpits()
{
	if (is_observer() && !can_draw_observer_cockpit()) {
		// Do not draw cockpit.
	} else {
		grs_bitmap *bm;

		if (PlayerCfg.CurrentCockpitMode < N_COCKPIT_BITMAPS) {
			PIGGY_PAGE_IN(cockpit_bitmap[PlayerCfg.CurrentCockpitMode]);
			bm = &GameBitmaps[cockpit_bitmap[PlayerCfg.CurrentCockpitMode].index];
		}

#ifdef RT_DX12
		// The cockpit bitmaps get RETHINK's PNGs (cockpit/rearview/status_basecolor.png) when a level's textures load,
		// but the hi-res cockpit from the HUD DXA replaces the bitmap afterwards and drops it: the 640x480 original
		// (RLE_BIG, decoded wrongly here) was drawn as streaks. Attach the PNG at draw time, once per bitmap swap.
		RT_SetGaugeVariant(PlayerCfg.CurrentCockpitMode == CM_FULL_COCKPIT || PlayerCfg.CurrentCockpitMode == CM_REAR_VIEW ||
		                   PlayerCfg.CurrentCockpitMode == CM_STATUS_BAR);
		if (PlayerCfg.CurrentCockpitMode < N_COCKPIT_BITMAPS && bm && (!bm->dxtexture || !bm->dxtexture->is_png)) {
			static const void *tried_data[N_COCKPIT_BITMAPS];
			if (tried_data[PlayerCfg.CurrentCockpitMode] != bm->bm_data) {
				char name[16];
				tried_data[PlayerCfg.CurrentCockpitMode] = bm->bm_data;
				piggy_get_bitmap_name(cockpit_bitmap[PlayerCfg.CurrentCockpitMode].index, name);
				dx12_load_png(bm, name);
			}
		}
#endif
		switch( PlayerCfg.CurrentCockpitMode )	{
			case CM_FULL_COCKPIT:
				gr_set_current_canvas(NULL);
	#if defined(OGL) || defined(RT_DX12)
				ogl_ubitmapm_cs (0, 0, -1, grd_curcanv->cv_bitmap.bm_h, bm,255, F1_0);
	#else
				gr_ubitmapm(0,0, bm);
	#endif
				break;
			case CM_REAR_VIEW:
				gr_set_current_canvas(NULL);
	#if defined(OGL) || defined(RT_DX12)
				ogl_ubitmapm_cs (0, 0, -1, grd_curcanv->cv_bitmap.bm_h, bm,255, F1_0);
	#else
				gr_ubitmapm(0,0, bm);
	#endif
				break;
			case CM_FULL_SCREEN:
				// Do not draw cockpit.
				break;
			case CM_STATUS_BAR:
				gr_set_current_canvas(NULL);
	#if defined(OGL) || defined(RT_DX12)
				ogl_ubitmapm_cs (0, (HIRESMODE?(SHEIGHT*2)/2.6:(SHEIGHT*2)/2.72), -1, ((int) ((double) (bm->bm_h) * (HIRESMODE?(double)SHEIGHT/480:(double)SHEIGHT/200) + 0.5)), bm,255, F1_0);
	#else
				gr_ubitmapm(0,SHEIGHT-bm->bm_h,bm);
	#endif
				break;
			case CM_LETTERBOX:
				gr_set_current_canvas(NULL);
				break;

			case CM_MODEL_3D:
				// Drawn as part of the 3D scene, see render_frame()
				break;
		}
	}

	gr_set_current_canvas(NULL);

	if (PlayerCfg.CurrentCockpitMode != last_drawn_cockpit)
		last_drawn_cockpit = PlayerCfg.CurrentCockpitMode;
	else
		return;

	if (is_observer() && !can_draw_observer_cockpit()) {
		return;
	}

	if (PlayerCfg.CurrentCockpitMode==CM_FULL_COCKPIT || PlayerCfg.CurrentCockpitMode==CM_STATUS_BAR || PlayerCfg.CurrentCockpitMode==CM_MODEL_3D)
		init_gauges();
}

void game_render_frame()
{
	set_screen_mode( SCREEN_GAME );
	play_homing_warning();
	vr_render_eyes();	// -OpenVR: both headset eyes first, then the desktop view as usual
	game_render_frame_mono(GameArg.DbgUseDoubleBuffer);
}

//show a message in a nice little box
void show_boxed_message(char *msg, int RenderFlag)
{
	int w,h,aw;
	int x,y;
	
	gr_set_current_canvas(NULL);
	gr_set_curfont( MEDIUM1_FONT );
	gr_set_fontcolor(BM_XRGB(31, 31, 31), -1);
	gr_get_string_size(msg,&w,&h,&aw);
	
	x = (SWIDTH-w)/2;
	y = (SHEIGHT-h)/2;
	
	nm_draw_background(x-BORDERX,y-BORDERY,x+w+BORDERX,y+h+BORDERY);
	
	gr_string( 0x8000, y, msg );
	speedrun_transition_tick();
	show_speedrun_timers();
	
	// If we haven't drawn behind it, need to flip
	if (!RenderFlag)
		gr_flip();
}
