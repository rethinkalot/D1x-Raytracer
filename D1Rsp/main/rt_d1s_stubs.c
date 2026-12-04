/*
 * D1X Raytracer: D1sp features that only exist in its OpenGL build, done the raytracer's way or as
 * no-ops, so the shared D1sp game code builds unchanged.
 *
 *  - 3D cockpit: the raytracer draws its own cockpit model (RTgr.c). The HUD on the cockpit's
 *    screens goes through D1sp's cockpit3d_hud_* calls, implemented here with the raytracer's
 *    HUD texture and raster triangles (same as the D1/D2 raytracer's own gauges code).
 *  - OpenVR: the raytracer's VR (RT_VR*) replaces D1sp's OpenGL headset code.
 */

#include <string.h>
#include "pstypes.h"
#include "maths.h"
#include "vecmat.h"
#include "gr.h"
#include "3d.h"
#include "game.h"
#include "vr.h"
#include "cockpit3d.h"
#include "RTgr.h"
#include "dx12.h"
#include "Renderer.h"

#define C3D_HUD_SIZE 1024.0f

// ---------------------------------------------------------------------------------------------
// 3D cockpit

int cockpit3d_available(void) { return 1; }   // the raytracer always has its cockpit model
void cockpit3d_reload_config(void) {}
void cockpit3d_draw(void) {}
void cockpit3d_free_gl(void) {}
int cockpit3d_view_height(int screen_height) { return screen_height; } // the raytracer shifts the picture itself
fix cockpit3d_world_zoom(void) { extern fix Render_zoom; return Render_zoom; }

int cockpit3d_hud_begin_ex(int clear)
{
	if (clear)
		dx12_set_render_target(g_rt_cockpit_settings.cockpit_hud_texture);
	else
		dx12_set_render_target_no_clear(g_rt_cockpit_settings.cockpit_hud_texture);
	RT_RasterSetViewport(0, 0, (int)C3D_HUD_SIZE, (int)C3D_HUD_SIZE);
	return 1;
}

int cockpit3d_hud_begin(void) { return cockpit3d_hud_begin_ex(1); }

void cockpit3d_hud_end(void)
{
	dx12_set_render_target(RT_RESOURCE_HANDLE_NULL);
	RT_RasterSetViewport(0, 0, grd_curscreen->sc_w, grd_curscreen->sc_h);
}

// HUD pixels (0..1024, y down) to raster clip space
static RT_Vec3 c3d_ndc(float x, float y)
{
	return RT_Vec3Make(x / (C3D_HUD_SIZE / 2.0f) - 1.0f, -(y / (C3D_HUD_SIZE / 2.0f) - 1.0f), 0.0f);
}

static void c3d_raster_quad(const float x[4], const float y[4], float alpha)
{
	RT_RasterTriVertex tri[6];
	static const int order[6] = { 0, 1, 2, 0, 2, 3 };
	int i;
	memset(tri, 0, sizeof(tri));
	for (i = 0; i < 6; i++) {
		tri[i].pos = c3d_ndc(x[order[i]], y[order[i]]);
		tri[i].color = RT_Vec4Make(0.0f, 0.0f, 0.0f, alpha);
	}
	RT_RasterTriangles(&(RT_RasterTrianglesParams){ .num_vertices = 6, .vertices = tri, .texture_handle = { 0 } }, 1);
}

// Black polygon (the dark part of an energy bar)
void cockpit3d_hud_quad(const float x[4], const float y[4])
{
	c3d_raster_quad(x, y, 1.0f);
}

// Black rectangle with alpha (screen fades)
void cockpit3d_hud_fill(float x1, float y1, float x2, float y2, float alpha)
{
	const float xs[4] = { x1, x2, x2, x1 };
	const float ys[4] = { y1, y1, y2, y2 };
	if (alpha <= 0.0f)
		return;
	c3d_raster_quad(xs, ys, alpha > 1.0f ? 1.0f : alpha);
}

