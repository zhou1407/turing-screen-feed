/* Host unit tests for the packed-rectangle delta planner + realistic frames.
 * Build (Windows host, zig cc): see tools/build-delta-test.ps1.  No router is
 * touched by this program. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "ts.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static uint32_t rng_state = 0x12345678u;
static uint32_t rnd(void) { uint32_t x=rng_state; x^=x<<13; x^=x>>17; x^=x<<5; rng_state=x; return x; }

/* Apply exactly what the wire opcode 197 commands would do to the old image:
 * replace RGB565 pixels of each rectangle from newfb, packed row-major. */
static int overlay_ok(const uint16_t *oldfb, const uint16_t *newfb, const ts_dirty_rect *r, int n, int w, int h)
{
    uint16_t *sim = malloc((size_t)w*h*2);
    memcpy(sim, oldfb, (size_t)w*h*2);
    for (int i=0;i<n;i++) {
        CHECK(r[i].x>=0 && r[i].y>=0 && r[i].w>0 && r[i].h>0);
        CHECK(r[i].x+r[i].w<=w && r[i].y+r[i].h<=h);
        for(int y=r[i].y;y<r[i].y+r[i].h;y++) for(int x=r[i].x;x<r[i].x+r[i].w;x++)
            sim[(size_t)y*w+x]=newfb[(size_t)y*w+x];
    }
    int same=memcmp(sim,newfb,(size_t)w*h*2)==0;
    free(sim);
    return same;
}
static void assert_rects_valid(const ts_dirty_rect *r,int n,int w,int h)
{
    size_t total=0;
    for(int i=0;i<n;i++){
        CHECK(r[i].x>=0 && r[i].y>=0 && r[i].w>0 && r[i].h>0);
        CHECK(r[i].x+r[i].w<=w && r[i].y+r[i].h<=h);
        total+=(size_t)r[i].w*r[i].h;
        for(int j=0;j<i;j++)
            CHECK(r[i].x+r[i].w<=r[j].x || r[j].x+r[j].w<=r[i].x || r[i].y+r[i].h<=r[j].y || r[j].y+r[j].h<=r[i].y);
    }
    CHECK(total<=(size_t)w*h);
}

static void print_stats(const char *name,const ts_dirty_rect *r,int n,int w,int h)
{
    size_t pix=0; for(int i=0;i<n;i++) pix+=(size_t)r[i].w*r[i].h;
    size_t bytes=pix*2+(size_t)n*6;
    printf("%-28s rects=%4d pixels=%6zu bytes=%7zu (%.2f%% payload; full=307200) est_send=%.3fs\n",name,n,pix,bytes,100.0*pix/(double)(w*h),(bytes/307200.0)*1.5);
}
static int test_frame(const char *name,const uint16_t*a,const uint16_t*b)
{
    ts_dirty_rect r[TS_DELTA_MAX_RECTS];
    int n=ts_diff_rects(a,b,TS_SCREEN_W,TS_SCREEN_H,r,TS_DELTA_MAX_RECTS);
    if(n<0){printf("FAIL frame planner %s n=%d\n",name,n);failures++;return n;}
    print_stats(name,r,n,TS_SCREEN_W,TS_SCREEN_H);
    CHECK(overlay_ok(a,b,r,n,TS_SCREEN_W,TS_SCREEN_H)); assert_rects_valid(r,n,TS_SCREEN_W,TS_SCREEN_H);
    return n;
}

