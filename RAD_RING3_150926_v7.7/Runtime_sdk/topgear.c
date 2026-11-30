/* ============================================================================
   TOP GEAR LBF v1.1 - corrida pseudo-3D
   
   [FIX v1.1] COMBUSTIVEL REMOVIDO. Acabava no meio da primeira volta e
   nao havia como abastecer a tempo, impedindo terminar a corrida.
   Agora e ilimitado: o pit virou faixa de RECARGA DE NITRO.
   
   [FIX v1.1] ACELERADOR COM LATCH. Antes k_acel caia em 8 frames se o
   driver nao mandasse repeticao, obrigando reapertar W toda hora.
   Agora um toque em W LIGA o acelerador e ele fica ligado ate:
     - apertar S (frear)      -> desliga
     - apertar W de novo      -> desliga (toggle)
     - sair da pista muito tempo? nao, continua
   Isso independe da taxa de repeticao do teclado.
   A direcao tambem ganhou latch proprio com soltura por tecla oposta.
   
   PADRAO DE RENDER (Snake/Arkanoid/Space/Tetris/Bomberman):
   - Fundo em 8 FAIXAS, nunca fill_rect unico grande
   - Bordas via Borda() de 4 retangulos finos
   - Pintar SO arena e painel, nunca (0,0,WIN_W,WIN_H)
   
   RECURSOS
   - 8 pistas com curvas, morros e temas visuais proprios
   - 5 rivais com IA de velocidade e linha variaveis
   - Nitro com medidor que recarrega sozinho e mais rapido no pit
   - 4 marchas, automatico ou manual (Q/E)
   - Posicao, volta, tempo, melhor volta
   - Grama reduz velocidade; colisao empurra e desacelera
   - Ceu com gradiente, montanhas com parallax
   - High score em TOPGEAR.DAT
   - 12 efeitos sonoros
   
   CONTROLES
     W / seta cima      LIGA o acelerador (fica ligado)
     S / seta baixo     freia e DESLIGA o acelerador
     A/D ou setas       virar (segurar ou tocar para deslocar)
     ESPACO             nitro
     Q / E              marcha - / + (no modo manual)
     T                  alterna auto/manual
     P pause   M mute   R reiniciar
============================================================================ */

#include "sdk/libgui.h"
#include "../system/graphics.h"
#include "../gui/wm.h"
#include "../system/string.h"
#include "../system/liblib.h"
#include "../system/sysutils.h"
#include "components/TOS_IPC.h"

void gui_draw_form(TForm* form);
void gui_render_form(TForm* form);
extern void events_process_mouse(int x, int y, int pressed, int button);
extern void* g_focused_control;

/* ============================================================================
   [1] CONFIGURACAO
============================================================================ */

#define APP_TITLE   "Top Gear LBF v1.1"

#define WIN_W       900
#define WIN_H       680

#define GX          20
#define GY          60
#define GW          640
#define GH          560

#define PX          (GX + GW + 20)
#define PY          GY
#define PW          (WIN_W - PX - 20)

#define HORIZON     (GY + 190)
#define ROAD_BOTTOM (GY + GH - 10)
#define SEG_LEN     200
#define DRAW_SEGS   110
#define ROAD_W      2000
#define CAM_HEIGHT  1100
#define CAM_DEPTH_F 0.84f

#define N_SEG       1600
#define N_PISTAS    8
#define MAX_RIVAIS  5
#define MAX_PARTS   120
#define TOTAL_VOLTAS 3

#define HS_FILE     "TOPGEAR.DAT"

#define K_UP        17
#define K_DOWN      18
#define K_LEFT      19
#define K_RIGHT     20
#define K_ESC       27

#define M_PI_F      3.14159265358979f

int my_app_slot = -1;
TGUIEnvironment MyApp;

/* ============================================================================
   [2] PROTOTIPOS
============================================================================ */

static uint32_t Shade(uint32_t c,int d);
static void Borda(int x,int y,int w,int h,uint32_t cor);
static void Msg(const char* m);
static void Tocar(int id,int prio);
static void Nova_Corrida(int p);
static void Novo_Jogo(void);
static void Salvar_Hiscore(void);

/* ============================================================================
   [3] TIPOS
============================================================================ */

typedef struct {
    float curva;
    float altura;
    int   faixa;
    bool  pit;          /* agora: faixa de recarga de nitro */
} Segmento;

typedef struct {
    float z, x, vel;
    int   volta;
    bool  ativo;
    uint32_t cor;
    float alvo_x;
    int   think;
} Rival;

typedef struct { float x,y,dx,dy; int vida; uint32_t cor; } Particula;

static Segmento g_seg[N_SEG];
static Rival    g_riv[MAX_RIVAIS];
static Particula g_parts[MAX_PARTS];

/* Jogador */
static float p_z, p_x, p_vel, p_vel_max;
static int   p_marcha;
static bool  p_manual;
static float p_nitro;
static bool  p_nitro_on;
static int   p_volta, p_posicao;
static int   p_tempo, p_volta_tempo, p_melhor_volta;

static int pista, score, hiscore, corridas_ok;
static int tick, msg_timer, shake, flash;
static char msg[64];

static bool pausado=false, mudo=false;
static bool game_over=false, corrida_fim=false, esperando=true;

/* ---- CONTROLES COM LATCH ----
   acel_ligado: fica true ate frear ou apertar W de novo.
   dir_latch: -1 esq, 0 neutro, +1 dir. Segurar mantem; a tecla oposta
   zera. Um toque desloca alguns frames mesmo sem repeticao. */
static bool acel_ligado=false;
static bool freando=false;
static int  dir_latch=0;
static int  freia_hold=0;
static int  dir_toque=0;      /* frames extras de deslocamento por toque */
static int  dir_toque_sinal=0;
static int  nitro_hold=0;

static uint32_t rng_state = 0x70F6EA21u;

typedef struct {
    uint32_t ceu_topo, ceu_base;
    uint32_t grama_a, grama_b;
    uint32_t estrada_a, estrada_b;
    uint32_t faixa, acost_a, acost_b;
    uint32_t montanha;
    const char* nome;
} Tema;

static const Tema g_tema[N_PISTAS] = {
    { 0x2050A0, 0x60A0E0, 0x208030, 0x187028, 0x505058, 0x484850,
      0xE8E8F0, 0xC03030, 0xE8E8E8, 0x3050A0, "CAMPO ABERTO" },
    { 0x402060, 0xA06090, 0x604020, 0x503818, 0x484048, 0x403840,
      0xF0E0C0, 0xD06020, 0xF0E0C0, 0x503060, "DESERTO" },
    { 0x102040, 0x3060A0, 0x184028, 0x103820, 0x383840, 0x303038,
      0xD0D0E0, 0x3060C0, 0xD0D0E0, 0x183050, "NOTURNA" },
    { 0x306090, 0x80C0E0, 0xE0E8F0, 0xD0D8E8, 0x606878, 0x585F70,
      0xFFFFFF, 0xD04040, 0xF0F0F8, 0x90A8C0, "NEVE" },
    { 0x204060, 0x5090C0, 0x308040, 0x287038, 0x505050, 0x484848,
      0xF0F0F0, 0xE0A020, 0xF0F0F0, 0x285068, "MONTANHA" },
    { 0x604020, 0xC08040, 0x806030, 0x705028, 0x585048, 0x504840,
      0xF0E0B0, 0xC05020, 0xF0E0B0, 0x704830, "CANYON" },
    { 0x103050, 0x2080A0, 0x209048, 0x188040, 0x484850, 0x404048,
      0xE0F0FF, 0x20A0C0, 0xE0F0FF, 0x184860, "LITORAL" },
    { 0x301040, 0x8030A0, 0x303050, 0x282848, 0x404048, 0x383840,
      0xFFE0FF, 0xC030A0, 0xFFE0FF, 0x402060, "FINAL" }
};

