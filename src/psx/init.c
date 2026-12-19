#include "ns.h"
#include "math.h"
#include "pad.h"
#include "psx/r3000a.h"
#include "psx/gpu.h"
#include "psx/card.h"
#include "psx/cdr.h"
#include <LIBAPI.H>
#include <LIBETC.H>
#include <LIBGS.H>

#ifdef CFLAGS_ORIG_IMPL
/* .sbss */
long rcnt_event;
#else
extern long (*InterruptCallback(int irq, long (*callback)(void)))(void);
#endif
/* .scratchpad */
psx_scratch __attribute__((section(".scratchpad"))) scratch;

extern ns_struct ns;
extern int use_cd;
extern eid_t insts[8];
extern page_struct texture_pages[16];

int init() {
  int i;
  for (i=0;i<1024;i++)
    ((uint8_t*)&scratch)[i] = 0; /* clear scratch memory */
  GsSetWorkBase(0); /* extended graphics lib is not used */
  InitGeom(); /* initialize gte  */
  if (use_cd) { /* use_cd? */
    ResetCallback();
    CdInit(); /* initialize cdrom */
  }
  PadSetup(2); /* initialize 2 joypads */
  CardInit(); /* initialize memcard */
  EnterCriticalSection(); /* disable interrupts */
  StopRCnt(RCntCNT2); /* stop root counter if active */
#ifdef CFLAGS_ORIG_IMPL
  rcnt_event = OpenEvent(RCntCNT2, EvSpINT, EvMdINTR, RIncTickCount); /* set root counter handler */
  EnableEvent(rcnt_event); /* enable handler for root counter interrupt */
#else
  /* newer SDK setup for root counter */
  InterruptCallback(6, RIncTickCount); /* set root counter handler */
#endif
  SetRCnt(RCntCNT2, 0x1000, RCntMdINTR); /* set parameters for root counter */
  StartRCnt(RCntCNT2); /* start root counter */
  ExitCriticalSection(); /* re-enable interrupts */
  GpuInit(); /* initialize gpu */
  sranda2(); /* seed random generator */
  for (i=0;i<3;i++)
    insts[i] = EID_NONE;
  for (i=0;i<16;i++)
    texture_pages[i].eid = EID_NONE;
  ns.draw_skip_counter = 0;
  if (use_cd) { /* use_cd? */
    CdReadFileSys(); /* read filesystem */
  }
  return SUCCESS;
}

int kill() {
  CdControl(CdlStop, 0, 0); /* stop cdrom */
  StopCallback();
  CardKill(); /* kill memcard */
  // sub_8003E490(); /* wraps StopPAD2() */
  StopPAD();
  ResetGraph(3);
  EnterCriticalSection(); /* disable interrupts */
  StopRCnt(RCntCNT2); /* stop root counter */
#ifdef CFLAGS_ORIG_IMPL
  DisableEvent(rcnt_event); /* disable event handler for root counter interrupt */
  CloseEvent(rcnt_event); /* close event handler */
#else
  /* newer SDK cleanup for root counter */
  InterruptCallback(6, 0);
#endif
  ExitCriticalSection(); /* re-enable interrupts */
  return SUCCESS;
}
