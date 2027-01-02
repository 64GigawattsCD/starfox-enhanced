/* Fork-owned host glue. No generated game instructions or data. */
#include "recomp.h"
const RcEntry rc_entries[1] = {{0}};
const int rc_count = 0;
typedef struct { u32 key; void (*fn)(int); int idx; } GrcEntry;
const GrcEntry grc_entries[1] = {{0}};
const int grc_count = 0;
void cov_note_jump(u32 from, u32 to) { (void)from; (void)to; }
void cov_note_ramexec(u32 ram, u32 source) { (void)ram; (void)source; }
