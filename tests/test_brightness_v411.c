/* Deterministic brightness wire tests for v4.1.1. Includes the actual
 * production screen.c so brightness_wire_command() is the exact six-byte
 * command written by ts_screen_init(). No serial device is opened. */
#include "../openwrt/package/turing-screen/src/ts.h"
#include <stdio.h>
#include <string.h>
#include "../openwrt/package/turing-screen/src/screen.c"
static int failures, checks;
static void expect(int ok,const char *what,int p) { checks++; if(!ok) { failures++; fprintf(stderr,"FAIL pct %d: %s\n",p,what); } }
int main(void)
{
    unsigned previous_raw=256;
    for(int p=-10;p<=110;p++) {
        int c=p<0?0:p>100?100:p;
        unsigned direct=(unsigned)((c*255+50)/100), want=255u-direct;
        unsigned char buf[16]; memset(buf,0xA5,sizeof(buf));
        brightness_wire_command(buf,p);
        unsigned got=((unsigned)buf[0]<<2) | ((unsigned)buf[1]>>6);
        expect(got==want,"wire header a1 raw complement",p);
        expect(buf[1]==(unsigned char)((want&3u)<<6) && buf[2]==0 && buf[3]==0 && buf[4]==0 && buf[5]==110,"exact packed six bytes and opcode 110",p);
        expect(buf[6]==0xA5 && buf[15]==0xA5,"writes exactly six bytes",p);
        if(p>=0 && p<=100) { expect(want<previous_raw,"raw decreases strictly as percent rises",p); previous_raw=want; }
        if(p==0 || p==1 || p==25 || p==50 || p==80 || p==99 || p==100 || p<0 || p>100) printf("percent=%4d -> raw a1=%3u header=%02X %02X %02X %02X %02X %02X\n",p,want,buf[0],buf[1],buf[2],buf[3],buf[4],buf[5]);
    }
    printf("RESULT: %d checks, %d failures; 0%% -> raw255 / 100%% -> raw0; full 0..100 range and clamps covered.\n",checks,failures);
    return failures?1:0;
}