int main(void)
{
    const int W=TS_SCREEN_W,H=TS_SCREEN_H; size_t bytes=(size_t)W*H*2;
    uint16_t*a=malloc(bytes),*b=malloc(bytes),*c=malloc(bytes); ts_dirty_rect r[TS_DELTA_MAX_RECTS];
    /* Geometry basics */
    for(size_t i=0;i<(size_t)W*H;i++)a[i]=0x1234; memcpy(b,a,bytes);
    CHECK(ts_diff_rects(a,b,W,H,r,TS_DELTA_MAX_RECTS)==0);
    b[(size_t)319*W+479]=0xFFFF;
    int n=ts_diff_rects(a,b,W,H,r,TS_DELTA_MAX_RECTS);
    CHECK(n==1); CHECK(r[0].x==464&&r[0].y==312&&r[0].w==16&&r[0].h==8); CHECK(overlay_ok(a,b,r,n,W,H));
    memcpy(b,a,bytes); b[2*W+2]=1; b[2*W+34]=2; /* blocks 0 and 2: tile 1 is absorbed gap */
    n=ts_diff_rects(a,b,W,H,r,TS_DELTA_MAX_RECTS); CHECK(n==1); CHECK(r[0].x==0&&r[0].w==48); CHECK(overlay_ok(a,b,r,n,W,H));
    memcpy(b,a,bytes); b[2*W+2]=1; b[2*W+82]=2; /* blocks 0 and 5: two clean blocks split */
    n=ts_diff_rects(a,b,W,H,r,TS_DELTA_MAX_RECTS); CHECK(n==2); CHECK(overlay_ok(a,b,r,n,W,H));
    memcpy(b,a,bytes); b[2*W+2]=1; b[14*W+2]=2; /* adjacent tile rows merge vertically */
    n=ts_diff_rects(a,b,W,H,r,TS_DELTA_MAX_RECTS); CHECK(n==1); CHECK(r[0].h==16); CHECK(overlay_ok(a,b,r,n,W,H));
    memcpy(b,a,bytes); for(int x=0;x<W;x++)b[x]^=1; /* one-band row, vertical height clipped 8 */
    n=ts_diff_rects(a,b,W,H,r,TS_DELTA_MAX_RECTS); CHECK(n==1); CHECK(r[0].h==8&&r[0].y==0); CHECK(overlay_ok(a,b,r,n,W,H));
    /* Capacity failure is explicit, never an out-of-bounds write. */
    memcpy(b,a,bytes); for(int x=0;x<W;x+=48)b[x]^=1;
    n=ts_diff_rects(a,b,W,H,r,TS_DELTA_MAX_RECTS); CHECK(n>1); CHECK(ts_diff_rects(a,b,W,H,r,1)==-1);
    CHECK(ts_diff_rects(NULL,b,W,H,r,TS_DELTA_MAX_RECTS)==-1); CHECK(ts_diff_rects(a,b,0,H,r,TS_DELTA_MAX_RECTS)==-1);
    /* Deterministic randomized property checks: apply new values rect-by-rect. */
    int worst_n=0; size_t worst_pix=0; int rounds=0;
    for(int t=0;t<300;t++){
        memcpy(b,a,bytes); memcpy(c,a,bytes);
        int changes=1+rnd()%240;
        for(int k=0;k<changes;k++){
            int x=rnd()%W,y=rnd()%H; int len=1+rnd()%24; if(x+len>W)len=W-x;
            uint16_t v=(uint16_t)rnd();
            for(int q=0;q<len;q++){b[(size_t)y*W+x+q]=v;c[(size_t)y*W+x+q]=v;}
        }
        n=ts_diff_rects(a,b,W,H,r,TS_DELTA_MAX_RECTS);
        if(n<0||!overlay_ok(a,b,r,n,W,H)){printf("FAIL randomized t=%d n=%d\n",t,n);failures++;break;}
        size_t pix=0;for(int i=0;i<n;i++)pix+=(size_t)r[i].w*r[i].h;
        if(n>worst_n)worst_n=n;if(pix>worst_pix)worst_pix=pix; rounds++;
        if(t%37==0) assert_rects_valid(r,n,W,H);
    }
    printf("random property checks: %d rounds, worst rects=%d worst pixels=%zu\n",rounds,worst_n,worst_pix);
    CHECK(rounds==300); CHECK(worst_n<=TS_DELTA_MAX_RECTS);

    /* Real renderer frames: first frame plus realistic refresh deltas. */
    CHECK(ts_render_init()==0);
    ts_config cfg; memset(&cfg,0,sizeof cfg); cfg.interval=2.0; cfg.brightness=80; cfg.show_memory=1; cfg.show_disk=1; cfg.delta=1;
    memset(c,0,sizeof *c); ts_snapshot s1,s2;
    ts_snapshot *s=&s1; memset(s,0,sizeof *s); strcpy(s->hostname,"H69K"); s->uptime_sec=3600;
    s->cpu.ncpu=4;s->cpu.shown=4;s->cpu.avg_usage=44.25;
    double u[4]={62,23,87,5}, f[4]={816,816,816,816}; for(int i=0;i<4;i++){s->cpu.usage[i]=u[i];s->cpu.freq_mhz[i]=f[i];}
    strcpy(s->net.iface,"br-lan");s->net.present=1;s->net.up=1;s->net.link_mbps=1000;s->net.rx_bps=123456;s->net.tx_bps=34567;
    const char *tids[6]={"hwmon0/temp1_input","hwmon1/temp1_input","hwmon3/temp1_input","hwmon4/temp1_input","thermal_zone0","thermal_zone1"};
    const char *tshort[6]={"CPU","GPU","WiFi 0","WiFi 1","CPU TZ","GPU TZ"}; double tv[6]={44.375,43.1,46.0,46.0,44.4,43.0};
    s->ntemps=6; for(int i=0;i<6;i++){ts_temp_metrics *t=&s->temps[i];t->valid=1;strcpy(t->id,tids[i]);strcpy(t->short_label,tshort[i]);strcpy(t->label,tshort[i]);t->temp_c=tv[i];} s->temp=s->temps[0];
    s->mem.total_kb=4026932;s->mem.available_kb=3765764;s->mem.used_kb=261168;s->mem.used_pct=6.49;
    s->disk.valid=1;strcpy(s->disk.mount,"/overlay");strcpy(s->disk.source,"/dev/loop0");strcpy(s->disk.fstype,"f2fs");s->disk.total_kb=734016;s->disk.available_kb=632384;s->disk.used_kb=101632;s->disk.used_pct=13.85;
    long long t1=1766100000; ts_render(a,s,&cfg,t1);
    printf("--- realistic 480x320 rendered frames: 4 cores, 6 temps, disk ---\n");
    s2=s1; ts_render(b,&s2,&cfg,t1); CHECK(test_frame("same frame",a,b)==0);
    s2=s1; ts_render(b,&s2,&cfg,t1+1); test_frame("clock tick only",a,b);
    s2=s1; double du[4]={63.2,21.9,86.1,6.4}, df[4]={1800,1500,2000,1200}; for(int i=0;i<4;i++){s2.cpu.usage[i]=du[i];s2.cpu.freq_mhz[i]=df[i];} s2.cpu.avg_usage=44.4;
    s2.net.rx_bps=1234567;s2.net.tx_bps=250123; double tv2[6]={46.1,43.2,47.0,47.0,46.0,43.1}; for(int i=0;i<6;i++)s2.temps[i].temp_c=tv2[i]; s2.temp=s2.temps[0];
    s2.mem.used_pct=7.03;s2.mem.used_kb=283168;s2.disk.used_kb=102100;s2.disk.available_kb=631916;s2.disk.used_pct=13.9;s2.uptime_sec=3602;
    ts_render(b,&s2,&cfg,t1+2); int n_steady=test_frame("steady 2s update",a,b);
    s2.uptime_sec=86400; ts_render(b,&s2,&cfg,t1+3600); test_frame("uptime+clock+rates change",a,b);
    s2=s1; s2.cpu.usage[0]=39.9; s2.cpu.usage[1]=79.9; ts_render(b,&s2,&cfg,t1+4); test_frame("load state color transitions",a,b);
    size_t steady_pix=0; for(int i=0;i<n_steady;i++) steady_pix+=(size_t)r[i].w*r[i].h; printf("steady reduction: raw pixels %.1f%% of full, rect count %d\n",100.0*(double)steady_pix/(W*H),n_steady);
    free(a);free(b);free(c);
    printf(failures?"DELTA TEST FAILED: %d\n":"DELTA TEST PASSED: all checks OK\n",failures);
    return failures?1:0;
}