/* ============================================================================
   [4] HELPERS
============================================================================ */

static void s_copy(char* o,size_t n,const char* i){
    if(!o||n==0) return;
    if(!i) i="";
    strncpy(o,i,n-1); o[n-1]='\0';
}
static void s_cat(char* o,size_t n,const char* i){
    if(!o||n==0||!i) return;
    size_t u=strlen(o);
    if(u>=n-1) return;
    strncat(o,i,n-u-1); o[n-1]='\0';
}
static void num_cat(char* o,size_t n,int v){
    char b[16];
    itoa((uint64_t)(uint32_t)v,b,10);
    s_cat(o,n,b);
}
static void Msg(const char* m){ s_copy(msg,sizeof(msg),m); msg_timer=110; }

static float frand(void){
    rng_state=rng_state*1103515245u+12345u;
    return (float)((rng_state>>16)&0x7FFF)/32767.0f;
}
static int rand_int(int n){
    if(n<=0) return 0;
    return (int)(frand()*(float)n)%n;
}
static float msin(float x){
    while(x> M_PI_F) x-=2.0f*M_PI_F;
    while(x<-M_PI_F) x+=2.0f*M_PI_F;
    float x2=x*x,x3=x*x2,x5=x3*x2,x7=x5*x2;
    return x-x3/6.0f+x5/120.0f-x7/5040.0f;
}
static float mcos(float x){ return msin(x+M_PI_F*0.5f); }
static float fabsf_(float a){ return a<0?-a:a; }
static float fminf_(float a,float b){ return a<b?a:b; }

static uint32_t Shade(uint32_t c,int d){
    int r=(int)((c>>16)&0xFF)+d;
    int g=(int)((c>>8)&0xFF)+d;
    int b=(int)(c&0xFF)+d;
    if(r<0)r=0; if(r>255)r=255;
    if(g<0)g=0; if(g>255)g=255;
    if(b<0)b=0; if(b>255)b=255;
    return ((uint32_t)r<<16)|((uint32_t)g<<8)|(uint32_t)b;
}

static uint32_t Mistura(uint32_t a,uint32_t b,int pct){
    int ar=(a>>16)&0xFF, ag=(a>>8)&0xFF, ab=a&0xFF;
    int br=(b>>16)&0xFF, bg=(b>>8)&0xFF, bb=b&0xFF;
    int r=ar+(br-ar)*pct/100;
    int g=ag+(bg-ag)*pct/100;
    int bl=ab+(bb-ab)*pct/100;
    return ((uint32_t)r<<16)|((uint32_t)g<<8)|(uint32_t)bl;
}

static void Spawn_Parts(float cx,float cy,uint32_t cor,int n){
    for(int k=0;k<n;k++)
        for(int i=0;i<MAX_PARTS;i++){
            if(g_parts[i].vida>0) continue;
            g_parts[i].x=cx; g_parts[i].y=cy;
            float ang=frand()*2.0f*M_PI_F;
            float spd=1.0f+frand()*3.5f;
            g_parts[i].dx=mcos(ang)*spd;
            g_parts[i].dy=msin(ang)*spd-1.5f;
            g_parts[i].vida=10+rand_int(14);
            g_parts[i].cor=cor;
            break;
        }
}

static void Trapezio(int y0,int y1,int x0,int w0,int x1,int w1,uint32_t cor){
    if(y1<y0){ int t=y0;y0=y1;y1=t; t=x0;x0=x1;x1=t; t=w0;w0=w1;w1=t; }
    if(y1<GY||y0>GY+GH) return;
    int span=y1-y0;
    if(span<1) span=1;
    for(int y=y0;y<=y1;y++){
        if(y<GY||y>=GY+GH) continue;
        int t=(y-y0)*100/span;
        int xc=x0+(x1-x0)*t/100;
        int wc=w0+(w1-w0)*t/100;
        if(wc<1) wc=1;
        int xa=xc-wc/2;
        int xb=xc+wc/2;
        if(xb<GX||xa>GX+GW) continue;
        if(xa<GX) xa=GX;
        if(xb>GX+GW) xb=GX+GW;
        if(xb>xa) graphics_fill_rect(xa,y,xb-xa,1,cor);
    }
}

/* ============================================================================
   [5] AUDIO
============================================================================ */

#define SFX_CURTO 2400
#define SFX_MEDIO 6000
#define SFX_LONGO 14000

enum {
    S_MOTOR_A=0,S_MOTOR_B,S_NITRO,S_COLISAO,S_SAIDA,S_ULTRA,
    S_VOLTA,S_FIM,S_GAMEOVER,S_MARCHA,S_PIT,S_INICIO,
    N_SFX
};

static int16_t sfx[N_SFX][SFX_LONGO*2] __attribute__((aligned(4096)));
static uint32_t sfx_len[N_SFX];

static void Gerar_SFX(void){
    const float sr=48000.0f;
    for(int s=0;s<N_SFX;s++){
        int n;
        switch(s){
            case S_MOTOR_A: case S_MOTOR_B: n=3200; break;
            case S_NITRO: case S_COLISAO: case S_SAIDA:
            case S_MARCHA: case S_PIT:
                n=SFX_CURTO; break;
            case S_ULTRA: case S_VOLTA:
                n=SFX_MEDIO; break;
            default: n=SFX_LONGO; break;
        }
        sfx_len[s]=(uint32_t)(n*4);

        float acc=0.0f;
        for(int i=0;i<n;i++){
            float t=(float)i/(float)n;
            float env=1.0f-t;
            float freq,val;
            switch(s){
                case S_MOTOR_A:
                    freq=95.0f;
                    val=(msin(acc)*0.5f+msin(acc*2.0f)*0.3f+msin(acc*3.0f)*0.2f)
                        *7000.0f*(0.7f+0.3f*msin(t*8.0f));
                    break;
                case S_MOTOR_B:
                    freq=145.0f;
                    val=(msin(acc)*0.5f+msin(acc*2.0f)*0.3f+msin(acc*4.0f)*0.2f)
                        *7500.0f*(0.7f+0.3f*msin(t*10.0f));
                    break;
                case S_NITRO:
                    freq=280.0f+900.0f*t;
                    val=(msin(acc)*0.4f+(frand()-0.5f)*0.6f)*16000.0f*env; break;
                case S_COLISAO:
                    freq=180.0f-120.0f*t;
                    val=(msin(acc)*0.3f+(frand()-0.5f)*0.7f)*19000.0f*env*env; break;
                case S_SAIDA:
                    freq=420.0f-260.0f*t;
                    val=(msin(acc)*0.4f+(frand()-0.5f)*0.6f)*11000.0f*env; break;
                case S_ULTRA:{
                    int d=(int)(t*2.0f);
                    float m[]={1.0f,1.5f};
                    freq=620.0f*m[d>1?1:d];
                    float loc=(t*2.0f)-(float)d;
                    val=(msin(acc)*0.7f+msin(acc*2.0f)*0.3f)*14000.0f*(1.0f-loc*0.4f);
                    break;}
                case S_VOLTA:{
                    int d=(int)(t*3.0f);
                    float m[]={1.0f,1.25f,1.5f};
                    freq=560.0f*m[d>2?2:d];
                    float loc=(t*3.0f)-(float)d;
                    val=msin(acc)*15000.0f*(1.0f-loc*0.4f);
                    break;}
                case S_FIM:{
                    int d=(int)(t*6.0f);
                    float m[]={1.0f,1.25f,1.5f,2.0f,2.5f,3.0f};
                    freq=440.0f*m[d>5?5:d];
                    float loc=(t*6.0f)-(float)d;
                    val=(msin(acc)*0.6f+msin(acc*1.5f)*0.4f)*16000.0f*(1.0f-loc*0.35f);
                    break;}
                case S_GAMEOVER:{
                    int d=(int)(t*4.0f);
                    float m[]={1.0f,0.8f,0.63f,0.5f};
                    freq=380.0f*m[d>3?3:d];
                    float loc=(t*4.0f)-(float)d;
                    val=(msin(acc)*0.7f+msin(acc*0.5f)*0.3f)*17000.0f*(1.0f-loc*0.4f);
                    break;}
                case S_MARCHA:
                    freq=520.0f-220.0f*t;
                    val=(msin(acc)*0.7f+(frand()-0.5f)*0.3f)*10000.0f*env*env; break;
                case S_PIT:
                    freq=700.0f+500.0f*t;
                    val=(msin(acc)*0.6f+msin(acc*2.0f)*0.4f)*13000.0f*env; break;
                default:{
                    int d=(int)(t*3.0f);
                    float m[]={1.0f,1.5f,2.0f};
                    freq=440.0f*m[d>2?2:d];
                    float loc=(t*3.0f)-(float)d;
                    val=msin(acc)*14000.0f*(1.0f-loc*0.5f);
                    break;}
            }
            acc+=(2.0f*M_PI_F*freq)/sr;
            if(acc>2.0f*M_PI_F) acc-=2.0f*M_PI_F;
            int16_t v=(int16_t)val;
            sfx[s][i*2]=v; sfx[s][i*2+1]=v;
        }
    }
}