// ---------------------------------------------------------------------------------------------
// OpenVR: the raytracer's own VR replaces D1sp's OpenGL headset code

int VR_eye_pass = 0;
int VR_eyes_rendered = 0;
float VR_eye_tangents[4];
int VR_guided_view = 0;
int ogl_vr_frustum_active = 0;
float ogl_vr_frustum[4];

int  vrsys_active(void) { return RT_VRActive(); }
int  vrsys_paced(void) { return RT_VRCompositorPaced(); }
void vrsys_recenter(void) {}
float vrsys_reticle_scale(void) { return 1.0f; }
void vrsys_set_flash(float r, float g, float b) { (void)r; (void)g; (void)b; }
void vrsys_set_menu_over_level(int on) { (void)on; }
int  vr_guided_view_active(void) { return 0; }
int  vr_palfx(int on, float r, float g, float b) { (void)on; (void)r; (void)g; (void)b; return 0; }
void vr_startup(void) {}
void vr_shutdown(void) {}
int  vr_compositor_paced(void) { return RT_VRCompositorPaced(); }
void vr_render_eyes(void) {}
void vr_present(void) {}
void vr_ui_begin(void) {}
void vr_handle_event(struct d_event *event) { (void)event; }
void vr_apply_eye(const vms_matrix *base, const vms_vector *pos, vms_matrix *orient_out, vms_vector *pos_out)
{
	*orient_out = *base;
	*pos_out = *pos;
}

// ---------------------------------------------------------------------------------------------
// Display queries D1sp's resolution menu and frame limiter use. D1sp implements them in its
// OpenGL arch/ogl/gr.c; the raytracer's display code is RT/RTgr.c. (Same as D2Rsp's rt_d2s_stubs.c.)

#include <windows.h>
#include <SDL.h>
#include <SDL_syswm.h>

// Size of the monitor the game window is on (the primary one before the window exists).
int gr_monitor_size(int *w, int *h)
{
	HWND hw = NULL;
	HMONITOR mon;
	MONITORINFO mi;
	SDL_SysWMinfo info;
	POINT origin = { 0, 0 };

	SDL_VERSION(&info.version);
	if (SDL_GetWMInfo(&info) > 0)
		hw = info.window;
	mon = hw ? MonitorFromWindow(hw, MONITOR_DEFAULTTONEAREST) : MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
	mi.cbSize = sizeof(mi);
	if (!GetMonitorInfo(mon, &mi))
		return 0;
	*w = mi.rcMonitor.right - mi.rcMonitor.left;
	*h = mi.rcMonitor.bottom - mi.rcMonitor.top;
	return 1;
}

// The raytracer has its own VSync switch in its render settings, so D1sp's
// GameCfg.VSync item stays hidden and the frame cap follows PlayerCfg.maxFps.
int gr_vsync_supported(void)
{
	return 0;
}

// D1sp's 3D-cockpit HUD tints its OpenGL bitmaps; the raytracer HUD above draws untinted.
void ogl_set_bitmap_tint(float r, float g, float b, float a)
{
	(void)r; (void)g; (void)b; (void)a;
}

// The Descent icon (resource 101, arch/win32/raytracer-icon.rc) on the game window: title bar,
// taskbar and Alt-Tab. SDL 1.2 only looks for an icon named after the app.
void rt_set_window_icon(void)
{
	SDL_SysWMinfo info;
	HICON big, small;

	SDL_VERSION(&info.version);
	if (SDL_GetWMInfo(&info) <= 0 || !info.window)
		return;
	big = (HICON)LoadImage(GetModuleHandle(NULL), MAKEINTRESOURCE(101), IMAGE_ICON,
		GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
	small = (HICON)LoadImage(GetModuleHandle(NULL), MAKEINTRESOURCE(101), IMAGE_ICON,
		GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
	if (big)
		SendMessage(info.window, WM_SETICON, ICON_BIG, (LPARAM)big);
	if (small)
		SendMessage(info.window, WM_SETICON, ICON_SMALL, (LPARAM)small);
}
