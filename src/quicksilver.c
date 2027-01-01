// Quicksilver unter PengVIn: laedt das unveraenderte Windows-Plugin in PengVIns nahen Speicher und reicht Windows und VISE nach.
#define _GNU_SOURCE
#define ALS_MOD 1
#include <stdlib.h>
#include <stdio.h>
// alte Namen, damit die Mod auch mit glibc vor 2.38 laedt
extern long strtol_alt(const char*,char**,int)__asm__("strtol");extern int sscanf_alt(const char*,const char*,...)__asm__("sscanf");
#define strtol strtol_alt
#define sscanf sscanf_alt
#include "pengvin_mod.h"
#include "lader.c"
#include <dlfcn.h>
#include <errno.h>
#include <dirent.h>
#include <linux/perf_event.h>
#include <linux/hw_breakpoint.h>
#include <sys/uio.h>
#include "vise.h"
#define ASI "quicksilver.asi"
#define ASIGROSS 551424
static const pengvin_host_api_t*H; static char mdir[512],mid[64]; static volatile int stand; // 0 wartet, 1 laeuft, -1 aus
static void say(const char*f,...){static int n;if(n>4000)return;n++;char b[2048];va_list a;va_start(a,f);int k=vsnprintf(b,sizeof b,f,a);va_end(a);if(k>2047)k=2047;while(k&&b[k-1]=='\n')k--;if(k>0)H->log(H->ctx,2,(pengvin_utf8_t){(void*)b,k});}
static double jetztS(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
#define B8(r) (*(volatile u8*)(base+(r)))
#define B32(r) (*(volatile u32*)(base+(r)))
#define BF(r) (*(volatile float*)(base+(r)))
#define B64(r) (*(volatile u64*)(base+(r)))
// ---- Thread-Speicher des Plugins
static pthread_key_t tlsweg;static int tlswegda;static void tlsfrei(void*p){u64*a=p;meinTls=0;free((void*)a[0]);free(a);}
__attribute__((constructor)) static void tlsstart(void){Dl_info d;if(dladdr((void*)tlsfrei,&d)&&dlopen(d.dli_fname,RTLD_NOW|RTLD_NODELETE))tlswegda=!pthread_key_create(&tlsweg,tlsfrei);}
__attribute__((used,visibility("hidden"))) W u64*tls_holen(void){if(!meinTls){u8*d=calloc(1,tlslen+tlszero+64);u64*a=calloc(64,8);if(!d||!a)abort();memcpy(d,tlsraw,tlslen);a[0]=(u64)d;meinTls=a;if(tlswegda)pthread_setspecific(tlsweg,a);}return meinTls;}
#define TLSSTUB(name,vor) __asm__(".text\n.hidden " #name "\n.globl " #name "\n" #name ":\npushfq\npush %rax\npush %rcx\npush %rdx\npush %r8\npush %r9\npush %r10\npush %r11\npush %rbp\nmov %rsp,%rbp\nsub $144,%rsp\nand $-16,%rsp\n" \
 "movups %xmm0,32(%rsp)\nmovups %xmm1,48(%rsp)\nmovups %xmm2,64(%rsp)\nmovups %xmm3,80(%rsp)\nmovups %xmm4,96(%rsp)\nmovups %xmm5,112(%rsp)\ncall tls_holen\n" \
 "movups 32(%rsp),%xmm0\nmovups 48(%rsp),%xmm1\nmovups 64(%rsp),%xmm2\nmovups 80(%rsp),%xmm3\nmovups 96(%rsp),%xmm4\nmovups 112(%rsp),%xmm5\n" \
 "mov %rbp,%rsp\n" vor "pop %rbp\npop %r11\npop %r10\npop %r9\npop %r8\npop %rdx\npop %rcx\npop %rax\npopfq\nret\n");extern char name[];