static int sfx_cool=0,sfx_prio=0,sfx_busy=0;

static void Tocar(int id,int prio){
    if(mudo||id<0||id>=N_SFX) return;
    if(sfx_busy>0&&prio<sfx_prio) return;
    if(sfx_cool>0&&prio==0) return;
    if(sfx_busy>0) sys_audio_stop();
    sys_audio_play(sfx[id],sfx_len[id],false);
    sfx_prio=prio;
    sfx_cool=(prio==0)?2:0;
    int fr=(int)(sfx_len[id]/4/800);
    if(fr<1)fr=1;
    if(fr>24)fr=24;
    sfx_busy=fr;
}

static void Audio_Tick(void){
    if(sfx_cool>0) sfx_cool--;
    if(sfx_busy>0){ sfx_busy--; if(sfx_busy==0) sfx_prio=0; }
}

static void Som_Motor(void){
    if(mudo) return;
    if(p_vel<0.5f) return;
    if(sfx_busy>0) return;
    Tocar((p_marcha>=3)?S_MOTOR_B:S_MOTOR_A,0);
}

/* ============================================================================
   [6] HIGH SCORE
============================================================================ */

static void Carregar_Hiscore(void){
    hiscore=0;
    file_info_t fi;
    if(sys_fat_stat(HS_FILE,&fi)!=0) return;
    if(fi.size<1||fi.size>64) return;
    char buf[64];
    int n=sys_fat_read(HS_FILE,buf,fi.size);
    if(n<1) return;
    buf[n]='\0';
    hiscore=atoi(buf);
    if(hiscore<0) hiscore=0;
}

static void Salvar_Hiscore(void){
    char buf[32];
    buf[0]='\0';
    num_cat(buf,sizeof(buf),hiscore);
    s_cat(buf,sizeof(buf),"\n");
    sys_fat_write(HS_FILE,buf,(uint32_t)strlen(buf));
}

/* ============================================================================
   [7] GERADOR DE PISTA
============================================================================ */

static void Add_Trecho(int ini,int fim,float curva,float alt_ini,float alt_fim){
    if(ini<0) ini=0;
    if(fim>N_SEG) fim=N_SEG;
    int span=fim-ini;
    if(span<1) span=1;
    for(int i=ini;i<fim;i++){
        float t=(float)(i-ini)/(float)span;
        float e=t*t*(3.0f-2.0f*t);
        g_seg[i].curva=curva*e*(1.0f-e)*4.0f;
        g_seg[i].altura=alt_ini+(alt_fim-alt_ini)*e;
    }
}

static void Gerar_Pista(int p){
    for(int i=0;i<N_SEG;i++){
        g_seg[i].curva=0;
        g_seg[i].altura=0;
        g_seg[i].faixa=(i/3)%2;
        g_seg[i].pit=false;
    }

    int pos=0,trecho=0;
    while(pos<N_SEG-40){
        int len=40+rand_int(90);
        if(pos+len>N_SEG) len=N_SEG-pos;

        float curva=0;
        int tipo=rand_int(100);
        int forca=30+p*8;
        if(forca>90) forca=90;

        if(tipo<32)      curva=0.0f;
        else if(tipo<58) curva=(float)(rand_int(forca)+15)/100.0f;
        else if(tipo<84) curva=-(float)(rand_int(forca)+15)/100.0f;
        else             curva=((frand()<0.5f)?1.0f:-1.0f)*
                               (float)(rand_int(forca)+30)/70.0f;

        float alt_a=g_seg[pos>0?pos-1:0].altura;
        float alt_b=alt_a;
        if(rand_int(100)<45){
            alt_b=alt_a+(frand()-0.5f)*(1200.0f+p*180.0f);
            if(alt_b>3000.0f) alt_b=3000.0f;
            if(alt_b<-1500.0f) alt_b=-1500.0f;
        }

        Add_Trecho(pos,pos+len,curva,alt_a,alt_b);
        pos+=len;
        trecho++;
        if(trecho>60) break;
    }

    int cauda=N_SEG-60;
    float alt_final=g_seg[cauda>0?cauda-1:0].altura;
    Add_Trecho(cauda,N_SEG,0.0f,alt_final,0.0f);

    /* faixas de recarga de nitro */
    for(int k=1;k<=2;k++){
        int base=(N_SEG*k)/3;
        for(int i=base;i<base+14 && i<N_SEG;i++) g_seg[i].pit=true;
    }
}

static void Init_Rivais(int p){
    static const uint32_t cores[5]={0xE04040,0x40C060,0xE0C040,0xC060E0,0xE08030};
    for(int i=0;i<MAX_RIVAIS;i++){
        g_riv[i].ativo=true;
        g_riv[i].z=(float)(SEG_LEN*(20+i*14));
        g_riv[i].x=(frand()-0.5f)*1.2f;
        g_riv[i].alvo_x=g_riv[i].x;
        /* rivais acompanham a nova escala de velocidade do jogador */
        g_riv[i].vel=15.0f+(float)p*1.1f+frand()*4.0f;
        g_riv[i].volta=1;
        g_riv[i].think=rand_int(60);
        g_riv[i].cor=cores[i%5];
    }
}

static void Nova_Corrida(int p){
    pista=p;
    Gerar_Pista(p);
    Init_Rivais(p);

    p_z=0; p_x=0; p_vel=0;
    p_marcha=1;
    p_nitro=100.0f; p_nitro_on=false;
    p_volta=1; p_posicao=MAX_RIVAIS+1;
    p_tempo=0; p_volta_tempo=0; p_melhor_volta=0;
    p_vel_max=34.0f;

    acel_ligado=false; freando=false;
    dir_latch=0; freia_hold=0;
    dir_toque=0; dir_toque_sinal=0; nitro_hold=0;

    corrida_fim=false;
    esperando=false;
    shake=0; flash=0;
    for(int i=0;i<MAX_PARTS;i++) g_parts[i].vida=0;

    Msg(g_tema[p].nome);
}

