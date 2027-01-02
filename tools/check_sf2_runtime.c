/* Silent, read-only ROM probe; not a production save loader. */
#include "snes.h"
#include <time.h>
extern bool rc_enabled, grc_enabled, smooth_on;
extern int pace_cap;
static void check(bool ok, const char *message) { if(!ok) {fprintf(stderr,"%s\n",message);exit(1);} }
static u32 crc32(const void *bytes,size_t size) {
    const u8 *p=bytes;u32 crc=~0u;
    while(size--) {crc^=*p++;for(int i=0;i<8;i++)crc=(crc>>1)^(0xedb88320u & (0u-(crc&1u)));}
    return ~crc;
}
static void word(u8 *out,u32 value) {for(int i=0;i<4;i++)out[i]=(u8)(value>>(8*i));}
static void capture(const char *folder,unsigned frame) {
    char path[1024];check(snprintf(path,sizeof path,"%s/frame-%04u.bmp",folder,frame)>0,"capture path failed");
    FILE *f=fopen(path,"wb");check(f!=NULL,"cannot create capture");
    const unsigned height=ppu_overscan?239:224;u8 header[54]={ 'B','M' };
    word(header+2,54+256*height*4);word(header+10,54);word(header+14,40);
    word(header+18,256);word(header+22,0u-height);header[26]=1;header[28]=32;
    check(fwrite(header,1,54,f)==54 && fwrite(framebuf,4,256*height,f)==256*height,"capture write failed");
    check(fclose(f)==0,"capture close failed");
}
static struct {unsigned frame;u16 mask;} events[1024];
static unsigned event_count;
static void script(const char *path,unsigned frames) {
    FILE *file=fopen(path,"r");check(file!=NULL,"cannot open input script");
    char line[128];unsigned previous=0;
    while(fgets(line,sizeof line,file)) {
        if(line[0]=='#' || line[0]=='\n')continue;
        unsigned at,mask;char extra;
        check(sscanf(line,"%u %x %c",&at,&mask,&extra)==2 && at<frames && mask<=65535
            && (!event_count || at>previous) && event_count<1024,"invalid input script");
        events[event_count].frame=at;events[event_count++].mask=(u16)mask;previous=at;
    }
    check(!ferror(file),"input script read failed");fclose(file);
}
static void frame(unsigned n) {
    u16 buttons=0;for(unsigned i=0;i<event_count && events[i].frame<=n;i++)buttons=events[i].mask;
    snes_set_pad(0,buttons);snes_set_pad(1,0);
    snes_run_frame();
    /* Emulate APU normally, discard samples without opening an audio device. */
    s16 samples[4096*2];while(apu_take_samples(samples,4096)>0){}
}
int main(int argc,char **argv) {
    check(argc>=3 && argc<=6,"usage: starfox_sf2_runtime_check EXISTING_ROM EXISTING_CAPTURE_DIRECTORY [FRAMES [INPUT_SCRIPT [CHECKPOINT_FRAME]]]");
    unsigned frames=1200;
    if(argc>=4) {char *end;unsigned long value=strtoul(argv[3],&end,10);check(!*end && value>=600 && value<=12000,"frames must be 600..12000");frames=(unsigned)value;}
    if(argc>=5)script(argv[4],frames);
    unsigned halfway=frames/2;
    if(argc==6) {char *end;unsigned long value=strtoul(argv[5],&end,10);check(!*end && value>0 && value<frames,"checkpoint frame must be inside the run");halfway=(unsigned)value;}
    FILE *f=fopen(argv[1],"rb");check(f!=NULL,"cannot read existing ROM");
    check(fseek(f,0,SEEK_END)==0 && ftell(f)==1048576 && fseek(f,0,SEEK_SET)==0,"expected headerless 1 MiB SF2 ROM");
    rom=malloc(1048576);check(rom!=NULL,"ROM allocation failed");rom_size=1048576;
    check(fread(rom,1,rom_size,f)==rom_size,"ROM read failed");fclose(f);
    check(crc32(rom,rom_size)==0x87653732u,"unsupported SF2 ROM revision");
    rc_enabled=grc_enabled=smooth_on=false;pace_cap=hd_scale=apu_hq=0;apu_dual=false;
    snes_init();hd_reset();
    const clock_t begin=clock();
    for(unsigned n=0;n<halfway;n++){frame(n);if(n==299)capture(argv[2],300);}
    Ser checkpoint={0};snes_serialize(&checkpoint);
    check(checkpoint.pos>100000 && checkpoint.pos<2*1024*1024,"unexpected checkpoint size");
    for(unsigned n=halfway;n<frames;n++){frame(n);if(n==299)capture(argv[2],300);}
    const u32 expected_wram=crc32(wram,sizeof wram),expected_frame=crc32(framebuf,sizeof framebuf);
    const u64 expected_clock=master_clock;capture(argv[2],frames);
    Ser end_state={0};snes_serialize(&end_state);
    Ser restore={checkpoint.buf,0,checkpoint.pos,true};snes_serialize(&restore);snes_state_loaded();hd_reset();
    check(restore.pos==checkpoint.pos,"checkpoint load length mismatch");
    for(unsigned n=halfway;n<frames;n++)frame(n);
    Ser resumed={0};snes_serialize(&resumed);
    check(master_clock==expected_clock && crc32(wram,sizeof wram)==expected_wram && crc32(framebuf,sizeof framebuf)==expected_frame,"checkpoint continuation diverged");
    check(resumed.pos==end_state.pos && memcmp(resumed.buf,end_state.buf,resumed.pos)==0,"serialized continuation diverged");
    unsigned visible=0;for(unsigned i=0;i<256*224;i++)visible+=(framebuf[i]&0xffffff)!=0;
    check(visible>100,"final frame is blank");
    printf("sf2 vanilla_frames=%u replayed_frames=%u checkpoint_bytes=%zu wram=%08x framebuffer=%08x clock=%llu visible_pixels=%u continuation=identical cpu_seconds=%.3f\n",
        frames,frames-halfway,checkpoint.pos,expected_wram,expected_frame,expected_clock,visible,(double)(clock()-begin)/CLOCKS_PER_SEC);
    free(checkpoint.buf);free(end_state.buf);free(resumed.buf);free(rom);return 0;
}