TLSSTUB(tls_rax,"mov %rax,56(%rsp)\n") TLSSTUB(tls_rcx,"mov %rax,48(%rsp)\n") TLSSTUB(tls_rdx,"mov %rax,40(%rsp)\n")
// ---- Windows-Funktionen, die PengVIn selbst hat
static W void*(*pvLoad)(const u16*,void*,u32);static W void*(*pvProc)(void*,const char*);static void*pvKern;
static void* spielimport(const char*n){u8*b=(u8*)GAME,*pe=b+rd32(b+60);u8*d=b+rd32(pe+24+112+8);for(;rd32(d+12);d+=20){u32 i=rd32(d)?rd32(d):rd32(d+16);u64*in=(u64*)(b+i),*out=(u64*)(b+rd32(d+16));for(;*in;in++,out++)if(!(*in>>63)&&!strcmp((char*)b+*in+2,n))return (void*)*out;}return 0;}
static const char*vonPv[]={"RtlUnwindEx","RtlVirtualUnwind","RtlLookupFunctionEntry","RtlCaptureContext","RtlPcToFileHeader","RaiseException","GetCurrentThreadId","GetCurrentProcess","GetCurrentProcessId","TlsAlloc","TlsFree","QueryPerformanceCounter","QueryPerformanceFrequency","GetTickCount64",0};
#define XPAD ((void*)0x3333)
#define HALTER ((void*)0x7b000001ull)
static W u32 padM(u32 n,u8*o);
static W int closeM(void*h){u64 v=(u64)h;if(v>=FH&&v<FH+0x10000)return Close_(h);return 1;}
static W void* loadM(const u16*n){char a[300];w2a(n,a,300);if(strcasestr(a,"xinput1_4"))return XPAD;say("LoadLibrary %s: nein",a);lasterr=126;return 0;}
static W void* loadExM(const u16*n,void*f,u32 g){return loadM(n);}
static W void* modM(const u16*n){char a[300];if(!n)return (void*)GAME;w2a(n,a,300);return strcasestr(a,"xinput1_4")?XPAD:0;}
static W void* procM(void*m,const char*n){if(m==XPAD)return (u64)n>65535&&!strcmp(n,"XInputGetState")?padM:0;return lookup(n);}
static W int keinFang(void){return 0;}
// ---- Spielstellen schreiben: immer mit angehaltenen Spielthreads ueber PengVIn, viele auf einmal
typedef struct{u64 at;u8 neu[24],alt[24];u32 n;}stelle;static stelle*st_;static int stn,stk,stsammeln;static u32 stgut,stschlecht;
#define STMAX 9000
static int schreibe_reihe(stelle*s,int n){if(n<1)return 0;static pengvin_code_patch_t p[1024];int schlecht=0;
 for(int a=0;a<n;a+=1024){int k=n-a>1024?1024:n-a;for(int i=0;i<k;i++)p[i]=(pengvin_code_patch_t){sizeof*p,s[a+i].n,s[a+i].at,s[a+i].alt,s[a+i].neu,0};u32 r=H->code.patch_paused(H->code.ctx,p,k,200);if(!r){stgut+=k;continue;}
  // ein ganzer Block ging nicht: einzeln, damit nur die betroffene Stelle ausfaellt
  if(k==1){stschlecht++;schlecht++;say("Spielstelle +%lx nicht geschrieben (%u)",s[a].at-GAME,r);continue;}
  int h=k/2;if(k>8){schlecht+=schreibe_reihe(s+a,h);schlecht+=schreibe_reihe(s+a+h,k-h);}else for(int i=0;i<k;i++)schlecht+=schreibe_reihe(s+a+i,1);}return schlecht;}
static int schreiben(u8*at,const u8*neu,u32 n){if(!n||n>24)return 0;stelle s={(u64)at};memcpy(s.neu,neu,n);memcpy(s.alt,at,n);s.n=n;if(stsammeln){if(stn<STMAX){st_[stn++]=s;return 1;}return 0;}return !schreibe_reihe(&s,1);}
static void spuelen(void){int n=stn;stn=0;stsammeln=0;if(n){double a=jetztS();int f=schreibe_reihe(st_,n);say("%d Spielstellen in einem Zug geschrieben, %d nicht, %.0f ms",n-f,f,(jetztS()-a)*1000);}}
static int imSpiel(u64 a){return a>=GAME&&a<GAME+0x20000000;}
static W void* weiche(u8*d,const u8*s,u64 n){if(!imSpiel((u64)d))return memcpy(d,s,n);if(!schreiben(d,s,n))say("Spielstelle +%lx (%lu Byte) abgelehnt",(u64)d-GAME,n);return d;}
// Stand-ins fuer die Helfer des Plugins: anhalten, einbauen, ausbauen, naher Speicher
static W int anhaltenM(u8*liste,u64 von,u64 bis){stsammeln=1;*(void**)liste=HALTER;*(u32*)(liste+0x1000)=1;return 1;}
static W u32 weiterM(void*h){if(h==HALTER)spuelen();return 0;}
// An dieser Stelle (Masse der Spielfigur bei Zusammenstoessen) haengt sich auch VIronMan ein, und jedes der beiden Plugins laesst sie aus, wenn das andere schon da ist.
// Deshalb kommt sie erst spaeter dran: unberuehrt wird normal eingehaengt, sonst kommt unser Zusatz hinter den des anderen, vor dessen Ruecksprung ins Spiel.
#define GEMEIN (GAME+0x44470e0)
static u8 gneu[16],galt[16];static u64*grec;static int gstand; // 0 nichts, 1 wartet, 2 normal, 3 verkettet, -1 ausgelassen
static void gemein(void){if(gstand!=1)return;u8*z=(u8*)GEMEIN;if(!memcmp(z,galt,16)){gstand=schreiben(z,gneu,16)?2:-1;say("Gemeinsame Stelle: %s",gstand==2?"normal eingehaengt":"nicht geschrieben");return;}gstand=-1;
 if(*z==0xe9){u8*a=z+5+*(int*)(z+1),*u=z+5+*(int*)(gneu+1);if(H->memory.is_readable&&H->memory.is_readable((u64)a,512)&&!memcmp(a,galt,16))for(int i=16;i<500;i++){if(a[i]!=0xe9||(u64)(a+i+5+*(int*)(a+i+1))!=GEMEIN+16)continue;int64_t d=(int64_t)(u+16)-(int64_t)(a+i+5);if(d!=(int)d||((u64)(a+i+1)&63)>60)break;int v=d;if(H->memory.write&&H->memory.write((u64)(a+i+1),(u8*)&v,4)&&*(int*)(a+i+1)==v){gstand=3;say("Gemeinsame Stelle: mit der anderen Mod verkettet");return;}break;}}
 say("Gemeinsame Stelle: von einer anderen Mod belegt, ausgelassen");}