static void Novo_Jogo(void){
    score=0; corridas_ok=0;
    game_over=false; pausado=false;
    p_manual=false;
    Nova_Corrida(0);
    esperando=true;
    Msg("ESPACO PARA LARGAR");
}

/* ============================================================================
   [8] UPDATE
============================================================================ */

static void Update_Parts(void){
    for(int i=0;i<MAX_PARTS;i++){
        Particula* q=&g_parts[i];
        if(q->vida<=0) continue;
        q->x+=q->dx; q->y+=q->dy;
        q->dy+=0.22f; q->dx*=0.97f;
        q->vida--;
    }
}

static float Vel_Teto_Marcha(void){
    switch(p_marcha){
        case 1: return 11.0f;
        case 2: return 20.0f;
        case 3: return 28.0f;
        default: return p_vel_max;
    }
}

static void Update_Game(void){
    tick++;
    Audio_Tick();
    if(msg_timer>0) msg_timer--;
    if(shake>0) shake--;
    if(flash>0) flash--;
    Update_Parts();

    /* decaimento dos holds que ainda dependem de repeticao */
    if(freia_hold>0){ freia_hold--; if(!freia_hold) freando=false; }
    if(dir_toque>0) dir_toque--;
    if(nitro_hold>0){ nitro_hold--; if(!nitro_hold) p_nitro_on=false; }

    if(game_over||esperando||pausado||corrida_fim) return;

    p_tempo++;
    p_volta_tempo++;

    int si=((int)(p_z/SEG_LEN))%N_SEG;
    if(si<0) si+=N_SEG;
    float curva_atual=g_seg[si].curva;

    /* ---- NITRO (sem combustivel: sempre disponivel) ---- */
    if(p_nitro_on && p_nitro>0){
        p_nitro -= 0.75f;
        if(p_nitro<0) p_nitro=0;
    } else {
        p_nitro += 0.20f;
        if(p_nitro>100.0f) p_nitro=100.0f;
    }
    bool boost=(p_nitro_on && p_nitro>1.0f);

    /* ---- ACELERACAO: usa o LATCH, nao a tecla instantanea ---- */
    float teto=Vel_Teto_Marcha();
    if(boost) teto *= 1.32f;

    if(freando){
        p_vel -= 0.42f;
    } else if(acel_ligado){
        float ganho=0.16f+(boost?0.22f:0.0f);
        float folga=(teto-p_vel)/teto;
        if(folga<0.15f) folga=0.15f;
        p_vel += ganho*folga*2.2f;
    } else {
        p_vel -= 0.055f;
    }
    if(p_vel>teto) p_vel -= (p_vel-teto)*0.12f;
    if(p_vel<0) p_vel=0;

    /* cambio automatico */
    if(!p_manual){
        float frac=p_vel/p_vel_max;
        int nova=1;
        if(frac>0.80f) nova=4;
        else if(frac>0.56f) nova=3;
        else if(frac>0.30f) nova=2;
        if(nova!=p_marcha){ p_marcha=nova; Tocar(S_MARCHA,0); }
    }

    /* ---- DIRECAO LINEAR COM LATCH ----
       Passo fixo por frame, independente da velocidade.
       O latch mantem enquanto segurar; o toque extra garante que um
       pressionar simples desloque mesmo sem repeticao do driver. */
    const float PASSO_VOLANTE=0.022f;
    int steer = dir_latch;
    if(steer==0 && dir_toque>0) steer=dir_toque_sinal;
    if(steer<0) p_x -= PASSO_VOLANTE;
    if(steer>0) p_x += PASSO_VOLANTE;

    /* centrifuga menor que o volante: sempre corrigivel */
    p_x -= curva_atual*p_vel*0.0009f;

    /* fora da pista */
    bool na_grama=(p_x<-1.0f||p_x>1.0f);
    if(na_grama){
        p_vel *= 0.955f;
        if(p_vel>12.0f) p_vel=12.0f;
        if(tick%8==0){
            Tocar(S_SAIDA,0);
            shake=3;
            Spawn_Parts(GX+GW/2+(p_x>0?90:-90),ROAD_BOTTOM-20,
                        g_tema[pista].grama_a,3);
        }
        if(p_x<-1.5f) p_x=-1.5f;
        if(p_x> 1.5f) p_x= 1.5f;
    }

    p_z += p_vel*(float)SEG_LEN*0.06f;

    /* volta */
    float comp=(float)(N_SEG*SEG_LEN);
    if(p_z>=comp*(float)p_volta){
        if(p_melhor_volta==0||p_volta_tempo<p_melhor_volta)
            p_melhor_volta=p_volta_tempo;
        p_volta_tempo=0;
        p_volta++;
        if(p_volta>TOTAL_VOLTAS){
            corrida_fim=true;
            int bonus=1200-p_tempo/6;
            if(bonus<200) bonus=200;
            bonus += (MAX_RIVAIS+2-p_posicao)*400;
            score += bonus;
            corridas_ok++;
            Tocar(S_FIM,2);
            if(score>hiscore){ hiscore=score; Salvar_Hiscore(); }
            Msg("CORRIDA CONCLUIDA!");
        } else {
            Tocar(S_VOLTA,1);
            char m[48];
            s_copy(m,sizeof(m),"VOLTA ");
            num_cat(m,sizeof(m),p_volta);
            s_cat(m,sizeof(m),"/");
            num_cat(m,sizeof(m),TOTAL_VOLTAS);
            Msg(m);
        }
    }

    /* faixa azul: recarrega nitro mais rapido */
    if(g_seg[si].pit && p_nitro<100.0f){
        p_nitro += 1.1f;
        if(p_nitro>100.0f) p_nitro=100.0f;
        if(tick%12==0) Tocar(S_PIT,0);
    }

    /* rivais */
    for(int i=0;i<MAX_RIVAIS;i++){
        if(!g_riv[i].ativo) continue;
        Rival* r=&g_riv[i];
        r->think++;

        int ri=((int)(r->z/SEG_LEN))%N_SEG;
        if(ri<0) ri+=N_SEG;

        if(r->think>50){
            r->think=0;
            r->alvo_x=(frand()-0.5f)*1.3f;
        }
        float dif=r->alvo_x-r->x;
        if(dif>0.02f) r->x+=0.02f;
        else if(dif<-0.02f) r->x-=0.02f;
        r->x -= g_seg[ri].curva*r->vel*0.0016f;
        if(r->x<-1.1f) r->x=-1.1f;
        if(r->x> 1.1f) r->x= 1.1f;

        float v=r->vel*(0.94f+0.10f*msin((float)tick*0.02f+(float)i));
        r->z += v*(float)SEG_LEN*0.06f;
        if(r->z>=comp*(float)r->volta) r->volta++;

        float dz=r->z-p_z;
        if(fabsf_(dz)<SEG_LEN*1.1f){
            float dx=r->x-p_x;
            if(fabsf_(dx)<0.30f){
                p_x -= (dx>0?0.10f:-0.10f);
                p_vel *= 0.90f;
                r->x += (dx>0?0.06f:-0.06f);
                if(tick%6==0){
                    Tocar(S_COLISAO,1);
                    shake=5;
                    Spawn_Parts(GX+GW/2,ROAD_BOTTOM-40,0xFFC040,5);
                }
            }
        }
    }

    /* posicao */
    int frente=0;
    for(int i=0;i<MAX_RIVAIS;i++){
        if(!g_riv[i].ativo) continue;
        if(g_riv[i].z>p_z) frente++;
    }
    int nova_pos=frente+1;
    if(nova_pos<p_posicao){
        Tocar(S_ULTRA,1);
        Msg("ULTRAPASSAGEM!");
        score += 100;
    }
    p_posicao=nova_pos;

    if(tick%4==0) Som_Motor();
}

