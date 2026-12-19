/* Host verification: exact load thresholds + pixel checks for each single colored usage bar. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "render.c"

static int failures;
static void ok(int cond, const char *what) { if (!cond) { failures++; printf("FAIL %s\n", what); } else printf("PASS %s\n", what); }
static ts_temp_metrics temp(const char *id, const char *shortl, const char *full, double c) {
    ts_temp_metrics t; memset(&t,0,sizeof t); t.valid=1; snprintf(t.id,sizeof t.id,"%s",id); snprintf(t.short_label,sizeof t.short_label,"%s",shortl); snprintf(t.label,sizeof t.label,"%s",full); t.temp_c=c; return t;
}
int main(int argc, char **argv) {
    const double vals[] = {0, 1, 39, 39.4, 39.9, 39.6, 40, 40.0, 50, 79, 79.4, 79.9, 79.6, 80, 80.0, 99, 99.9, 100};
    for (size_t i=0;i<sizeof(vals)/sizeof(vals[0]);i++) {
        uint16_t got=load_color(vals[i]); uint16_t want=vals[i]>=80?C_RED:(vals[i]>=40?C_AMBER:C_GREEN); char buf[96];
        snprintf(buf,sizeof buf,"exact usage %.1f -> %s (RGB565 %04x)",vals[i],want==C_RED?"red":want==C_AMBER?"amber":"green",want);
        ok(got==want,buf);
    }
    ok(load_color(39.6)==C_GREEN,"39.6 displays as 40% but exact value stays green");
    ok(load_color(79.6)==C_AMBER,"79.6 displays as 80% but exact value stays amber");
    ok(load_color(39.999)==C_GREEN && load_color(40.0)==C_AMBER,"lower threshold is inclusive at 40");
    ok(load_color(79.999)==C_AMBER && load_color(80.0)==C_RED,"upper threshold is inclusive at 80");
    ok(C_GREEN==RGB565(52,211,153) && C_AMBER==RGB565(251,191,36) && C_RED==RGB565(248,113,113),"palette: green 34d399 / amber fbbf24 / red f87171");

    if (ts_render_init()!=0) { printf("FAIL render init\n"); return 1; }
    static uint16_t fb[TS_SCREEN_W*TS_SCREEN_H];
    ts_snapshot s; memset(&s,0,sizeof s); snprintf(s.hostname,sizeof s.hostname,"boundary-test"); s.uptime_sec=3*86400+1234;
    s.cpu.ncpu=s.cpu.shown=8;
    const double use[8]={0,39,40,79,80,99,100,50};
    const double mhz[8]={1800,1500,2000,1200,1600,1400,2100,1100};
    double sum=0; for(int i=0;i<8;i++){s.cpu.usage[i]=use[i];s.cpu.freq_mhz[i]=mhz[i];sum+=use[i];} s.cpu.avg_usage=sum/8.0;
    s.ntemps=2; s.temps[0]=temp("hwmon0/temp1_input","CPU PKG","coretemp: Package id 0",45.0); s.temps[1]=temp("hwmon2/temp1_input","tmp102","tmp102: board",38.0); s.temp=s.temps[0];
    snprintf(s.net.iface,sizeof s.net.iface,"wan"); s.net.present=1; s.net.up=1; s.net.link_mbps=100; s.net.rx_bps=1250000.0; s.net.tx_bps=250000.0;
    s.mem.total_kb=251936; s.mem.available_kb=180000; s.mem.used_kb=71936; s.mem.used_pct=100.0*71936/251936;
    s.disk.valid=1; snprintf(s.disk.mount,sizeof s.disk.mount,"/overlay"); snprintf(s.disk.source,sizeof s.disk.source,"/dev/loop0"); snprintf(s.disk.fstype,sizeof s.disk.fstype,"f2fs"); s.disk.total_kb=734016; s.disk.available_kb=632384; s.disk.used_kb=101632; s.disk.used_pct=100.0*101632/(101632+632384);
    ts_config cfg; memset(&cfg,0,sizeof cfg); cfg.show_memory=1; cfg.show_disk=1;
    ts_render(fb,&s,&cfg,1780000000LL);

    cpu_layout_t L=cpu_layout_for(8); int x=6,w=TS_SCREEN_W-12,gap=8,cellw=(w-20-gap*(L.cols-1))/L.cols; int top=CPU_Y+CPU_HEAD_H;
    ok(L.cols==4 && L.rows==2 && L.style==3 && cellw==106,"8-core layout: 4 columns x 2 rows, cell width 106px");
    ok(cpu_panel_height(8)==CPU_HEAD_H+80+2,"8-core CPU panel height leaves room for both rows");
    for(int i=0;i<8;i++){
        int col=i%L.cols,row=i/L.cols; int cx=x+10+col*(cellw+gap), cy=top+row*L.row_h; uint16_t color=load_color(use[i]);
        int uy=cy+29; int ufill=iround((double)cellw*use[i]/100.0); int probe_x=cx+(ufill>0?ufill/2:cellw/2);
        char msg[200]; snprintf(msg,sizeof msg,"core %d use %.0f: the single bar is %s and fills %d/%d px from left",i,use[i],color==C_RED?"red":color==C_AMBER?"amber":"green",ufill,cellw);
        ok(fb[(uy+2)*TS_SCREEN_W+probe_x]==(ufill>0?color:C_TRACK),msg);
        int colored_below=0; for(int yy=uy+5; yy<uy+11; yy++) for(int xx=cx;xx<cx+cellw;xx++){uint16_t p=fb[yy*TS_SCREEN_W+xx];if(p==C_GREEN||p==C_AMBER||p==C_RED)colored_below++;}
        snprintf(msg,sizeof msg,"core %d: zero colored pixels below the single usage bar (no lower rail)",i); ok(colored_below==0,msg);
    }
    if(argc>1){ int wr=ts_write_png(argv[1],fb,TS_SCREEN_W,TS_SCREEN_H); ok(wr==0,"boundary preview PNG written"); printf("PNG %s\n",argv[1]); }
    printf("RESULT: %s (%d failures)\n",failures?"FAILED":"ALL THRESHOLD AND RENDER CHECKS PASSED",failures);
    return failures?1:0;
}