static W int einbauen(u64*r,u8*ziel,int n,const u8*neu){if(n<1||n>16)return 0;memcpy(r+1,ziel,n);r[0]=(u64)ziel;*(int*)(r+3)=n;if((u64)ziel==GEMEIN&&n==16&&*neu==0xe9){memcpy(gneu,neu,16);memcpy(galt,ziel,16);grec=r;gstand=1;((u8*)r)[0x1c]=1;return 1;}if(!schreiben(ziel,neu,n))return 0;((u8*)r)[0x1c]=1;return 1;}
static W void ausbauen(u64*r){if(!((u8*)r)[0x1c])return;if(r==grec&&gstand!=2){((u8*)r)[0x1c]=0;return;}schreiben((u8*)r[0],(u8*)(r+1),*(int*)(r+3));((u8*)r)[0x1c]=0;}
static W void* nahM(u64 um,u64 n){void*p=(void*)H->code.near_alloc(H->code.ctx,n,0x40);if(!p)say("kein naher Speicher (%lu)",n);return p;}
static W int tabelleM(void*f,u32 n,u64 b){int r=H->code.add_function_table(H->code.ctx,f,n,b);if(!r)say("Rueckwegtabelle abgelehnt (%u)",n);return r;}
static W int vprotM(void*a,u64 n,u32 p,u32*o){if(o)*o=0x20;return 1;}
// ---- Speicherwaechter: Das Plugin laesst sich melden, sobald das Spiel die Bildzeit der Spielfigur schreibt, und passt sie sofort an.
// Unter Windows Debug-Register je Thread, hier dieselben Register ueber den Linux-Kern.
#define WMARKE 0x5153564955ull
static volatile u64 wziel,wneu;static int*wfd,wfdn;static struct sigaction wvor;static volatile u32 wtreffer,wpasst;static pthread_t wfaden;static int wan,wfehler;static pthread_mutex_t wm=PTHREAD_MUTEX_INITIALIZER;static pthread_cond_t wc=PTHREAD_COND_INITIALIZER;
extern __attribute__((visibility("hidden"))) char etext;
static void wsignal(int s,siginfo_t*i,void*v){u64 q;memcpy(&q,(u8*)i+24,8);if(i&&i->si_code==6&&q==WMARKE){int e=errno;u64 z=wziel,ip=((ucontext_t*)v)->uc_mcontext.gregs[REG_RIP];u64 g=base?B64(0x8cc68):0;
  if(z&&g&&(u64)i->si_addr==z&&ip-(u64)base>=imgsize){wtreffer++;float a=*(volatile float*)z,soll=*(volatile float*)(g+0x830);if(a>0&&soll>0){float n=BF(0x84eb4)*a;if(__builtin_fabsf(n-soll)<=soll*0.05f){struct iovec l={&n,4},r={(void*)z,4};process_vm_writev(getpid(),&l,1,&r,1,0);wpasst++;}}}errno=e;return;}
 if(wvor.sa_flags&SA_SIGINFO&&wvor.sa_sigaction){wvor.sa_sigaction(s,i,v);return;}if(wvor.sa_handler!=SIG_DFL&&wvor.sa_handler!=SIG_IGN){wvor.sa_handler(s);return;}if(wvor.sa_handler==SIG_DFL){struct sigaction d={0};sigaction(s,&d,0);raise(s);}}
static void waus(void){for(int i=0;i<wfdn;i++)close(wfd[i]);wfdn=0;}
static void* wlauf(void*x){sigset_t m;sigfillset(&m);pthread_sigmask(SIG_BLOCK,&m,0);u64 da=0;int*tid=malloc(4096*sizeof*tid);for(;;){pthread_mutex_lock(&wm);while(wneu==da)pthread_cond_wait(&wc,&wm);u64 z=wneu;pthread_mutex_unlock(&wm);waus();da=z;if(!z)continue;
  struct perf_event_attr p;memset(&p,0,sizeof p);p.type=PERF_TYPE_BREAKPOINT;p.size=sizeof p;p.bp_type=HW_BREAKPOINT_W;p.bp_addr=z;p.bp_len=4;p.sample_period=1;p.exclude_kernel=1;p.exclude_hv=1;p.sigtrap=1;p.remove_on_exec=1;p.sig_data=WMARKE;p.inherit=1;p.inherit_thread=1;double a=jetztS();int n=0,f=0,err=0,ich=gettid();DIR*d=opendir("/proc/self/task");struct dirent*e;while(d&&(e=readdir(d))&&n<4096){int t=strtol(e->d_name,0,10);if(t>0&&t!=ich)tid[n++]=t;}if(d)closedir(d);
  for(int i=0;i<n&&wneu==z;i++){int h=syscall(SYS_perf_event_open,&p,tid[i],-1,-1,8);if(h<0){if(errno!=ESRCH){f++;err=errno;}}else wfd[wfdn++]=h;}
  static int m1;if(m1++<5||f)say("Zeitwaechter an %d Threads, %d nicht (%s), %.0f ms",wfdn,f,f?strerror(err):"-",(jetztS()-a)*1000);wfehler=wfdn==0;}return 0;}