/* ============================================================================
   [9] RENDER
============================================================================ */

static void Borda(int x,int y,int w,int h,uint32_t cor){
    if(w<=0||h<=0) return;
    graphics_fill_rect(x,y,w,1,cor);
    graphics_fill_rect(x,y+h-1,w,1,cor);
    graphics_fill_rect(x,y,1,h,cor);
    graphics_fill_rect(x+w-1,y,1,h,cor);
}

static void Draw_Carro(int cx,int cy,int larg,int alt,uint32_t cor,bool jogador){
    if(larg<4) larg=4;
    if(alt<3) alt=3;
    int x=cx-larg/2;
    int y=cy-alt;

    graphics_fill_rect(x-2,cy-2,larg+4,3,0x101018);
    graphics_fill_rect(x,y+alt/3,larg,alt-alt/3,cor);
    int cw=larg*3/5;
    graphics_fill_rect(cx-cw/2,y,cw,alt/2,Shade(cor,-30));
    graphics_fill_rect(cx-cw/2+2,y+2,cw-4,alt/4,0x304050);
    graphics_fill_rect(x,y+alt/3,larg,2,Shade(cor,50));

    int lw=larg/5; if(lw<2) lw=2;
    int lh=alt/6; if(lh<2) lh=2;
    graphics_fill_rect(x+1,cy-alt/3,lw,lh,0xFF3020);
    graphics_fill_rect(x+larg-lw-1,cy-alt/3,lw,lh,0xFF3020);

    int rw=larg/6; if(rw<2) rw=2;
    int rh=alt/4; if(rh<2) rh=2;
    graphics_fill_rect(x-rw/2,cy-rh,rw,rh,0x181820);
    graphics_fill_rect(x+larg-rw/2,cy-rh,rw,rh,0x181820);

    if(jogador){
        graphics_fill_rect(x-1,y+alt/4,larg+2,2,Shade(cor,-50));
        if(p_nitro_on && p_nitro>1.0f){
            int fw=larg/4;
            uint32_t fc=(tick/2)%2?0x40C0FF:0x80E0FF;
            graphics_fill_rect(cx-fw,cy,fw*2,4+rand_int(4),fc);
            graphics_fill_rect(cx-fw/2,cy+2,fw,3,0xFFFFFF);
        }
    }
}

static void Render_Painel(void){
    graphics_fill_rect(PX,PY,PW,GH,0x101828);
    Borda(PX,PY,PW,GH,0x405070);

    int y=PY+12;
    char b[80];

    sys_draw_string(PX+12,y,"TOP GEAR",0xFF9030,1); y+=14;
    sys_draw_string(PX+12,y,"LBF v1.1",0x607090,1); y+=22;

    sys_draw_string(PX+12,y,"PONTOS",0x8090A0,1); y+=12;
    b[0]='\0'; num_cat(b,sizeof(b),score);
    sys_draw_string(PX+12,y,b,0xFFFFFF,1); y+=18;

    sys_draw_string(PX+12,y,"RECORDE",0x8090A0,1); y+=12;
    b[0]='\0'; num_cat(b,sizeof(b),hiscore);
    sys_draw_string(PX+12,y,b,0xFFD700,1); y+=18;

    sys_draw_string(PX+12,y,"PISTA",0x8090A0,1); y+=12;
    b[0]='\0'; num_cat(b,sizeof(b),pista+1);
    s_cat(b,sizeof(b),"/"); num_cat(b,sizeof(b),N_PISTAS);
    sys_draw_string(PX+12,y,b,0x40D0FF,1); y+=12;
    sys_draw_string(PX+12,y,g_tema[pista].nome,0x7090B0,1); y+=18;

    sys_draw_string(PX+12,y,"POSICAO",0x8090A0,1); y+=12;
    b[0]='\0'; num_cat(b,sizeof(b),p_posicao);
    s_cat(b,sizeof(b)," / "); num_cat(b,sizeof(b),MAX_RIVAIS+1);
    sys_draw_string(PX+12,y,b,p_posicao==1?0xFFD700:0xFFFFFF,1); y+=18;

    sys_draw_string(PX+12,y,"VOLTA",0x8090A0,1); y+=12;
    b[0]='\0'; num_cat(b,sizeof(b),p_volta>TOTAL_VOLTAS?TOTAL_VOLTAS:p_volta);
    s_cat(b,sizeof(b),"/"); num_cat(b,sizeof(b),TOTAL_VOLTAS);
    sys_draw_string(PX+12,y,b,0x50D060,1); y+=18;

    sys_draw_string(PX+12,y,"VELOCIDADE",0x8090A0,1); y+=12;
    int kmh=(int)(p_vel*13.0f);
    b[0]='\0'; num_cat(b,sizeof(b),kmh); s_cat(b,sizeof(b)," km/h");
    sys_draw_string(PX+12,y,b,0xFFFFFF,1); y+=14;
    graphics_fill_rect(PX+12,y,PW-24,7,0x203040);
    {
        int w=(int)((PW-24)*fminf_(p_vel/p_vel_max,1.0f));
        uint32_t c=p_nitro_on?0x40C0FF:(kmh>340?0xFF6030:0x50D060);
        graphics_fill_rect(PX+12,y,w,7,c);
    }
    y+=18;

    /* estado do acelerador: mostra o latch claramente */
    sys_draw_string(PX+12,y,"ACELERADOR",0x8090A0,1); y+=12;
    if(freando)         sys_draw_string(PX+12,y,"FREANDO",0xE04030,1);
    else if(acel_ligado)sys_draw_string(PX+12,y,"LIGADO",0x50D060,1);
    else                sys_draw_string(PX+12,y,"DESLIGADO (W)",0x708090,1);
    y+=18;

    sys_draw_string(PX+12,y,"MARCHA",0x8090A0,1); y+=12;
    b[0]='\0'; num_cat(b,sizeof(b),p_marcha);
    s_cat(b,sizeof(b),p_manual?"  MANUAL":"  AUTO");
    sys_draw_string(PX+12,y,b,0xE0C040,1); y+=18;

    sys_draw_string(PX+12,y,"NITRO",0x8090A0,1); y+=12;
    graphics_fill_rect(PX+12,y,PW-24,7,0x203040);
    graphics_fill_rect(PX+12,y,(int)((PW-24)*p_nitro/100.0f),7,
                       p_nitro_on?0x80E0FF:0x3080C0);
    y+=18;

    sys_draw_string(PX+12,y,"TEMPO",0x8090A0,1); y+=12;
    b[0]='\0'; num_cat(b,sizeof(b),p_tempo/60); s_cat(b,sizeof(b),"s");
    sys_draw_string(PX+12,y,b,0xC0C0C0,1); y+=12;
    if(p_melhor_volta>0){
        b[0]='\0'; s_copy(b,sizeof(b),"MELHOR: ");
        num_cat(b,sizeof(b),p_melhor_volta/60); s_cat(b,sizeof(b),"s");
        sys_draw_string(PX+12,y,b,0xB060E0,1); y+=12;
    }
    y+=10;

    sys_draw_string(PX+12,y,"CONTROLES",0x8090A0,1); y+=14;
    sys_draw_string(PX+12,y,"W    liga acel",0x607080,1); y+=11;
    sys_draw_string(PX+12,y,"S    freia",0x607080,1); y+=11;
    sys_draw_string(PX+12,y,"A/D  virar",0x607080,1); y+=11;
    sys_draw_string(PX+12,y,"ESP  nitro",0x607080,1); y+=11;
    sys_draw_string(PX+12,y,"Q/E  marcha",0x607080,1); y+=11;
    sys_draw_string(PX+12,y,"T    auto/manual",0x607080,1); y+=11;
    sys_draw_string(PX+12,y,"P    pause",0x607080,1); y+=11;
    sys_draw_string(PX+12,y,"M    som",0x607080,1); y+=11;
    sys_draw_string(PX+12,y,"R    reiniciar",0x607080,1); y+=16;

    sys_draw_string(PX+12,y,mudo?"SOM: OFF":"SOM: ON",
                    mudo?0x804040:0x40A060,1);
}

