/* Additional host reset for state omitted by the upstream machine serializer. */
#include "../../third_party/arwing2/src/mem.c"
void sf2_reset_bus_output(void) {
    memset(pad_state,0,sizeof pad_state);memset(rdq,0,sizeof rdq);
    rdq_n=0;rdq_id=0;cpu_instr_id=0;hd_dma_src=-1;
    frame_done=false;nmi_line=irq_line=false;
    pace_cap=0;pace_off=pace_boost=false;pace_cfrac=0;pace_vbl=255;
    gsu_mul=gsu_base_mul=256;
}