static W void waechter(u64 z){B64(0x8a030)=z;if(!wan){if(!z)return;wfd=malloc(4096*sizeof*wfd);struct sigaction a;if(sigaction(SIGTRAP,0,&wvor))return;memset(&a,0,sizeof a);a.sa_sigaction=wsignal;a.sa_mask=wvor.sa_mask;a.sa_flags=SA_SIGINFO|SA_ONSTACK|SA_NODEFER|SA_RESTART;sigaction(SIGTRAP,&a,0);pthread_attr_t at;pthread_attr_init(&at);pthread_attr_setdetachstate(&at,PTHREAD_CREATE_DETACHED);if(pthread_create(&wfaden,&at,wlauf,0))return;wan=1;}
 wziel=z;pthread_mutex_lock(&wm);wneu=z;pthread_cond_signal(&wc);pthread_mutex_unlock(&wm);}
// ---- Module und Threads
static W void* schnapp(u32 art,u32 pid){return art==8?HALTER:(void*)-1;}
static W int modErst(void*h,u8*e){static const char n[]="larp-image";*(u64*)(e+0x18)=GAME;*(u32*)(e+0x20)=rd32((u8*)GAME+rd32((u8*)GAME+60)+24+56);*(u64*)(e+0x28)=GAME;for(u32 i=0;i<sizeof n;i++)((u16*)(e+0x30))[i]=n[i];return 1;}
static W void* threadM(void*s,u64 st,void*fn,void*arg,u32 fl,u32*id){u64 r=(u64)fn-(u64)base;if(r!=0x7290&&r!=0x11890)say("unerwarteter Thread +%lx nicht gestartet",r);return HALTER;} // Anzeige und Tastatur macht PengVIn
// ---- Tasten: jede Aktion der Mod hat eine eigene unbenutzte Tastennummer, dahinter steckt PengVIns Belegung
enum{A_AN,A_PLUS,A_MINUS,A_RESET,A_KRAFT,A_WLANGS,A_WSCHNELL,A_N};
static struct{const char*id,*en,*de;u8 vk;u32 pad;u32 feld;pengvin_action_id_t a;}ak[A_N]={
 {"slowmo","Slow motion on / off","Zeitlupe an / aus",'B',1<<2|1<<8,0x84028},{"faster","Faster (you)","Schneller (du)",0x63,1<<9,0x8402c},{"slower","Slower (you)","Langsamer (du)",0x61,1<<8,0x84030},{"normal","Normal speed (you)","Normales Tempo (du)",0x60,1<<7,0x84034},
 {"abilities","Abilities on / off","Effekte an / aus",0x65,1<<13,0x84038},{"world_slower","World slower","Welt langsamer",0x67,1<<1|1<<8,0x8403c},{"world_faster","World faster","Welt schneller",0x69,1<<1|1<<9,0x84040}};
#define VK0 0x88
#ifdef TESTLAUF
static int tl_taste(int vk);
#else
#define tl_taste(v) 0
#endif
static int akda(int i){if(tl_taste(i+1))return 1;return ak[i].a&&H->actions_ext.is_down&&H->actions_ext.is_down(H->actions_ext.ctx,ak[i].a);}
static int akvoll(int i){int n=akda(i);if(!n)return 0;int an=B8(0x84ee8);if(i==A_KRAFT)return an; // sonst schaltet jeder Druck auf R3 unbemerkt die Kraefte aus
 if(i==A_PLUS||i==A_MINUS||i==A_RESET)return an&&!akda(A_AN)&&!akda(A_WLANGS)&&!akda(A_WSCHNELL);return 1;}
static W int keyM(int vk){vk&=255;if(vk>=VK0&&vk<VK0+A_N)return akvoll(vk-VK0)?0x8000:0;if(vk>=0x10&&vk<=0x12){int l=0xa0+2*(vk-0x10);return H->input.is_key_down(l)||H->input.is_key_down(l+1)?0x8000:0;}return vk>6&&H->input.is_key_down(vk)?0x8000:0;}
static short xs(float f){f=f>1?1:f<-1?-1:f;return f*32767;}
static W u32 padM(u32 n,u8*o){pengvin_pad_t p={0};if(n>3||!o||!H->input.pad_state||!H->input.pad_state(n,&p))return 1167;static const u16 x[14]={0x10,0x20,0x1000,0x2000,0x4000,0x8000,1,2,4,8,0x100,0x200,0x40,0x80};u16 b=0;for(int i=0;i<14;i++)if(p.buttons>>i&1)b|=x[i];
 static volatile u32 nr;u8 g[12];memcpy(g,&b,2);float l=p.left_trigger,r=p.right_trigger;g[2]=(l<0?0:l>1?1:l)*255;g[3]=(r<0?0:r>1?1:r)*255;short s[4]={xs(p.left_x),xs(p.left_y),xs(p.right_x),xs(p.right_y)};memcpy(g+4,s,8);u32 k=__atomic_add_fetch(&nr,1,5);memcpy(o,&k,4);memcpy(o+4,g,12);return 0;}
