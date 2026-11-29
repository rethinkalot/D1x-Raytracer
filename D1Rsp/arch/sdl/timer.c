/*
 *
 * SDL library timer functions
 *
 */

#include <SDL/SDL.h>

#include "maths.h"
#include "timer.h"
#include "config.h"
#ifdef RT_DX12
#include <windows.h>
#include "Renderer.h"
#endif

static fix64 F64_RunTime = 0;

void timer_update(void)
{
    static ubyte init = 1;
    static fix64 last_tv = 0;
    // Widen before multiplication: SDL's 32-bit result otherwise wraps every
    // 65.536 seconds, even though the destination variable is 64-bit.
    fix64 cur_tv = (fix64)SDL_GetTicks()*F1_0/1000;
    fix64 elapsed;
    if (init) { last_tv=cur_tv;init=0; }
    elapsed=cur_tv>last_tv ? cur_tv-last_tv : 0;
#ifdef RT_DX12
    {
        static LARGE_INTEGER frequency;
        static LONGLONG previous_counter;
        static LONGLONG remainder;
        static int high_resolution_active;
        LARGE_INTEGER counter;
        if (RT_VRActive() &&
            (frequency.QuadPart>0 || QueryPerformanceFrequency(&frequency)) &&
            QueryPerformanceCounter(&counter)) {
            if(high_resolution_active && counter.QuadPart>=previous_counter) {
                const LONGLONG delta=counter.QuadPart-previous_counter;
                const LONGLONG fraction=(delta%frequency.QuadPart)*F1_0+remainder;
                elapsed=(delta/frequency.QuadPart)*F1_0+fraction/frequency.QuadPart;
                remainder=fraction%frequency.QuadPart;
            } else remainder=0;
            previous_counter=counter.QuadPart;
            high_resolution_active=1;
        } else { high_resolution_active=0;remainder=0; }
    }
#endif
    F64_RunTime+=elapsed;
    last_tv=cur_tv;
}

fix64 timer_query(void)
{
	return (F64_RunTime);
}

void timer_delay(fix seconds)
{
	SDL_Delay(f2i(fixmul(seconds, i2f(1000))));
}

// Replacement for timer_delay which considers calc time the program needs between frames (not reentrant)
void timer_delay2(int fps)
{
	static u_int32_t FrameStart=0;
	u_int32_t FrameLoop=0;

	while (FrameLoop < 1000/(GameCfg.VSync?MAXIMUM_FPS:fps))
	{
		u_int32_t tv_now = SDL_GetTicks();
		if (FrameStart > tv_now)
			FrameStart = tv_now;
		if (!GameCfg.VSync)
			SDL_Delay(1);
		FrameLoop=tv_now-FrameStart;
	}

	FrameStart=SDL_GetTicks();
}
