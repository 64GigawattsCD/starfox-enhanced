#pragma once
#include <stddef.h>
#include <stdint.h>
#if defined(_WIN32)
# if defined(STARFOX_SF2_BUILD)
#  define SF2_API __declspec(dllexport)
# else
#  define SF2_API __declspec(dllimport)
# endif
#else
# define SF2_API __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
extern "C" {
#endif
/* One session per module; all calls belong to the same host thread.
   No filesystem or host device access. ROM/battery buffers are copied. */
enum { SF2_OK=0, SF2_BAD_INPUT=1, SF2_BUSY=2, SF2_CLOSED=3, SF2_NO_MEMORY=4 };
enum { SF2_BATTERY_SIZE=65536, SF2_AUDIO_RATE=48000,
       SF2_MASTER_RATE=21477272, SF2_FRAME_CYCLES=1364*262 };
/* Schedule video frames at MASTER_RATE / FRAME_CYCLES, not a rounded 60 Hz.
   Pad masks use SNES serial order: B=0x8000, Y=0x4000, Select=0x2000,
   Start=0x1000, Up/Down/Left/Right=0x0800/0400/0200/0100,
   A=0x0080, X=0x0040, L=0x0020, R=0x0010. */
typedef struct {
    const uint32_t *argb; /* 0xAARRGGBB; borrowed until next step/close */
    unsigned width,height,stride_pixels;
    uint64_t frames,master_clock;
} StarfoxSf2Video;
SF2_API int starfox_sf2_open(const uint8_t *game,size_t game_size,const uint8_t *battery,size_t battery_size);
SF2_API int starfox_sf2_step(uint16_t p1,uint16_t p2);
SF2_API int starfox_sf2_video(StarfoxSf2Video *out);
/* Interleaved signed 16-bit stereo, up to capacity_frames; consumes samples.
   Drain after each step into the host audio queue. Calls stay on the session
   thread; the audio callback must consume its own queue, not call this API. */
SF2_API size_t starfox_sf2_audio(int16_t *out,size_t capacity_frames);
SF2_API int starfox_sf2_battery(uint8_t *out,size_t size);
SF2_API void starfox_sf2_close(void);
#ifdef __cplusplus
}
#endif