static W int vkscan(char c){return c>='a'&&c<='z'?c-32:(c>='A'&&c<='Z')||(c>='0'&&c<='9')?c:-1;}
static W void exitM(u32 c){say("ExitProcess %u, Thread angehalten",c);for(;;)pause();}
static struct{const char*n;void*f;}eigen[]={{"CloseHandle",closeM},{"LoadLibraryW",loadM},{"LoadLibraryExW",loadExM},{"GetModuleHandleW",modM},{"GetProcAddress",procM},{"VirtualProtect",vprotM},{"GetAsyncKeyState",keyM},{"VkKeyScanA",vkscan},{"ExitProcess",exitM},{"TerminateProcess",exitM},{"ResumeThread",weiterM},{"CreateThread",threadM},{"CreateToolhelp32Snapshot",schnapp},{"Module32FirstW",modErst},{"Module32NextW",keinFang},{"RtlAddFunctionTable",tabelleM},{"AddVectoredExceptionHandler",one},{"RemoveVectoredExceptionHandler",one},{"MapVirtualKeyA",zero},{"GetKeyNameTextA",zero}};
#include "seh.h"
static void* pvhol(const char*n){void*p=spielimport(n);return p?p:pvProc(pvKern,n);}
static void* import(const char*n){for(u32 i=0;i<sizeof eigen/sizeof*eigen;i++)if(!strcmp(eigen[i].n,n))return eigen[i].f;for(int i=0;vonPv[i];i++)if(!strcmp(vonPv[i],n)){void*p=pvhol(n);if(!p)say("PengVIn hat %s nicht",n);if(p&&!strcmp(n,"RtlUnwindEx")){seh_pvunwind=p;return seh_unwindex;}if(p)return p;}return lookup(n);}
// ---- VISE
static const vise_host_api_v1*V;static void(*vlog0)(void*,int,sv);static int(*vcap0)(void*,sv,int*);static int(*vnat0)(void*,u64,void*);static int(*vifc0)(void*,u32,u32,void*);static int(*vname0)(void*,sv,u64*);
typedef struct{u32 size;u16 maj,min;void*ctx;void*f[9];}host;
static W void mlog(void*c,int lv,sv*m){vlog0(V->ctx,lv,*m);}
static W void(*tick)(void*,double);static void*tuser;
static W int mreg(void*c,void*fn,void*u,u64*h){tuser=u;tick=fn;*h=1;return 0;} static W int mgut(void*c,u64 h){return 0;} static W int mno(void){return 3;}
static W int mcap(void*c,sv*n,int*o){return vcap0(V->ctx,*n,o);}
static W int mnat(void*c,u64 h,void*x){return vnat0(V->ctx,h,x);} static W int mifc(void*c,u32 t,u32 m,void*x){return vifc0(V->ctx,t,m,x);} static W int mname(void*c,sv*n,u64*h){return vname0(V->ctx,*n,h);}
static host mh={0x58,1,10,(void*)7,{mlog,mreg,mgut,mcap,mno,mno,mnat,mifc,mname}};
#define TSTIL 1
#include "tasten.h"
#include "polizei.h"
// ---- Einstellungen: PengVIns Menue ist die einzige Quelle, die Werte gehen direkt in das Plugin
enum{E_HUD,E_HILFE,E_MASSE,E_SPUR,E_STOSS,E_AUTOS,E_LEUTE,E_WASSER,E_N};
static struct{const char*id,*en,*de,*ben,*bde;u32 feld;pengvin_config_id_t c;}es[E_N]={
 {"show_hud","Show the speed display","Tempo-Anzeige zeigen","World speed, your speed and abilities at the bottom of the screen.","Tempo der Welt, dein Tempo und die Effekte unten im Bild.",0x84020},
 {"show_keys","Show the keys","Tasten zeigen","Lists the keys and buttons for a few seconds when slow motion starts.","Zeigt die Tasten kurz an, wenn die Zeitlupe startet.",0},
 {"extreme_mass","Extreme mass","Extreme Masse","You are much heavier while slow motion is on.","In der Zeitlupe bist du viel schwerer.",0x8401a},
 {"electric_trail","Electric trail","Blitzspur","Sky-blue sparks on hands and feet.","Hellblaue Funken am Spieler.",0x8401b},
 {"knockback","Knock things away","Umrennen","People, cars and objects you run into take your speed.","Leute, Autos und Dinge, in die du rennst, fliegen mit deinem Tempo weg.",0x84022},
 {"punch_cars","Punches throw cars","Autos wegschlagen","","",0x84025},{"punch_people","Punches throw people","Leute wegschlagen","","",0x84024},
 {"water_walk","Run on water","Auf Wasser laufen","","",0x84021}};