static void Render_Game(void){
    const Tema* T=&g_tema[pista];
    int sx=0,sy=0;
    if(shake>0){
        sx=(int)((frand()-0.5f)*(float)shake*0.8f);
        sy=(int)((frand()-0.5f)*(float)shake*0.8f);
    }

    /* ceu em 8 faixas */
    int ceu_h=HORIZON-GY;
    for(int i=0;i<8;i++){
        int fh=ceu_h/8;
        int fy=GY+i*fh;
        if(i==7) fh=ceu_h-7*(ceu_h/8);
        graphics_fill_rect(GX,fy,GW,fh,Mistura(T->ceu_topo,T->ceu_base,i*100/7));
    }

    /* montanhas com parallax */
    {
        float off=p_x*40.0f+p_z*0.004f;
        for(int k=0;k<7;k++){
            int bx=GX+(int)((float)k*110.0f-off*0.5f);
            while(bx<GX-140) bx+=770;
            while(bx>GX+GW+140) bx-=770;
            int alt=40+(k*37)%50;
            uint32_t mc=Shade(T->montanha,(k%2)?0:-18);
            for(int t=0;t<alt;t++){
                int w=(alt-t)*2;
                int yy=HORIZON-alt+t;
                if(yy<GY||yy>=HORIZON) continue;
                int xx=bx-w/2;
                if(xx+w<GX||xx>GX+GW) continue;
                if(xx<GX){ w-=(GX-xx); xx=GX; }
                if(xx+w>GX+GW) w=GX+GW-xx;
                if(w>0) graphics_fill_rect(xx,yy,w,1,mc);
            }
        }
    }

    /* chao em 8 faixas */
    int chao_h=(GY+GH)-HORIZON;
    for(int i=0;i<8;i++){
        int fh=chao_h/8;
        int fy=HORIZON+i*fh;
        if(i==7) fh=chao_h-7*(chao_h/8);
        graphics_fill_rect(GX,fy,GW,fh,Mistura(T->grama_a,T->grama_b,i*100/7));
    }

    /* projecao da pista */
    int base_seg=(int)(p_z/SEG_LEN);
    float base_frac=(p_z-(float)base_seg*SEG_LEN)/(float)SEG_LEN;
    int si0=base_seg%N_SEG;
    if(si0<0) si0+=N_SEG;

    float cam_y=CAM_HEIGHT+g_seg[si0].altura;
    float cam_x=p_x*ROAD_W;

    static int px_[DRAW_SEGS],py_[DRAW_SEGS],pw_[DRAW_SEGS];
    static bool ok_[DRAW_SEGS];
    static int idx_[DRAW_SEGS];

    float acc_x=0.0f;
    float acc_dx=-(g_seg[si0].curva*base_frac);
    float max_y=(float)(GY+GH);

    for(int n=0;n<DRAW_SEGS;n++){
        int si=(base_seg+n)%N_SEG;
        if(si<0) si+=N_SEG;
        idx_[n]=si;
        ok_[n]=false;

        float seg_z=(float)n*SEG_LEN-base_frac*SEG_LEN;
        if(seg_z<1.0f){
            acc_x+=acc_dx;
            acc_dx+=g_seg[si].curva;
            continue;
        }

        float escala=CAM_DEPTH_F/seg_z;
        float wx=acc_x-cam_x;
        float wy=g_seg[si].altura-cam_y;

        int scr_x=GX+GW/2+(int)(escala*wx*(float)GW*0.5f);
        int scr_y=HORIZON-(int)(escala*wy*(float)GH*0.5f);
        int scr_w=(int)(escala*ROAD_W*(float)GW*0.5f);

        acc_x+=acc_dx;
        acc_dx+=g_seg[si].curva;

        if(scr_y>=GY+GH) continue;
        if(scr_w<1) continue;
        if(scr_y>(int)max_y) continue;

        px_[n]=scr_x+sx;
        py_[n]=scr_y+sy;
        pw_[n]=scr_w;
        ok_[n]=true;
        max_y=(float)scr_y;
    }

    for(int n=DRAW_SEGS-1;n>0;n--){
        if(!ok_[n]||!ok_[n-1]) continue;
        int si=idx_[n];
        bool alt=g_seg[si].faixa!=0;

        int x1=px_[n],y1=py_[n],w1=pw_[n];
        int x0=px_[n-1],y0=py_[n-1],w0=pw_[n-1];
        if(y0<=y1) continue;

        uint32_t grama=alt?T->grama_a:T->grama_b;
        uint32_t acost=alt?T->acost_a:T->acost_b;
        uint32_t road=g_seg[si].pit?0x305060:(alt?T->estrada_a:T->estrada_b);

        for(int y=y1;y<y0;y++){
            if(y<GY||y>=GY+GH) continue;
            graphics_fill_rect(GX,y,GW,1,grama);
        }

        Trapezio(y1,y0,x1,w1*118/100,x0,w0*118/100,acost);
        Trapezio(y1,y0,x1,w1,x0,w0,road);

        if(alt){
            int lw1=w1/28; if(lw1<1) lw1=1;
            int lw0=w0/28; if(lw0<1) lw0=1;
            Trapezio(y1,y0,x1-w1/3,lw1,x0-w0/3,lw0,T->faixa);
            Trapezio(y1,y0,x1+w1/3,lw1,x0+w0/3,lw0,T->faixa);
        }
        {
            int bw1=w1/40; if(bw1<1) bw1=1;
            int bw0=w0/40; if(bw0<1) bw0=1;
            Trapezio(y1,y0,x1-w1+bw1,bw1*2,x0-w0+bw0,bw0*2,Shade(acost,40));
            Trapezio(y1,y0,x1+w1-bw1,bw1*2,x0+w0-bw0,bw0*2,Shade(acost,40));
        }
    }

    /* rivais */
    {
        int ordem[MAX_RIVAIS];
        float zz[MAX_RIVAIS];
        int cnt=0;
        for(int i=0;i<MAX_RIVAIS;i++){
            if(!g_riv[i].ativo) continue;
            float dz=g_riv[i].z-p_z;
            if(dz<SEG_LEN*0.5f||dz>SEG_LEN*DRAW_SEGS*0.8f) continue;
            ordem[cnt]=i; zz[cnt]=dz; cnt++;
        }
        for(int a=0;a<cnt;a++)
            for(int b=a+1;b<cnt;b++)
                if(zz[b]>zz[a]){
                    float tz=zz[a]; zz[a]=zz[b]; zz[b]=tz;
                    int ti=ordem[a]; ordem[a]=ordem[b]; ordem[b]=ti;
                }
        for(int k=0;k<cnt;k++){
            int i=ordem[k];
            float dz=zz[k];
            int n=(int)(dz/SEG_LEN);
            if(n<1||n>=DRAW_SEGS) continue;
            if(!ok_[n]) continue;
            float escala=CAM_DEPTH_F/dz;
            int cx=px_[n]+(int)(g_riv[i].x*(float)pw_[n]);
            int cy=py_[n];
            int larg=(int)(escala*ROAD_W*0.30f*(float)GW*0.5f);
            int alt=larg*3/4;
            if(larg<3) continue;
            if(cy<GY||cy>GY+GH) continue;
            Draw_Carro(cx,cy,larg,alt,g_riv[i].cor,false);
        }
    }

    /* jogador */
    {
        int cx=GX+GW/2+(int)(p_x*70.0f)+sx;
        int cy=ROAD_BOTTOM-6+sy;
        int steer=dir_latch;
        if(steer==0&&dir_toque>0) steer=dir_toque_sinal;
        int lean=(steer<0?-3:0)+(steer>0?3:0);
        Draw_Carro(cx+lean,cy,96,64,0x30A0E0,true);
    }

    for(int i=0;i<MAX_PARTS;i++){
        Particula* q=&g_parts[i];
        if(q->vida<=0) continue;
        int sz=q->vida>10?3:2;
        graphics_fill_rect((int)q->x+sx,(int)q->y+sy,sz,sz,q->cor);
    }

    /* velocimetro grande */
    {
        char b[32];
        int kmh=(int)(p_vel*13.0f);
        b[0]='\0'; num_cat(b,sizeof(b),kmh);
        int tw=(int)strlen(b)*16;
        int bx=GX+GW-tw-24,by=GY+GH-46;
        graphics_fill_rect(bx-8,by-6,tw+40,34,0x0A1018);
        Borda(bx-8,by-6,tw+40,34,0x405878);
        sys_draw_string(bx,by,b,p_nitro_on?0x80E0FF:0xFFFFFF,2);
        sys_draw_string(bx+tw+4,by+14,"kmh",0x7090B0,1);
    }

    /* indicador do acelerador na arena */
    if(!acel_ligado && !freando && !esperando && !corrida_fim && !game_over){
        if((tick/16)%2==0)
            sys_draw_string(GX+GW/2-84,GY+30,"Aperte W para acelerar",0xFFD040,1);
    }

    Borda(GX-2,GY-2,GW+4,GH+4,0x506890);
    Borda(GX-1,GY-1,GW+2,GH+2,0x283848);

    if(msg_timer>0){
        int tw=(int)strlen(msg)*8;
        int mx=GX+(GW-tw)/2;
        graphics_fill_rect(mx-8,GY+8,tw+16,16,0x000000);
        sys_draw_string(mx,GY+12,msg,0xFFD700,1);
    }

    int cx=GX+GW/2,cy=GY+GH/2;
    if(esperando&&!game_over){
        graphics_fill_rect(cx-150,cy-55,300,110,0x102040);
        Borda(cx-150,cy-55,300,110,0x4080D0);
        sys_draw_string(cx-52,cy-38,"TOP GEAR LBF",0xFF9030,1);
        sys_draw_string(cx-100,cy-10,"3 voltas, 5 rivais, nitro",0x90A0B0,1);
        sys_draw_string(cx-92,cy+8,"W liga o acelerador e mantem",0x7090B0,1);
        sys_draw_string(cx-76,cy+32,"ESPACO para largar",0xFFFF00,1);
    } else if(pausado){
        graphics_fill_rect(cx-110,cy-30,220,60,0x102040);
        Borda(cx-110,cy-30,220,60,0x4080D0);
        sys_draw_string(cx-28,cy-16,"PAUSADO",0xFFFFFF,1);
        sys_draw_string(cx-64,cy+6,"P para continuar",0xFFD700,1);
    } else if(game_over){
        graphics_fill_rect(cx-140,cy-55,280,110,0x301010);
        Borda(cx-140,cy-55,280,110,0xA03030);
        sys_draw_string(cx-48,cy-38,"FIM DE JOGO",0xFFFFFF,1);
        char b[64];
        s_copy(b,sizeof(b),"PONTOS: "); num_cat(b,sizeof(b),score);
        sys_draw_string(cx-60,cy-12,b,0xFFD700,1);
        s_copy(b,sizeof(b),"PISTAS: "); num_cat(b,sizeof(b),corridas_ok);
        sys_draw_string(cx-48,cy+4,b,0x40D0FF,1);
        sys_draw_string(cx-64,cy+32,"R para recomecar",0xFFFF00,1);
    } else if(corrida_fim){
        graphics_fill_rect(cx-150,cy-60,300,120,0x103010);
        Borda(cx-150,cy-60,300,120,0x30A030);
        char b[64];
        if(pista>=N_PISTAS-1){
            sys_draw_string(cx-32,cy-44,"CAMPEAO!",0xFFD700,1);
            s_copy(b,sizeof(b),"TOTAL: "); num_cat(b,sizeof(b),score);
            sys_draw_string(cx-56,cy-16,b,0xFFFFFF,1);
            sys_draw_string(cx-100,cy+30,"ESPACO para jogar de novo",0xFFFF00,1);
        } else {
            sys_draw_string(cx-60,cy-44,"CORRIDA VENCIDA",0xFFFFFF,1);
            b[0]='\0'; s_copy(b,sizeof(b),"POSICAO: "); num_cat(b,sizeof(b),p_posicao);
            sys_draw_string(cx-56,cy-18,b,0xFFD700,1);
            b[0]='\0'; s_copy(b,sizeof(b),"TEMPO: ");
            num_cat(b,sizeof(b),p_tempo/60); s_cat(b,sizeof(b),"s");
            sys_draw_string(cx-52,cy-2,b,0x50D060,1);
            sys_draw_string(cx-104,cy+30,"ESPACO para a proxima pista",0xFFFF00,1);
        }
    }

    Render_Painel();
}

