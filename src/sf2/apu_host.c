/* Include the pinned implementation to reset its private presentation state
   without changing the upstream source or exporting internals to the host. */
#include "../../third_party/arwing2/src/apu.c"
void sf2_reset_audio_output(void) {
    memset(outbuf,0,sizeof outbuf);memset(outbuf2,0,sizeof outbuf2);
    out_w=out_r=out2_w=out2_r=0;
    memset(rs_hist,0,sizeof rs_hist);rs_in=rs_out=0;
    memset(hq_acc,0,sizeof hq_acc);memset(hq_echo_prev,0,sizeof hq_echo_prev);hq_par=0;
    apu_silent=false;apu_hq=0;apu_dual=false;
}
