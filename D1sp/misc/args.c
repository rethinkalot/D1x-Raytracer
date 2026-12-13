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
 * Functions for accessing arguments.
 *
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL_stdinc.h>
#include "u_mem.h"
#include "physfsx.h"
#include "strio.h"
#include "strutil.h"
#include "args.h"
#include "game.h"
#include "gauges.h"
#ifdef USE_UDP
#include "net_udp.h"
#endif

#define MAX_ARGS 1000
#define INI_FILENAME "d1x.ini"

int Num_args=0;
char * Args[MAX_ARGS];

struct Arg GameArg;

void ReadCmdArgs(void);

static int FindArg(const char *const s)
{
	int i;

	for (i=0; i<Num_args; i++ )
		if (! d_stricmp( Args[i], s))
			return i;

	return 0;
}

int FindResArg(char *prefix, int *sw, int *sh)
{
	int i;
	int w, h;
	char *endptr;
	int prefixlen = strlen(prefix);

	for (i = 0; i < Num_args; ++i)
		if (Args[i][0] == '-' && !d_strnicmp(Args[i] + 1, prefix, prefixlen))
		{
			w = strtol(Args[i] + 1 + prefixlen, &endptr, 10);
			if (w > 0 && endptr && endptr[0] == 'x')
			{
				h = strtol(endptr + 1, &endptr, 10);
				if (h > 0 && endptr[0] == '\0')
				{
					*sw = w;
					*sh = h;
					return i;
				}
			}
		}

	return 0;
}

void AppendIniArgs(void)
{
	PHYSFS_file *f;
	char *line, *token;
	char separator[] = " \t\r\n";

	f = PHYSFSX_openReadBuffered(INI_FILENAME);

	if(f) {
		while(!PHYSFS_eof(f) && Num_args < MAX_ARGS)
		{
			line=fgets_unlimited(f);

			token = strtok(line, separator);        /* first token in current line */
			if (token)
				Args[Num_args++] = d_strdup(token);
			while( token != NULL )
			{
				token = strtok(NULL, separator);        /* next tokens in current line */
				if (token)
					Args[Num_args++] = d_strdup(token);
			}

			d_free(line);
		}
		PHYSFS_close(f);
	}
}

// Utility function to get an integer provided as argument
int get_int_arg(char *arg_name, int default_value) {
	int t;
	return ((t = FindArg(arg_name)) ? atoi(Args[t+1]) : default_value);

}
// Utility function to get a string provided as argument
char *get_str_arg(char *arg_name, char *default_value) {
	int t;
	return ((t = FindArg(arg_name)) ? Args[t+1] : default_value);
}