static void Flush_Grafico_Janela(void){
    if(my_app_slot<0||!MyApp.MainWindow) return;
    gui_draw_form((TForm*)MyApp.MainWindow);
    gui_render_form((TForm*)MyApp.MainWindow);
    Render_Game();
    OS_IPC_FlipBuffers(my_app_slot,WIN_W,WIN_H);
}

/* ============================================================================
   [10] IPC
============================================================================ */

typedef struct {
    uint8_t dummy[sizeof(IPC_WINDOW_LIST[0])];
    volatile uint8_t fila_teclado_virtual;
    volatile uint8_t tem_evento_teclado;
} __attribute__((packed)) AppWindowInfoExtended;

static char Obter_Tecla_Entrada(void){
    if(my_app_slot<0) return 0;
    AppWindowInfoExtended* ext=(AppWindowInfoExtended*)&IPC_WINDOW_LIST[my_app_slot];
    if(ext->tem_evento_teclado==1){
        char key=(char)ext->fila_teclado_virtual;
        ext->tem_evento_teclado=0;
        return key;
    }
    return get_key();
}

static void Tratar_Fechamento_Software(void){
    if(my_app_slot<0) return;
    sys_audio_stop();
    if(score>hiscore){ hiscore=score; Salvar_Hiscore(); }
    if(MyApp.MainWindow) gui_set_prop(MyApp.MainWindow,PROP_VISIBLE,0);
    uint32_t* b0=(uint32_t*)(uintptr_t)IPC_WINDOW_LIST[my_app_slot].buffer_ptr_0;
    uint32_t* b1=(uint32_t*)(uintptr_t)IPC_WINDOW_LIST[my_app_slot].buffer_ptr_1;
    if(b0) memset(b0,0,WIN_W*WIN_H*4);
    if(b1) memset(b1,0,WIN_W*WIN_H*4);
    IPC_WINDOW_LIST[my_app_slot].is_active=0;
    sys_sleep(50);
}

