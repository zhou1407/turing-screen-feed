/* Deterministic v4.1 network aggregation checks (Windows host test).
 * Includes the production collector so the private tracker and route parser
 * are exercised directly, with no live fixture or wall-clock race. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR1(p) _mkdir(p)
#else
#define MKDIR1(p) mkdir((p),0755)
#endif
#include "../openwrt/package/turing-screen/src/metrics.c"
#include "../openwrt/package/turing-screen/src/util.c"

static int fails=0, passes=0;
static void check(int ok,const char*l){ printf("%s %s\n",ok?"PASS":"FAIL",l); if(ok)passes++;else fails++; }
static void mkparents(const char *path) {
    char tmp[TS_PATHBUF]; snprintf(tmp,sizeof(tmp),"%s",path);
    for(char *p=tmp+3;*p;p++) if(*p=='/'||*p=='\\'){ char c=*p;*p=0; MKDIR1(tmp); *p=c; }
}
static void put(const char*root,const char*rel,long long value) {
    char path[TS_PATHBUF]; snprintf(path,sizeof(path),"%s/%s",root,rel); mkparents(path);
    FILE*f=fopen(path,"wb"); if(!f){perror(path);exit(3);} fprintf(f,"%lld\n",value); fclose(f);
}
static void rx(const char*root,const char*m,long long v){ char rel[160];snprintf(rel,sizeof(rel),"sys/class/net/%s/statistics/rx_bytes",m);put(root,rel,v); }
static void tx(const char*root,const char*m,long long v){ char rel[160];snprintf(rel,sizeof(rel),"sys/class/net/%s/statistics/tx_bytes",m);put(root,rel,v); }
static int close2(double a,double b){return fabs(a-b)<0.0001;}
static void state(const char*root,const char*name,long long r,long long t){put(root,"sys/class/net/br-lan/operstate",1); (void)name;(void)r;(void)t;}
int main(int argc,char**argv){
    if(argc!=2){fprintf(stderr,"usage: test_net_v41.exe EMPTY_WORK_ROOT\n");return 2;} const char*root=argv[1];
    char path[TS_PATHBUF]; snprintf(path,sizeof(path),"%s/sys/class/net/br-lan/operstate",root); mkparents(path);
    FILE*f=fopen(path,"wb"); if(!f){perror(path);return 3;} fputs("up\n",f); fclose(f);
    mkparents((snprintf(path,sizeof(path),"%s/sys/class/net/br-lan/speed",root),path)); f=fopen(path,"wb"); fputs("1000\n",f); fclose(f);
    put(root,"sys/class/net/br-lan/statistics/rx_bytes",100000); put(root,"sys/class/net/br-lan/statistics/tx_bytes",200000);
    const char*members[5]={"eth0","eth1","eth2","wlan0","wlan1"};
    long long r[5]={100000,200000,300000,400000,500000}, t[5]={200000,300000,400000,500000,600000};
    for(int i=0;i<5;i++){ rx(root,members[i],r[i]);tx(root,members[i],t[i]); char rel[160];snprintf(rel,sizeof(rel),"sys/class/net/br-lan/brif/%s",members[i]);put(root,rel,1); }
    char err[256];snprintf(err,sizeof(err),"%s/proc/net/route",root);mkparents(err);f=fopen(err,"wb"); if(!f){perror(err);return 3;}fputs("Iface\tDestination\tGateway\tFlags\tRefCnt\tUse\tMetric\tMask\tMTU\tWindow\tIRTT\n",f);fputs("eth0\t00000000\t0101A8CD\t0003\t0\t0\t20\t00000000\t0\t0\t0\n",f);fputs("wan\t00000000\t0101A8CD\t0003\t0\t0\t10\t00000000\t0\t0\t0\n",f);fputs("wan\t0001A8CD\t00000000\t0001\t0\t0\t0\t00FFFFFF\t0\t0\t0\n",f);fclose(f);
    char routedev[32]=""; int rr=default_route_iface(root,routedev,sizeof(routedev)); check(rr==0&&!strcmp(routedev,"wan"),"route: lowest-metric default device wins over eth0 metric 20 and subnet route");
    net_tracker_t tr; ts_net_metrics out; net_tracker_init(&tr,root,"br-lan"); check(tr.bridge==1,"br-lan has brif, detected as bridge");
    sample_net_tracker(&tr,root,&out,1.0); check(out.rx_bps==0&&out.tx_bps==0&&out.present==1,"first sample establishes baseline (zero rate)");
    check(out.aggregated==1&&out.member_count==5&&!strcmp(out.members,"eth0,eth1,eth2,wlan0,wlan1"),"five sorted members listed: eth0,eth1,eth2,wlan0,wlan1");
    check(out.link_mbps==1000&&out.up==1,"master reports link 1000 Mbps and up");
    long long dr[5]={6250000,800000,100000,1200000,3900000}, dt[5]={3125000,400000,50000,450000,950000};
    for(int i=0;i<5;i++){r[i]+=dr[i];t[i]+=dt[i];rx(root,members[i],r[i]);tx(root,members[i],t[i]);}
    rx(root,"br-lan",999999999);tx(root,"br-lan",888888888);
    sample_net_tracker(&tr,root,&out,2.0);
    check(close2(out.rx_bps,6125000.0)&&close2(out.tx_bps,2487500.0),"sum member deltas /2s = rx 6,125,000 and tx 2,487,500 B/s; huge master decoy ignored");
    check(close2(out.rx_bps+out.tx_bps,8612500.0),"aggregate equals sum of Ethernet + both WiFi member deltas");
    r[4]+=500000;rx(root,members[4],r[4]);sample_net_tracker(&tr,root,&out,1.0);check(close2(out.rx_bps,500000)&&out.tx_bps==0,"later WiFi-only increment appears solo: rx 500,000 B/s");
    rx(root,"wlan2",10);tx(root,"wlan2",20);put(root,"sys/class/net/br-lan/brif/wlan2",1);sample_net_tracker(&tr,root,&out,1.0);check(out.rx_bps==0&&out.tx_bps==0&&out.member_count==6,"adding wlan2 rebuilds baseline, no false throughput spike");
    rx(root,"wlan2",200010);tx(root,"wlan2",20);sample_net_tracker(&tr,root,&out,0.5);check(close2(out.rx_bps,400000)&&out.tx_bps==0&&out.member_count==6,"new member then counts: +200,000 B / 0.5 s = 400,000 B/s");
    snprintf(path,sizeof(path),"%s/sys/class/net/br-lan/brif/wlan2",root);remove(path);sample_net_tracker(&tr,root,&out,1.0);check(out.rx_bps==0&&out.member_count==5&&!strcmp(out.members,"eth0,eth1,eth2,wlan0,wlan1"),"removing wlan2 rebuilds baseline and restores five members");
    r[0]+=100000;rx(root,members[0],r[0]);sample_net_tracker(&tr,root,&out,0.25);check(close2(out.rx_bps,400000),"post-removal Ethernet increment: +100,000 B / 0.25 s = 400,000 B/s");
    t[0]+=25000;tx(root,members[0],t[0]);r[1]=0;rx(root,members[1],0);sample_net_tracker(&tr,root,&out,1.0);check(close2(out.rx_bps,0)&&close2(out.tx_bps,25000),"decreased counter is not counted as a huge wrap; other TX deltas still count");
    net_tracker_t nt; net_tracker_init(&nt,root,"eth0");check(nt.bridge==0,"eth0 is not a bridge");sample_net_tracker(&nt,root,&out,1.0);check(out.member_count==1&&out.aggregated==0&&!strcmp(out.members,"eth0"),"non-bridge reports own single interface only");
    rx(root,"eth0",r[0]+625000);tx(root,"eth0",t[0]+312500);sample_net_tracker(&nt,root,&out,0.25);check(close2(out.rx_bps,2500000)&&close2(out.tx_bps,1250000),"eth0 direct own counters: 2,500,000 rx / 1,250,000 tx B/s at dt 0.25");
    sample_net_tracker(&nt,root,&out,-1.0);check(out.rx_bps==0&&out.tx_bps==0,"invalid negative dt yields zero rate, no crash");
    printf("NET_V41_UNIT: %d PASS, %d FAIL\n",passes,fails); return fails?1:0;
}