// All FindArg calls should be here to keep the code clean
void ReadCmdArgs(void)
{
	// System Options

	GameArg.SysShowCmdHelp 		= (FindArg( "-help" ) || FindArg( "-h" ) || FindArg( "-?" ) || FindArg( "?" ));
	GameArg.SysUseNiceFPS 		= !FindArg("-nonicefps");

	GameArg.SysMaxFPS = get_int_arg("-maxfps", MAXIMUM_FPS);
	if (GameArg.SysMaxFPS <= 0 || GameArg.SysMaxFPS > MAXIMUM_FPS)
		GameArg.SysMaxFPS = MAXIMUM_FPS;

	GameArg.SysHogDir = get_str_arg("-hogdir", NULL);
	GameArg.SysTextureDir = get_str_arg("-texturedir", NULL);
	if (GameArg.SysHogDir == NULL)
		GameArg.SysNoHogDir = FindArg("-nohogdir");

	GameArg.SysUsePlayersDir 	= FindArg("-use_players_dir");
	GameArg.SysLowMem 		= FindArg("-lowmem");
	GameArg.SysPilot 		= get_str_arg("-pilot", NULL);
	GameArg.SysWindow 		= FindArg("-window");
	GameArg.SysNoBorders 		= FindArg("-noborders");
	GameArg.SysNoTitles 		= FindArg("-notitles");
	GameArg.SysOpenVR 		= FindArg("-OpenVR");
	GameArg.SysAutoDemo 		= FindArg("-autodemo");

	// Control Options

	GameArg.CtlNoCursor 		= FindArg("-nocursor");
	GameArg.CtlNoMouse 		= FindArg("-nomouse");
	GameArg.CtlNoJoystick 		= FindArg("-nojoystick");
	GameArg.CtlNoStickyKeys		= FindArg("-nostickykeys");
	if (GameArg.CtlNoStickyKeys) // Must happen before SDL_Init!
		SDL_putenv("SDL_DISABLE_LOCK_KEYS=1");
	else
		SDL_putenv("SDL_DISABLE_LOCK_KEYS=0");

	// Sound Options

	GameArg.SndNoSound 		= FindArg("-nosound");
	GameArg.SndNoMusic 		= FindArg("-nomusic");

#ifdef USE_SDLMIXER
	GameArg.SndDisableSdlMixer 	= FindArg("-nosdlmixer");
#else
	GameArg.SndDisableSdlMixer	= 1;
#endif

	// Graphics Options

	GameArg.GfxHiresFNTAvailable	= !FindArg("-lowresfont");

#ifdef OGL
	// OpenGL Options

	GameArg.OglFixedFont 		= FindArg("-gl_fixedfont");
#endif

	// Multiplayer Options

#ifdef USE_UDP
	GameArg.MplUdpHostAddr		= get_str_arg("-udp_hostaddr", UDP_MANUAL_ADDR_DEFAULT);
	GameArg.MplUdpHostPort		= get_int_arg("-udp_hostport", 0);
	GameArg.MplUdpMyPort		= get_int_arg("-udp_myport", 0);
	GameArg.MplUdpGamePort		= get_int_arg("-udp_gameport", 0);
	GameArg.MplSlikenetNoLink	= FindArg("-slikenet_nolink");
#ifdef USE_TRACKER
	GameArg.MplTrackerAddr		= get_str_arg("-tracker_hostaddr", TRACKER_ADDR_DEFAULT);
	GameArg.MplTrackerPort		= get_int_arg("-tracker_hostport", TRACKER_PORT_DEFAULT);
#endif
#endif

	// Editor Options

	GameArg.EdiNoBm 		= FindArg("-nobm");

	// Debug Options

	if (FindArg("-debug"))		GameArg.DbgVerbose = CON_DEBUG;
	else if (FindArg("-verbose"))	GameArg.DbgVerbose = CON_VERBOSE;
	else				GameArg.DbgVerbose = CON_NORMAL;

	// -verbose is tracked separately as well: -debug raises the numeric level
	// above CON_VERBOSE, and the two tiers have to stay distinguishable so that
	// -debug on its own does not pull in the event and input diagnostics.
	GameArg.DbgVerboseGiven = (FindArg("-verbose") != 0);

	GameArg.DbgSafelog 		= FindArg("-safelog");
	GameArg.DbgNoRun 		= FindArg("-norun");
	GameArg.DbgRenderStats 		= FindArg("-renderstats");
	GameArg.DbgAltTex 		= get_str_arg("-text", NULL);
	GameArg.DbgTexMap 		= get_str_arg("-tmap", NULL);
	GameArg.DbgShowMemInfo 		= FindArg("-showmeminfo");
	GameArg.DbgUseDoubleBuffer 	= !FindArg("-nodoublebuffer");
	GameArg.DbgBigPig 		= !FindArg("-bigpig");
	GameArg.DbgBpp 			= (FindArg("-16bpp") ? 16 : 32);

#ifdef OGL
	GameArg.DbgAltTexMerge 		= !FindArg("-gl_oldtexmerge");
	GameArg.DbgGlIntensity4Ok 	= get_int_arg("-gl_intensity4_ok", 1);
	GameArg.DbgGlLuminance4Alpha4Ok = get_int_arg("-gl_luminance4_alpha4_ok", 1);
	GameArg.DbgGlRGBA2Ok 		= get_int_arg("-gl_rgba2_ok", 1);
	GameArg.DbgGlReadPixelsOk 	= get_int_arg("-gl_readpixels_ok", 1);
	GameArg.DbgGlGetTexLevelParamOk = get_int_arg("-gl_gettexlevelparam_ok", 1);
	GameArg.DbgGlCompat 		= FindArg("-glcompat");
	GameArg.DbgGlDebug 		= FindArg("-gldebug");
	GameArg.DbgCheatMenu 		= FindArg("-cheatmenu");
	GameArg.GfxNoHdr 		= FindArg("-nohdr");
	GameArg.GfxNoPpl 		= FindArg("-noppl");
	GameArg.GfxBloom 		= get_int_arg("-bloom", 100);
	if (GameArg.GfxBloom < 0) GameArg.GfxBloom = 0;
	if (GameArg.GfxBloom > 400) GameArg.GfxBloom = 400;
	GameArg.GfxNoBump 		= FindArg("-nobump");
	GameArg.GfxNoFxaa 		= FindArg("-nofxaa");
	GameArg.GfxNoLinear 		= FindArg("-nolinear");
	GameArg.GfxGrade 		= get_int_arg("-grade", 40);
	if (GameArg.GfxGrade < 0) GameArg.GfxGrade = 0;
	if (GameArg.GfxGrade > 100) GameArg.GfxGrade = 100;
	GameArg.GfxSpec 		= get_int_arg("-spec", 100);
	if (GameArg.GfxSpec < 0) GameArg.GfxSpec = 0;
	if (GameArg.GfxSpec > 300) GameArg.GfxSpec = 300;
	GameArg.GfxNoSoft 		= FindArg("-nosoft");
	GameArg.GfxSoftFade 		= get_int_arg("-softfade", 0);
	if (GameArg.GfxSoftFade < 0) GameArg.GfxSoftFade = 0;
	if (GameArg.GfxSoftFade > 200) GameArg.GfxSoftFade = 200;
	GameArg.GfxShotLight 		= get_int_arg("-shotlight", 102);
	if (GameArg.GfxShotLight < 0) GameArg.GfxShotLight = 0;
	if (GameArg.GfxShotLight > 400) GameArg.GfxShotLight = 400;
	GameArg.GfxLampGlow 		= get_int_arg("-lampglow", 40);
	if (GameArg.GfxLampGlow < 0) GameArg.GfxLampGlow = 0;
	if (GameArg.GfxLampGlow > 200) GameArg.GfxLampGlow = 200;
	GameArg.GfxOffBlast 		= get_int_arg("-offblast", 300);
	if (GameArg.GfxOffBlast < 20) GameArg.GfxOffBlast = 20;
	if (GameArg.GfxOffBlast > 500) GameArg.GfxOffBlast = 500;
	GameArg.GfxOffReach 		= get_int_arg("-offreach", 160);
	if (GameArg.GfxOffReach < 20) GameArg.GfxOffReach = 20;
	if (GameArg.GfxOffReach > 1000) GameArg.GfxOffReach = 1000;
	GameArg.GfxNoBlastSmoke 	= FindArg("-noblastsmoke");
	GameArg.GfxBountyGlow 		= get_int_arg("-bountyglow", 35);
	if (GameArg.GfxBountyGlow < 0) GameArg.GfxBountyGlow = 0;
	if (GameArg.GfxBountyGlow > 100) GameArg.GfxBountyGlow = 100;
	GameArg.GfxShipRadius 		= get_int_arg("-shipradius", 200);
	if (GameArg.GfxShipRadius < 10) GameArg.GfxShipRadius = 10;
	if (GameArg.GfxShipRadius > 400) GameArg.GfxShipRadius = 400;
	GameArg.GfxOffLight 		= get_int_arg("-offlight", 130);
	if (GameArg.GfxOffLight < 0) GameArg.GfxOffLight = 0;
	if (GameArg.GfxOffLight > 400) GameArg.GfxOffLight = 400;
	GameArg.GfxEnhLight 		= get_int_arg("-enhlight", 85);
	if (GameArg.GfxEnhLight < 0) GameArg.GfxEnhLight = 0;
	if (GameArg.GfxEnhLight > 400) GameArg.GfxEnhLight = 400;
	GameArg.GfxEnhShot 		= get_int_arg("-enhshot", 70);
	if (GameArg.GfxEnhShot < 0) GameArg.GfxEnhShot = 0;
	if (GameArg.GfxEnhShot > 300) GameArg.GfxEnhShot = 300;
	GameArg.GfxLaserCore 		= get_int_arg("-lasercore", 100);
	if (GameArg.GfxLaserCore < 0) GameArg.GfxLaserCore = 0;
	if (GameArg.GfxLaserCore > 300) GameArg.GfxLaserCore = 300;
	GameArg.GfxVRLights 		= get_int_arg("-vrlights", 40);
	if (GameArg.GfxVRLights < 1) GameArg.GfxVRLights = 1;
	if (GameArg.GfxVRLights > 64) GameArg.GfxVRLights = 64; // OGL_FX_MAX_LIGHTS
	GameArg.GfxVRGlow 		= get_int_arg("-vrglow", 130);
	if (GameArg.GfxVRGlow < 0) GameArg.GfxVRGlow = 0;
	if (GameArg.GfxVRGlow > 300) GameArg.GfxVRGlow = 300;
	GameArg.GfxHeadlight 		= get_int_arg("-headlight", 100);
	if (GameArg.GfxHeadlight < 0) GameArg.GfxHeadlight = 0;
	if (GameArg.GfxHeadlight > 200) GameArg.GfxHeadlight = 200;
	GameArg.GfxLavaGlow 		= get_int_arg("-lavaglow", 35);
	if (GameArg.GfxLavaGlow < 0) GameArg.GfxLavaGlow = 0;
	if (GameArg.GfxLavaGlow > 200) GameArg.GfxLavaGlow = 200;
	GameArg.GfxShotRadius 		= get_int_arg("-shotradius", 35);
	if (GameArg.GfxShotRadius < 0) GameArg.GfxShotRadius = 0;
	if (GameArg.GfxShotRadius > 400) GameArg.GfxShotRadius = 400;
	GameArg.GfxShipLight 		= get_int_arg("-shiplight", 40);
	if (GameArg.GfxShipLight < 0) GameArg.GfxShipLight = 0;
	if (GameArg.GfxShipLight > 100) GameArg.GfxShipLight = 100;
	GameArg.GfxAreaLight 		= get_int_arg("-arealight", 115);
	if (GameArg.GfxAreaLight < 50) GameArg.GfxAreaLight = 50;
	if (GameArg.GfxAreaLight > 200) GameArg.GfxAreaLight = 200;
#else
	GameArg.DbgSdlHWSurface = FindArg("-hwsurface");
	GameArg.DbgSdlASyncBlit = FindArg("-asyncblit");
#endif

	//GameArg.LogNetTraffic 		= ! FindArg("-nonetlog");
	GameArg.LogNetTraffic 		= FindArg("-netlog");

	GameArg.GameLogTimeStamp	= FindArg("-gamelog_timestamp");
	GameArg.GameLogSplit		= FindArg("-gamelog_split");
	GameArg.DemoLog		= FindArg("-demolog");
	GameArg.MemLogTimeStamp	= FindArg("-memlog_timestamp");
	GameArg.MemLogSplit		= FindArg("-memlog_split");
}

void args_exit(void)
{
	int i;
	for (i=0; i< Num_args; i++ )
		d_free(Args[i]);
}

void InitArgs( int argc,char **argv )
{
	int i;

	Num_args=0;

	for (i=0; i<argc; i++ )
		Args[Num_args++] = d_strdup( argv[i] );


	for (i=0; i< Num_args; i++ ) {
		if ( Args[i][0] == '-' )
			d_strlwr( Args[i]  );  // Convert all args to lowercase
	}

	AppendIniArgs();
	ReadCmdArgs();
}