/* ============================================================================
   [11] ENTRADA — latch no acelerador e na direcao
============================================================================ */

static void Tratar_Tecla(unsigned char k){
    if(k==0) return;

    if(k=='r'||k=='R'){ Novo_Jogo(); return; }
    if(k=='m'||k=='M'){
        mudo=!mudo;
        if(mudo) sys_audio_stop();
        Msg(mudo?"SOM DESLIGADO":"SOM LIGADO");
        return;
    }
    if(k=='t'||k=='T'){
        p_manual=!p_manual;
        Msg(p_manual?"CAMBIO MANUAL":"CAMBIO AUTOMATICO");
        Tocar(S_MARCHA,0);
        return;
    }
    if(k==' '){
        if(game_over){ Novo_Jogo(); return; }
        if(corrida_fim){
            if(pista>=N_PISTAS-1) Novo_Jogo();
            else Nova_Corrida(pista+1);
            return;
        }
        if(esperando){
            esperando=false;
            acel_ligado=true;      /* ja larga acelerando */
            Tocar(S_INICIO,1);
            Msg("LARGOU!");
            return;
        }
        if(pausado){ pausado=false; Msg("CONTINUANDO"); return; }
        p_nitro_on=true;
        nitro_hold=10;
        return;
    }
    if(k=='p'||k=='P'){
        if(!game_over&&!esperando&&!corrida_fim){
            pausado=!pausado;
            Msg(pausado?"PAUSADO":"CONTINUANDO");
        }
        return;
    }

    if(game_over||esperando||pausado||corrida_fim) return;

    /* W: LIGA o acelerador e mantem. Repeticao so reforca, nunca desliga. */
    if(k=='w'||k=='W'||k==K_UP){
        if(!acel_ligado){
            acel_ligado=true;
            freando=false;
            Msg("ACELERADOR LIGADO");
        }
        freando=false;
        freia_hold=0;
        return;
    }
    /* S: freia e desliga o acelerador */
    if(k=='s'||k=='S'||k==K_DOWN){
        freando=true;
        freia_hold=10;
        acel_ligado=false;
        return;
    }
    /* A/D: latch de direcao. Segurar mantem; toque da alguns frames. */
    if(k=='a'||k=='A'||k==K_LEFT){
        dir_latch=-1;
        dir_toque=10; dir_toque_sinal=-1;
        return;
    }
    if(k=='d'||k=='D'||k==K_RIGHT){
        dir_latch=1;
        dir_toque=10; dir_toque_sinal=1;
        return;
    }
    if(k=='q'||k=='Q'){
        if(p_manual&&p_marcha>1){ p_marcha--; Tocar(S_MARCHA,0); }
        return;
    }
    if(k=='e'||k=='E'){
        if(p_manual&&p_marcha<4){ p_marcha++; Tocar(S_MARCHA,0); }
        return;
    }
}

/* ============================================================================
   [12] MAIN
============================================================================ */

int main(int argc,char** argv){
    (void)argc; (void)argv;

    graphics_init_app(WIN_W,WIN_H);
    wm_init();

    my_app_slot=OS_IPC_RegisterApp(APP_TITLE,WIN_W,WIN_H);
    if(my_app_slot==-1) return -1;

    graphics_set_slot(my_app_slot);
    GUI_InitApplication(&MyApp,my_app_slot,APP_TITLE,WIN_W,WIN_H);
    if(MyApp.MainWindow) gui_set_prop(MyApp.MainWindow,PROP_COLOR,0x0A0E18);

    Gerar_SFX();
    Carregar_Hiscore();
    Novo_Jogo();
    Flush_Grafico_Janela();

    bool ultimo_foco=false;
    static int mouse_down=0,click_quiet=3;
    static int ultimo_x=0,ultimo_y=0;

    /* contador sem evento de direcao: solta o latch quando o driver
       para de mandar repeticao, mas o dir_toque garante o deslocamento
       minimo de cada toque. */
    int dir_sem_evento=0;

    while(1){
        if(IPC_WINDOW_LIST[my_app_slot].is_active==0){
            Tratar_Fechamento_Software();
            break;
        }

        bool focado=(IPC_CONTROL->active_focus_slot==my_app_slot);
        if(focado!=ultimo_foco){
            ultimo_foco=focado;
            if(MyApp.MainWindow) ((TForm*)MyApp.MainWindow)->ActiveFocus=focado;
            if(!focado){
                /* perde o foco: para o carro por seguranca */
                acel_ligado=false;
                freando=false;
                dir_latch=0;
                p_nitro_on=false;
            }
        }

        bool teve_dir=false;
        if(focado){
            char key=Obter_Tecla_Entrada();
            if(key!=0){
                unsigned char k=(unsigned char)key;
                rng_state ^= (uint32_t)k*2654435761u;
                Tratar_Tecla(k);
                if(k=='a'||k=='A'||k==K_LEFT||
                   k=='d'||k=='D'||k==K_RIGHT) teve_dir=true;
            }
        }

        /* solta o latch de direcao apos ~14 frames sem repeticao */
        if(teve_dir) dir_sem_evento=0;
        else if(dir_latch!=0){
            dir_sem_evento++;
            if(dir_sem_evento>14){ dir_latch=0; dir_sem_evento=0; }
        }

        if(IPC_WINDOW_LIST[my_app_slot].has_click_event==1){
            IPC_WINDOW_LIST[my_app_slot].has_click_event=0;
            click_quiet=0;
            if(focado){
                int rx=IPC_WINDOW_LIST[my_app_slot].local_click_x;
                int ry=IPC_WINDOW_LIST[my_app_slot].local_click_y;
                ultimo_x=rx; ultimo_y=ry;
                mouse_down=1;
                if(rx>=GX&&rx<GX+GW&&ry>=GY&&ry<GY+GH){
                    if(esperando){
                        esperando=false;
                        acel_ligado=true;
                        Tocar(S_INICIO,1);
                        Msg("LARGOU!");
                    }
                    else if(corrida_fim){
                        if(pista>=N_PISTAS-1) Novo_Jogo();
                        else Nova_Corrida(pista+1);
                    }
                    else if(!game_over&&!pausado){
                        /* clique move o carro gradualmente, nao salta */
                        float rel=((float)(rx-GX)/(float)GW-0.5f)*2.0f;
                        if(rel<p_x-0.05f){ dir_latch=-1; dir_toque=12; dir_toque_sinal=-1; }
                        else if(rel>p_x+0.05f){ dir_latch=1; dir_toque=12; dir_toque_sinal=1; }
                    }
                }
                events_process_mouse(rx,ry,1,0);
                GUI_ProcessMouseClick(&MyApp,rx,ry);
            }
        } else {
            if(click_quiet<3) click_quiet++;
        }

        if(click_quiet>=3&&mouse_down){
            events_process_mouse(ultimo_x,ultimo_y,0,0);
            GUI_MouseRelease(&MyApp);
            mouse_down=0;
        }

        Update_Game();
        Flush_Grafico_Janela();
        sys_sleep(focado?16:32);
    }

    sys_exit();
    return 0;
}
