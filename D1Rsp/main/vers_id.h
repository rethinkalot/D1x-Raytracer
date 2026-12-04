/* Version defines */

#ifndef _VERS_ID
#define _VERS_ID

#define __stringize2(X)	#X
#define __stringize(X)	__stringize2(X)

#define DXX_VERSION_MAJOR __stringize(DXX_VERSION_MAJORi)
#define DXX_VERSION_MINOR __stringize(DXX_VERSION_MINORi)
#define DXX_VERSION_MICRO __stringize(DXX_VERSION_MICROi)

#if DXX_VERSION_MICROi
#define RH_VERSION DXX_VERSION_MAJOR "." DXX_VERSION_MINOR "." DXX_VERSION_MICRO
#else
#define RH_VERSION DXX_VERSION_MAJOR "." DXX_VERSION_MINOR
#endif

#define BASED_VERSION "Registered v1.5 Jan 5, 1996"
#define VERSION DXX_VERSION_MAJOR "." DXX_VERSION_MINOR "." DXX_VERSION_MICRO
// Test build number at the end of the version text (main menu bottom, window title, log).
// Display only: the network version stays DXX_VERSION_*. Same number in all four builds
// (D1/D2 SLikeNet, D1/D2 raytracer); raise by 0.1 for each test build.
#define D1R_BUILD "4.0"
#define DESCENT_VERSION "D1X Raytracer " RH_VERSION " SLikeNet " D1R_BUILD

extern const char g_descent_build_datetime[21];

#endif /* _VERS_ID */
