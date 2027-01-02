#include "starfox/sf2/session.h"
#include "snes.h"
#include <limits.h>
extern bool rc_enabled,grc_enabled,smooth_on,emu_clone,ppu_skip,gsu_skip_run;
extern int hd_debug,ppu_blend_num,ppu_blend_den;
void sf2_reset_audio_output(void);
void sf2_reset_bus_output(void);
static Ser cold;
static bool opened;
static uint64_t frames;
static uint32_t game_crc(const uint8_t *p,size_t n) {
    uint32_t crc=~0u;
    while(n--){crc^=*p++;for(unsigned i=0;i<8;i++)crc=(crc>>1)^(0xedb88320u & (0u-(crc&1u)));}
    return ~crc;
}
int starfox_sf2_open(const uint8_t *game,size_t size,const uint8_t *battery,size_t battery_size) {
    if(opened)return SF2_BUSY;
    if(!game || size!=1048576 || game_crc(game,size)!=0x87653732u
        || (battery_size!=0 && battery_size!=SF2_BATTERY_SIZE)
        || (battery_size && !battery))return SF2_BAD_INPUT;
    uint8_t *copy=malloc(size);if(!copy)return SF2_NO_MEMORY;
    memcpy(copy,game,size);
    if(!cold.buf) {
        /* Capture pristine initialized C globals once. Never load user bytes
           through the upstream native serializer. Its payload stays private. */
        cold.cap=1024*1024;cold.buf=malloc(cold.cap);
        if(!cold.buf){free(copy);cold.cap=0;return SF2_NO_MEMORY;}
        snes_serialize(&cold);
    }
    Ser restore={cold.buf,0,cold.pos,true};snes_serialize(&restore);
    rom=copy;rom_size=(u32)size;
    rc_enabled=grc_enabled=smooth_on=emu_clone=ppu_skip=gsu_skip_run=false;
    hd_scale=hd_debug=0;ppu_blend_num=0;ppu_blend_den=1;
    sf2_reset_bus_output();sf2_reset_audio_output();
    memset(framebuf,0,sizeof framebuf);memset(ppu_hdmask,0,sizeof ppu_hdmask);
    snes_init();snes_state_loaded();hd_ctx(0);hd_reset();
    if(battery_size)memcpy(gsu_ram,battery,battery_size);
    frames=0;opened=true;return SF2_OK;
}
int starfox_sf2_step(uint16_t p1,uint16_t p2) {
    if(!opened)return SF2_CLOSED;
    snes_set_pad(0,p1);snes_set_pad(1,p2);snes_run_frame();++frames;return SF2_OK;
}
int starfox_sf2_video(StarfoxSf2Video *out) {
    if(!opened)return SF2_CLOSED;
    if(!out)return SF2_BAD_INPUT;
    *out=(StarfoxSf2Video){framebuf,256,ppu_overscan?239u:224u,256,frames,master_clock};return SF2_OK;
}
size_t starfox_sf2_audio(int16_t *out,size_t capacity_frames) {
    if(!opened || !out || !capacity_frames)return 0;
    const int bounded=(int)(capacity_frames>8192?8192:capacity_frames);
    return (size_t)apu_take_samples(out,bounded);
}
int starfox_sf2_battery(uint8_t *out,size_t size) {
    if(!opened)return SF2_CLOSED;
    if(!out || size!=SF2_BATTERY_SIZE)return SF2_BAD_INPUT;
    memcpy(out,gsu_ram,size);return SF2_OK;
}
void starfox_sf2_close(void) {
    if(!opened)return;
    free(rom);rom=NULL;rom_size=0;opened=false;frames=0;
    memset(framebuf,0,sizeof framebuf);sf2_reset_audio_output();
}