static pengvin_config_id_t mcfg;static int mda;
static int ewert(int i){return es[i].c&&H->config.get_bool?H->config.get_bool(H->config.ctx,es[i].c):1;}
static void emelden(void){int d=tdeutsch();for(int i=0;i<A_N;i++)if(H->actions.register_action){pengvin_action_desc_t x={sizeof x};x.id=TU(ak[i].id);x.label=TU(d?ak[i].de:ak[i].en);x.description=TU("");x.default_key.vk=ak[i].vk;x.default_pad.buttons=ak[i].pad;ak[i].a=H->actions.register_action(H->actions.ctx,&x);if(!ak[i].a)say("Taste %s nicht angenommen",ak[i].id);}
 if(H->config.register_bool)for(int i=0;i<E_N;i++)es[i].c=H->config.register_bool(H->config.ctx,TU(es[i].id),TU(d?es[i].de:es[i].en),TU(d?es[i].bde:es[i].ben),true,0,0);
 if(H->config.register_int){mcfg=H->config.register_int(H->config.ctx,TU("mass"),TU(d?"Masse, Faktor":"Mass multiplier"),TU(d?"Standard 1000. Gilt nur mit Extremer Masse.":"Default 1000. Only with Extreme mass."),1000,1,20000,100,0,0);mda=1;}}
static void eschreiben(void){for(int i=0;i<A_N;i++)B32(ak[i].feld)=ak[i].a?VK0+i:0;for(int i=0;i<E_N;i++)if(es[i].feld)B8(es[i].feld)=ewert(i);if(mda){long m=H->config.get_int(H->config.ctx,mcfg);B32(0x8401c)=m<1?1:m>20000?20000:m;}
 // Die Controller-Knoepfe laufen ueber PengVIns Belegung, die festen Masken des Plugins bleiben leer
 for(u32 f=0x84044;f<=0x8405c;f+=4)if(f!=0x84048&&f!=0x8404c)*(volatile u16*)(base+f)=0;*(volatile u16*)(base+0x84048)=0;*(volatile u16*)(base+0x8404c)=0;}
