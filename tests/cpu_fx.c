/* SPDX-License-Identifier: MPL-2.0 */
/* the voice with the eight machine effects on (argument: only that slot on, 0..15; 99: none), ns a sample on this computer */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "yk.h"
#include "fx.h"
static int16_t pool[FX_POOL_CELLS], dly[YK_DLY_LEN];
int main(int argc,char**argv){ float b[128]; yk_params_t P; memset(&P,0,sizeof P); P.cutoff=.6f;P.peak=.4f;P.dly_time=.4f;P.dly_fb=.35f;P.dly_level=.25f;P.time_mul=1;P.env=.4f;
 yk_init(dly); fx_init(pool); int only=argc>1?atoi(argv[1]):-1;
 fx_attach_delay(dly,YK_DLY_LEN); for(int s=0;s<16;s++){fx_slot(s,s); fx_set(s,only<0||only==s,0.6f,0);} yk_set(&P); yk_note_on(45,100);
 clock_t t0=clock(); long n=0; for(int k=0;k<20000;k++){ yk_render(b,128); fx_render(b,128); n+=128;}
 printf("%d %.0f ns\n", only, (double)(clock()-t0)/CLOCKS_PER_SEC/n*1e9); }
