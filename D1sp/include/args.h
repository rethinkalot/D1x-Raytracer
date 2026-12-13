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
 * Prototypes for accessing arguments.
 *
 */



#ifndef _ARGS_H
#define _ARGS_H

#include "pstypes.h"

extern int Num_args;
extern char *Args[];
extern void InitArgs(int argc, char **argv);
extern void args_exit();

// Struct that keeps all variables used by FindArg
//   Sys - System Options
//   Ctl - Control Options
//   Snd - Sound Options
//   Gfx - Graphics Options
//   Ogl - OpenGL Options
//   Mpl - Multiplayer Options
//   Edi - Editor Options
//   Dbg - Debugging/Undocumented Options
typedef struct Arg
{
	int SysShowCmdHelp;
	int SysUseNiceFPS;
	int SysMaxFPS;
	char *SysHogDir;
	char *SysTextureDir;
	int SysNoHogDir;
	int SysUsePlayersDir;
	int SysLowMem;
	char *SysPilot;
	int SysWindow;
	int SysNoBorders;
	int SysAutoDemo;
	int SysNoTitles;
	int SysOpenVR;      // -OpenVR: render to a SteamVR headset
	int CtlNoCursor;
	int CtlNoMouse;
	int CtlNoJoystick;
	int CtlNoStickyKeys;
	int SndNoSound;
	int SndNoMusic;
	int SndDisableSdlMixer;
	int GfxHiresFNTAvailable;
#ifdef OGL
	int OglFixedFont;
#endif
	int EdiNoBm;
	const char *MplUdpHostAddr;
	int MplUdpHostPort;
	int MplUdpMyPort;
	int MplUdpGamePort;
	int MplSlikenetNoLink;
#ifdef USE_TRACKER
	const char *MplTrackerAddr;
	int MplTrackerPort;
#endif
	int DbgVerbose;
	int DbgVerboseGiven;	// -verbose: event, input and window diagnostics
	int DbgSafelog;
	int DbgNoRun;
	int DbgRenderStats;
	char *DbgAltTex;
	char *DbgTexMap;
	int DbgShowMemInfo;
	int DbgUseDoubleBuffer;
	int DbgBigPig;
	int DbgBpp;
#ifdef OGL
	int DbgAltTexMerge;
	int DbgGlIntensity4Ok;
	int DbgGlLuminance4Alpha4Ok;
	int DbgGlRGBA2Ok;
	int DbgGlReadPixelsOk;
	int DbgGlGetTexLevelParamOk;
	int DbgGlCompat;
	int DbgGlDebug;
	int DbgCheatMenu; // -cheatmenu: Delete+C opens the cheat menu in single player (testing); never in a netgame
	int GfxNoHdr;
	int GfxNoPpl;
	int GfxBloom;
	int GfxNoBump;
	int GfxNoFxaa;
	int GfxNoLinear;
	int GfxGrade;
	int GfxSpec;
	int GfxNoSoft;
	int GfxSoftFade; // -softfade <n>: sprites fade out within n/10 units of a wall (0 = no fade, the default)
	int GfxShotLight;
	int GfxLampGlow;
	int GfxLaserCore;
	int GfxOffBlast; // -offblast <pct>: with Enhanced Lighting off, blasts (explosions) reach this much further on top of -offreach
	int GfxOffReach; // -offreach <pct>: with Enhanced Lighting off, the radius of shots and blasts in weapon_fx.cfg is this much of itself (100 = as written)
	int GfxNoBlastSmoke; // -noblastsmoke: no smoke from explosions (missile trails, afterburner trails and lava haze stay)
	int GfxBountyGlow; // -bountyglow <pct>: strength of the red bubble around the bounty target (always on in bounty mode)
	int GfxShipRadius; // -shipradius <units>: how far a ship's own light reaches (100 = as before; a cube is 20)
	int GfxOffLight, GfxEnhLight; // -offlight / -enhlight <pct>: the light of shots and blasts with Enhanced Lighting off / on
	int GfxEnhShot; // -enhshot <pct>: the cores of shots (core, white, vivid) with Enhanced Lighting on; off keeps them as weapon_fx.cfg says
	int GfxVRLights;         // -vrlights: most moving lights per VR eye
	int GfxVRGlow;           // -vrglow: energy weapons' glow in VR, percent
	int GfxHeadlight;
	int GfxLavaGlow;
	int GfxShotRadius;
	int GfxShipLight;
	int GfxAreaLight;
#else
	int DbgSdlHWSurface;
	int DbgSdlASyncBlit;
#endif
	int LogNetTraffic; 
	int GameLogTimeStamp;
	int GameLogSplit;
	int DemoLog;
	int MemLogTimeStamp;
	int MemLogSplit;
} __pack__ Arg;

extern struct Arg GameArg;

#endif
