// Ist eine Aktion gerade gedrueckt? Braucht vorher: ak[], A_*, H, tl_taste(), B8().
// PengVIns is_down verlangt genau die Zusatztasten der Belegung. Umschalt ist hier aber die Renntaste: wer rennt, konnte mit B nichts mehr schalten.
// Deshalb zaehlt die Taste selbst. Verlangte Zusatztasten muessen dabei sein, weitere stoeren nur, wenn sie eine andere Aktion meinen (B und Strg+B).
static int akmods(void){int m=0;if(H->input.is_key_down(0x11)||H->input.is_key_down(0xa2)||H->input.is_key_down(0xa3))m|=PENGVIN_MOD_CTRL;if(H->input.is_key_down(0x10)||H->input.is_key_down(0xa0)||H->input.is_key_down(0xa1))m|=PENGVIN_MOD_SHIFT;if(H->input.is_key_down(0x12)||H->input.is_key_down(0xa4)||H->input.is_key_down(0xa5))m|=PENGVIN_MOD_ALT;return m;}
static int akhol(int i,pengvin_key_chord_t*k,pengvin_pad_chord_t*p){return ak[i].a&&H->actions_ext.get_binding(H->actions_ext.ctx,ak[i].a,k,p);}
static int akda(int i){if(tl_taste(i+1))return 1;if(!ak[i].a)return 0;if(!H->actions_ext.get_binding||!H->input.pad_state)return H->actions_ext.is_down&&H->actions_ext.is_down(H->actions_ext.ctx,ak[i].a);
 pengvin_key_chord_t k={0},q;pengvin_pad_chord_t p={0},r;if(!akhol(i,&k,&p))return 0;
 if(p.buttons)for(int s=0;s<4;s++){pengvin_pad_t z={0};if(H->input.pad_state(s,&z)&&(z.buttons&p.buttons)==p.buttons)return 1;}
 if(!k.vk||!H->input.is_key_down(k.vk))return 0;int m=akmods();if((m&k.modifiers)!=k.modifiers)return 0;
 for(int j=0;j<A_N;j++)if(j!=i&&akhol(j,&q,&r)&&q.vk==k.vk&&q.modifiers!=k.modifiers&&(q.modifiers&k.modifiers)==k.modifiers&&(m&q.modifiers)==q.modifiers)return 0;return 1;}
// Die drei Einzeltasten fuer das eigene Tempo stecken auf dem Controller auch in Kombinationen (Ansicht + Steuerkreuz). Nach einer Kombination
// zaehlen sie erst wieder, wenn sie einmal los waren, sonst verstellt das Loslassen der anderen Taste das Tempo. Das Plugin fragt alle Tasten in jedem Takt ab.
static int akvoll(int i){static u8 zu[A_N];int an=B8(0x84ee8),n=akda(i);if(i==A_KRAFT)return n&&an; // sonst schaltet jeder Druck auf R3 unbemerkt die Kraefte aus
 if(i!=A_PLUS&&i!=A_MINUS&&i!=A_RESET)return n;if(!n){zu[i]=0;return 0;}if(!an||akda(A_AN)||akda(A_WLANGS)||akda(A_WSCHNELL))zu[i]=1;return !zu[i];}
