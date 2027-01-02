#include "starfox/sf2/session.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void check(int ok,const char *why){if(!ok){fprintf(stderr,"%s\n",why);exit(1);}}
static uint32_t checksum(const void *buffer,size_t length){
    const uint8_t *p=buffer;uint32_t c=~0u;
    while(length--){c^=*p++;for(int i=0;i<8;i++)c=(c>>1)^(0xedb88320u & (0u-(c&1u)));}return ~c;
}
static uint32_t video[1200],audio[1200];static size_t samples[1200];
static uint8_t battery[SF2_BATTERY_SIZE],reference_battery[SF2_BATTERY_SIZE];
int main(int argc,char **argv){
    check(argc==2,"usage: starfox_sf2_session_check EXISTING_ROM");
    FILE *f=fopen(argv[1],"rb");check(f!=NULL,"ROM missing");
    uint8_t *game=malloc(1048576);check(game!=NULL,"allocation failed");
    check(fread(game,1,1048576,f)==1048576 && fgetc(f)==EOF,"ROM size mismatch");fclose(f);
    StarfoxSf2Video view;int16_t pcm[4096*2];
    check(starfox_sf2_step(0,0)==SF2_CLOSED && starfox_sf2_video(&view)==SF2_CLOSED,"closed session accepted frame access");
    check(starfox_sf2_battery(battery,sizeof battery)==SF2_CLOSED,"closed session exported battery");
    check(starfox_sf2_open(NULL,1048576,NULL,0)==SF2_BAD_INPUT,"null ROM accepted");
    game[0]^=1;check(starfox_sf2_open(game,1048576,NULL,0)==SF2_BAD_INPUT,"wrong ROM accepted");game[0]^=1;
    check(starfox_sf2_open(game,1048576,NULL,1)==SF2_BAD_INPUT,"invalid battery accepted");
    for(unsigned pass=0;pass<2;pass++){
        check(starfox_sf2_open(game,1048576,NULL,0)==SF2_OK,"session launch failed");
        check(starfox_sf2_open(game,1048576,NULL,0)==SF2_BUSY,"second owner accepted");
        check(starfox_sf2_audio(pcm,4096)==0,"stale audio on launch");
        check(starfox_sf2_video(&view)==SF2_OK && view.frames==0 && view.master_clock==0,"cold launch retained timing");
        uint64_t total_samples=0;
        for(unsigned n=0;n<1200;n++){
            check(starfox_sf2_step(0,0)==SF2_OK,"step failed");
            check(starfox_sf2_video(&view)==SF2_OK && view.frames==n+1 && view.width==256 && view.height==224 && view.stride_pixels==256,"invalid frame metadata");
            const uint32_t v=checksum(view.argb,view.width*view.height*4);
            size_t count=starfox_sf2_audio(pcm,4096);check(count>0 && count<4096,"invalid audio batch");
            check(starfox_sf2_audio(pcm+count*2,4096-count)==0,"audio batch did not drain");
            const uint32_t a=checksum(pcm,count*2*sizeof *pcm);total_samples+=count;
            if(!pass){video[n]=v;audio[n]=a;samples[n]=count;}
            else check(video[n]==v && audio[n]==a && samples[n]==count,"relaunch video/audio continuation diverged");
        }
        check(view.master_clock==428795132ull,"original timing differs from independent runtime probe");
        check(starfox_sf2_battery(battery,sizeof battery)==SF2_OK,"battery export failed");
        if(!pass)memcpy(reference_battery,battery,sizeof battery);
        else check(!memcmp(reference_battery,battery,sizeof battery),"relaunch battery differs");
        printf("session pass=%u frames=%llu clock=%llu video=%08x audio_frames=%llu battery=%08x\n",pass,view.frames,view.master_clock,video[1199],total_samples,checksum(battery,sizeof battery));
        starfox_sf2_close();starfox_sf2_close();check(starfox_sf2_audio(pcm,4096)==0,"closed audio exposed");
        if(!pass){
            for(unsigned i=0;i<sizeof battery;i++)battery[i]=(uint8_t)(i*31u+7u);
            check(starfox_sf2_open(game,1048576,battery,sizeof battery)==SF2_OK,"battery import failed");
            uint8_t imported[SF2_BATTERY_SIZE];check(starfox_sf2_battery(imported,sizeof imported)==SF2_OK && !memcmp(imported,battery,sizeof battery),"battery import changed bytes");
            check(starfox_sf2_battery(imported,sizeof imported-1)==SF2_BAD_INPUT,"short battery buffer accepted");
            for(unsigned n=0;n<360;n++)check(starfox_sf2_step(n%100<2?0x1000:0x80,0x200)==SF2_OK,"dirty session failed");
            starfox_sf2_close();
        }
    }
    free(game);puts("sf2 host lifecycle=passed per_frame_video_audio=identical battery_import_export=passed");return 0;
}