static int laden(void){
 pvLoad=spielimport("LoadLibraryExW");pvProc=spielimport("GetProcAddress");if(!pvLoad||!pvProc){say("Spiel ohne LoadLibraryExW/GetProcAddress");return 0;}
 static const u16 k32[]={'k','e','r','n','e','l','3','2','.','d','l','l',0};pvKern=pvLoad(k32,0,0);st_=malloc(STMAX*sizeof*st_);
 char p[700];snprintf(p,700,"%s/" ASI,mdir);snprintf(plug,512,"Z:%s/plugins/" ASI,mdir);snprintf(EXE_,600,"Z:%s/gta6.exe",mdir);for(char*q=plug;*q;q++)if(*q=='/')*q='\\';for(char*q=EXE_;*q;q++)if(*q=='/')*q='\\';
 int f=open(p,O_RDONLY|O_CLOEXEC);struct stat st;if(f<0||fstat(f,&st)||st.st_size!=ASIGROSS){say(ASI " fehlt oder ist eine andere Fassung");return 0;}raw=mmap(0,st.st_size,PROT_READ,MAP_PRIVATE,f,0);close(f);if(raw==MAP_FAILED)return 0;
 u8*pe=raw+rd32(raw+60);int ns=*(u16*)(pe+6);u8*op=pe+24;imgsize=(rd32(op+56)+4095)&~4095u;base=(u8*)H->code.near_alloc(H->code.ctx,imgsize+4096,0x40);if(!base){say("kein naher Speicher");return 0;}
 memcpy(base,raw,rd32(op+60));u8*s=op+*(u16*)(pe+20);for(int i=0;i<ns;i++,s+=40)memcpy(base+rd32(s+12),raw+rd32(s+20),rd32(s+16)<rd32(s+8)?rd32(s+16):rd32(s+8));
 u8*dd=op+112;u64 alt=rq((u64)op+24);int64_t um=(int64_t)((u64)base-alt);
 for(u8*r=base+rd32(dd+40),*e=r+rd32(dd+44);r<e&&rd32(r+4);r+=rd32(r+4))for(u32 i=8;i<rd32(r+4);i+=2){u16 w=*(u16*)(r+i);if(w>>12==10)*(u64*)(base+rd32(r)+(w&4095))+=um;else if(w>>12){say("unbekannte Verschiebung %d",w>>12);return 0;}}
 pdrva=rd32(dd+24);pdn=rd32(dd+28)/12;stub=mmap(0,65536,7,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
 for(u8*d=base+rd32(dd+8);rd32(d+12);d+=20){u64*in=(u64*)(base+(rd32(d)?rd32(d):rd32(d+16))),*out=(u64*)(base+rd32(d+16));for(;*in;in++,out++){const char*n=(char*)base+(*in&0x7fffffff)+2;void*q=import(n);*out=(u64)(q?q:mkstub(n));}}
 u64*tl=(u64*)(base+rd32(dd+72));if(rd32(dd+72)){tlsraw=(u8*)tl[0];tlslen=tl[1]-tl[0];tlsidx=(u32*)tl[2];tlszero=(u32)tl[4];*tlsidx=0;}
 u8*spr=base+imgsize;void*z[3]={tls_rax,tls_rcx,tls_rdx};for(int i=0;i<3;i++){u8*t=spr+16*i;t[0]=0xff;t[1]=0x25;memset(t+2,0,4);memcpy(t+6,&z[i],8);}
 int nt=0;for(u8*c=base+0x1000,*e=c+0x3d0c0-9;c<e;c++)if(c[0]==0x65&&(c[1]==0x48||c[1]==0x4c)&&c[2]==0x8b&&(c[3]&0xc7)==4&&c[4]==0x25&&rd32(c+5)==0x58){int g=(c[3]>>3&7)|(c[1]&4?8:0);if(g>2){say("Thread-Zugriff ueber Register %d unbekannt",g);return 0;}int d=(int)(spr+16*g-(c+5));c[0]=0xe8;memcpy(c+1,&d,4);static const u8 nop[4]={0x0f,0x1f,0x40,0};memcpy(c+5,nop,4);nt++;}
 if(nt!=4){say("Thread-Zugriffe: %d statt 4",nt);return 0;}
 // Helfer des Plugins, die in den Spielcode schreiben oder Threads anhalten, durch PengVIns Wege ersetzen
 static const struct{u32 r;void*f;}hf[]={{0x17400,einbauen},{0x1a160,ausbauen},{0x5460,anhaltenM},{0x3ea0,nahM},{0x43f0,waechter}};for(u32 i=0;i<sizeof hf/sizeof*hf;i++){u8*w=base+hf[i].r;w[0]=0x48;w[1]=0xb8;memcpy(w+2,&hf[i].f,8);w[10]=0xff;w[11]=0xe0;}
 u8*ws=spr+0x100;ws[0]=0xff;ws[1]=0x25;memset(ws+2,0,4);{void*q=weiche;memcpy(ws+6,&q,8);}static const u32 ruf[]={0xf04a,0xf078,0xa94a,0xa975,0x19e49,0x19f51};for(int i=0;i<6;i++){u8*c=base+ruf[i];if(*c!=0xe8||c+5+*(int*)(c+1)!=base+0x3ce30){say("Kopierstelle +%x anders als erwartet",ruf[i]);return 0;}int d=(int)(ws-(c+5));memcpy(c+1,&d,4);}
 if(!H->code.add_function_table(H->code.ctx,base+pdrva,pdn,(u64)base)){say("Fehlerbehandlung nicht angenommen");return 0;}return 1;}
// ---- Absturzsicherung: liegt die Marke vom letzten Mal noch da, bleibt die Mod aus
static char marke[600];static void setze(int an){if(an){int f=open(marke,O_WRONLY|O_CREAT|O_CLOEXEC,0644);if(f>=0)close(f);}else unlink(marke);}
// Eine Tafel zeigt eine Zeile und schneidet nach 342 Punkten ab (werkzeuge/tafelbreite.py), Umlaute fehlen der Schrift: je Zeile eine Tafel
static void hinweis(const char*t){char b[300];snprintf(b,300,"%s",t);for(char*q=b;*q;q++)if(*q=='\n')*q=' ';say("%s",b);snprintf(b,300,"%s",t);for(char*r,*z=strtok_r(b,"\n",&r);z;z=strtok_r(0,"\n",&r))H->toast(H->ctx,(pengvin_utf8_t){(void*)z,strlen(z)},12000);}
static void starten(void){if(!access(marke,F_OK)){setze(0);stand=-1;hinweis(tdeutsch()?"Quicksilver bleibt dieses Mal aus.\nDas Spiel wurde unerwartet beendet.\nBeim Start danach geht es wieder.":"Quicksilver stays off this time.\nThe game closed unexpectedly before.\nIt works again after a restart.");return;}
 setze(1);double a=jetztS();say("Plugin wird geladen");if(!laden()){stand=-1;setze(0);return;}int r=((W int(*)(void*,u32,void*))(base+rd32(raw+rd32(raw+60)+24+16)))(base,1,0);say("DllMain %d",r);if(!r){stand=-1;setze(0);return;}
 vise_plugin_info_v1 info;memset(&info,0,sizeof info);info.size=sizeof info;r=((W int(*)(void*,void*))(base+0x21a10))(&mh,&info);if(stsammeln)spuelen();
 say("Start %d, Bild an %p, %u Spielstellen geschrieben, %u nicht, Zeitstellen %d, %.0f ms",r,base,stgut,stschlecht,B32(0x8dff8),(jetztS()-a)*1000);stand=r||!tick?-1:1;if(stand<0)setze(0);}
#include "anzeige.h"
static int bereitS;static volatile int drin,taktnr;
static void testlauf(void);
static void vtick(void*u,double dt){if(!stand){if(__atomic_load_n(&bereitS,5)<120)return;u64 gs=0;syscall(SYS_arch_prctl,ARCH_GET_GS,&gs);if(!gs){static int z;if(!z++)say("Takt ohne Windows-Umgebung, Mod bleibt aus");stand=-1;return;}starten();return;}
 if(stand<0)return;static int nt,an0,seit;static double en;double j=jetztS();if(j>en||nt<2){en=j+0.5;eschreiben();}nt++;taktnr++;if(nt==600)gemein();{static int sz;if(!sz&&++sz){int de=hdeutsch();tsprache(de);say("Sprache des Spiels: %d, Texte %s",hsprache,de?"Deutsch":"Englisch");}}seh_start(pvhol);{jmp_buf b;if(!_setjmp(b)){seh_rand(&b);seh_rein(1);drin=1;tick(tuser,dt);}seh_rein(0);seh_rand(0);drin=0;}
 int an=B8(0x84ee8);if(an&&B8(0x8acdf)&&BF(0x843dc)<0)BF(0x843dc)=1.03f; // Standhoehe vorgeben: die Mod misst sie sonst erst, wenn der Koerper im Boden steckt
 if(an!=an0){an0=an;seit=nt;say("Zeitlupe %s, Welt %.2f, du %.1f, Zeitwaechter %u Treffer, %u angepasst",an?"an":"aus",BF(0x84000),BF(0x84010),wtreffer,wpasst);if(an){setze(1);hilfe_bauen(0);}else hbis=0;}if(nt==900||nt-seit==900)setze(0);
#ifdef TESTLAUF
 testlauf();
#endif
}
__attribute__((visibility("hidden"))) int qs_init(const vise_host_api_v1*h,vise_plugin_info_v1*i){V=h;void**f=(void**)&h->log;vlog0=f[0];vcap0=f[3];vnat0=f[6];vifc0=f[7];vname0=f[8];if(i){i->size=sizeof*i;i->abi_major=1;i->abi_minor=10;i->name=(vise_str_view_t){"Quicksilver (Port)",18};i->version=(vise_str_view_t){"0.3.0",5};i->author=(vise_str_view_t){"ApolloVulpez",12};}vise_handle_t t;return h->register_tick(h->ctx,vtick,0,&t);}
static void einbl(uintptr_t u,const pengvin_overlay_t*o){if(!o||stand!=1||!o->text||!o->measure)return;hud_zeichnen(o);hilfe_zeichnen(o);}
static void zu(uintptr_t u){if(wan)waechter(0);if(stand==1)setze(0);}
// Hat VISE die Mod nach einem Fehler stillgelegt, darf die Welt nicht in der Zeitlupe haengen bleiben
static void notaus(void){static const char n[]="MISC::SET_TIME_SCALE";uint64_t a[1],r[4];float e=1;a[0]=0;memcpy(a,&e,4);waechter(0);u64 g=B64(0x8cc68);if(g){*(u32*)(g+0xa54)=0;*(u64*)(g+0x850)=0;}B8(0x84ee8)=0;if(H->natives.resolve&&H->natives.invoke)pruf(H->natives.resolve(TU(n)),a,1,r);}
static void takt(uintptr_t u,uint32_t f,double dt,bool da){if(da)polizei_takt(stand==1&&base&&B8(0x84ee8));if(da)__atomic_add_fetch(&bereitS,1,5);
 static int nr,wie;if(stand==1&&drin&&taktnr==nr){if(++wie>120&&da){stand=-2;seh_rein(0);setze(0);notaus();hinweis(tdeutsch()?"Quicksilver nach einem Fehler gestoppt.\nSpiel neu starten, dann geht es wieder.":"Quicksilver stopped after an error.\nRestart the game to use it again.");}}else wie=0;nr=taktnr;}
static void anmelden(uintptr_t u,pengvin_utf8_t n,pengvin_utf8_t p){char b[1500];int k=snprintf(b,1500,"{\"name\":\"%s\",\"dir\":\"%s\",\"init\":\"0x%lx\",\"shutdown\":\"0x0\"}",mid,mdir,(u64)qs_init);static const char t[]="vise:register_plugin";H->events.emit(H->events.ctx,(pengvin_utf8_t){(void*)t,sizeof t-1},(pengvin_utf8_t){(void*)b,k},1);}
static void hknopf(uintptr_t u,pengvin_config_id_t i){hilfe_bauen(1);}
__attribute__((visibility("default"))) bool pengvin_mod_entry(const pengvin_host_api_t*h,pengvin_mod_callbacks_t*c){if(!h||h->abi_version!=PENGVIN_MOD_ABI_VERSION||h->size<offsetof(pengvin_host_api_t,line)||h->title_base!=GAME)return false;static pengvin_host_api_t kop;memcpy(&kop,h,h->size<sizeof kop?h->size:sizeof kop);H=&kop;
 snprintf(mdir,512,"%.*s",(int)h->mod_dir.len,(char*)h->mod_dir.data);snprintf(mid,64,"%.*s",(int)h->mod_id.len,(char*)h->mod_id.data);Dl_info di;if(dladdr((void*)qs_init,&di))dlopen(di.dli_fname,RTLD_NOW|RTLD_NODELETE);snprintf(marke,600,"%.*s/startet",(int)h->data_dir.len,(char*)h->data_dir.data);
 polizei_melden("Police react to Quicksilver","Polizei reagiert auf Quicksilver","What you do in slow motion counts and can bring you a wanted level. Off: no wanted level while slow motion is on.","Was du in der Zeitlupe anrichtest, gilt als deine Tat und bringt Fahndungssterne. Aus: keine Sterne in der Zeitlupe.");emelden();
 if(H->config.register_button)H->config.register_button(H->config.ctx,TU("keys_now"),TU(tdeutsch()?"Tasten jetzt zeigen":"Show the keys now"),TU(""),hknopf,0);
 c->size=sizeof*c;c->tick=takt;c->shutdown=zu;c->overlay=einbl;H->events.subscribe(H->events.ctx,TU("vise:ready"),anmelden,0);anmelden(0,(pengvin_utf8_t){0},(pengvin_utf8_t){0});return true;}
