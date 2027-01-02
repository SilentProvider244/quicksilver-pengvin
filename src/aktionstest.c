// gcc -w -I. -o /tmp/x aktionstest.c && /tmp/x        mit -DALT die Fassung bis pengvin.3
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "pengvin_mod.h"
typedef uint8_t u8;typedef uint32_t u32;typedef uint64_t u64;static u8 laeuft=1;
#define B8(x) laeuft
#define tl_taste(v) 0
enum{A_AN,A_PLUS,A_MINUS,A_RESET,A_KRAFT,A_WLANGS,A_WSCHNELL,A_N};
static struct{u8 vk,mod;u32 pad;pengvin_action_id_t a;}ak[A_N]={{'B',0,1<<2|1<<8,1},{0x63,0,1<<9,2},{0x61,0,1<<8,3},{0x60,0,1<<7,4},{0x65,0,1<<13,5},{0x67,0,1<<1|1<<8,6},{0x69,0,1<<1|1<<9,7}};
static u8 t[256];static u32 pd;static pengvin_host_api_t h,*H=&h;
static bool kd(u8 v){return t[v];} static bool ps(u32 n,pengvin_pad_t*p){if(n)return false;p->buttons=pd;return true;}
static bool gb(uintptr_t c,pengvin_action_id_t a,pengvin_key_chord_t*k,pengvin_pad_chord_t*p){k->vk=ak[a-1].vk;k->modifiers=ak[a-1].mod;p->buttons=ak[a-1].pad;return true;}
static int mods(void){return (t[0xa2]?1:0)|(t[0xa0]?2:0)|(t[0xa4]?4:0);}
static bool isd(uintptr_t c,pengvin_action_id_t a){int i=a-1;return t[ak[i].vk]&&mods()==ak[i].mod||(pd&ak[i].pad)==ak[i].pad;} // wie PengVIn
#ifdef ALT
static int akda(int i){return ak[i].a&&H->actions_ext.is_down(0,ak[i].a);}
static int akvoll(int i){int n=akda(i);if(!n)return 0;if(i==A_KRAFT)return laeuft;if(i==A_PLUS||i==A_MINUS||i==A_RESET)return laeuft&&!akda(A_AN)&&!akda(A_WLANGS)&&!akda(A_WSCHNELL);return 1;}
#else
#include "aktionen.h"
#endif
static int fl[A_N],vor[A_N],schlecht;static void takt(void){for(int i=0;i<A_N;i++){int n=akvoll(i);if(n&&!vor[i])fl[i]++;vor[i]=n;}}
static void soll(const char*w,int i,int n){printf("%s %s: %d (soll %d)\n",fl[i]==n?"ok    ":"FEHLER",w,fl[i],n);schlecht+=fl[i]!=n;memset(fl,0,sizeof fl);memset(t,0,256);pd=0;takt();memset(fl,0,sizeof fl);}
int main(void){h.input.is_key_down=(void*)kd;h.input.pad_state=(void*)ps;h.actions_ext.get_binding=(void*)gb;h.actions_ext.is_down=(void*)isd;
 t['B']=1;takt();takt();soll("B allein",A_AN,1);
 t[0xa0]=1;takt();t['B']=1;takt();soll("B beim Rennen",A_AN,1);
 t['B']=1;takt();t[0xa0]=1;takt();t[0xa0]=0;takt();soll("Umschalt waehrend B",A_AN,1);
 t[0xa0]=1;t[0x63]=1;takt();soll("Schneller beim Rennen",A_PLUS,1);
 pd=1<<1;takt();pd|=1<<9;takt();pd=1<<9;takt();takt();soll("Ansicht+rechts, Ansicht zuerst los: eigenes Tempo",A_PLUS,0);
 pd=1<<1|1<<9;takt();pd=1<<9;takt();soll("dasselbe: Welt schneller",A_WSCHNELL,1);
 pd=1<<9;takt();soll("danach Steuerkreuz rechts allein",A_PLUS,1);
 laeuft=0;pd=1<<2|1<<8;takt();laeuft=1;takt();pd=1<<8;takt();soll("A+links schaltet ein, A zuerst los: eigenes Tempo",A_MINUS,0);
 laeuft=0;pd=1<<13;takt();soll("R3 ohne Zeitlupe",A_KRAFT,0);laeuft=1;pd=1<<13;takt();soll("R3 mit Zeitlupe",A_KRAFT,1);
 ak[A_RESET].vk='B';ak[A_RESET].mod=1;t[0xa2]=1;t['B']=1;takt();soll("Strg+B belegt: B allein zaehlt nicht",A_AN,0);t[0xa2]=1;t['B']=1;takt();soll("Strg+B belegt",A_RESET,1);t['B']=1;takt();soll("B ohne Strg",A_RESET,0);
 printf("%d Fehler\n",schlecht);return schlecht!=0;}
