/* ============================================================================
   ARKANOID LBF v2.0 - Breakout completo para o LBF-OS64BITS
   
   Janela 900x680, area de jogo 640x520 + painel lateral de status.
   
   RECURSOS
   - 8 fases com layouts desenhados (padroes, piramide, fortaleza, etc)
   - Blocos de 1, 2, 3 golpes e indestrutiveis (prata/ouro)
   - 9 power-ups que caem: Expand, Shrink, Multibola, Laser, Slow,
     Sticky, Vida extra, Pontos bonus, Atravessar
   - Bolas multiplas simultaneas (ate 8)
   - Canhao laser na raquete (power-up L)
   - Fisica com angulo por ponto de impacto e velocidade progressiva
   - High score persistente em ARKANOID.DAT
   - Combo: acertos seguidos sem tocar a raquete multiplicam pontos
   - Particulas na destruicao dos blocos
   - 12 efeitos sonoros sintetizados (AC97 / HDA via sys_audio_play)
   - Pause, mute, restart, controle por teclado E mouse
   
   CONTROLES
     A/D ou setas    mover raquete
     Mouse           mover raquete (arraste na area)
     ESPACO          lancar bola / proxima fase / confirmar
     P               pause
     M               mute
     R               reiniciar
     ESC             solta bola presa (sticky)
   
   AUDIO
   Usa sys_audio_play (buffer PCM 48kHz 16-bit stereo). Os efeitos sao
   gerados uma vez no boot. Um efeito por vez, com prioridade: eventos
   importantes (perder vida, power-up, fase) interrompem os comuns.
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

#define APP_TITLE   "Arkanoid LBF v2.0"

#define WIN_W       900
#define WIN_H       680

/* Area de jogo */
#define GX          20
#define GY          60
#define GW          640
#define GH          560

/* Painel lateral */
#define PX          (GX + GW + 20)
#define PY          GY
#define PW          (WIN_W - PX - 20)

/* Grade de blocos */
#define ROWS        16
#define COLS        13
#define BW          46
#define BH          20
#define BPAD        2
#define GRID_X      (GX + (GW - COLS * BW) / 2)
#define GRID_Y      (GY + 50)

#define MAX_BALLS   8
#define MAX_DROPS   12
#define MAX_SHOTS   8
#define MAX_PARTS   120
#define N_FASES     8

#define BALL_R      5
#define PADDLE_H    12
#define PADDLE_Y    (GY + GH - 40)

#define HS_FILE     "ARKANOID.DAT"

/* Teclas */
#define K_LEFT      19
#define K_RIGHT     20
#define K_UP        17
#define K_DOWN      18
#define K_ESC       27

#define M_PI_F      3.14159265358979f

int my_app_slot = -1;
TGUIEnvironment MyApp;

/* ============================================================================
   [2] TIPOS
============================================================================ */

typedef struct {
    int  hp;          /* 0 = vazio, -1 = indestrutivel */
    int  maxhp;
    uint32_t cor;
    int  pontos;
} Bloco;

typedef struct {
    float x, y, dx, dy;
    bool ativa;
    bool atravessa;
} Bola;

typedef struct {
    float x, y;
    int tipo;
    bool ativo;
} Drop;

typedef struct {
    float x, y;
    bool ativo;
} Tiro;

typedef struct {
    float x, y, dx, dy;
    int vida;
    uint32_t cor;
} Particula;

/* Power-ups */
#define PU_EXPAND   0
#define PU_SHRINK   1
#define PU_MULTI    2
#define PU_LASER    3
#define PU_SLOW     4
#define PU_STICKY   5
#define PU_VIDA     6
#define PU_BONUS    7
#define PU_THRU     8
#define N_PU        9

static const char* pu_nome[N_PU] = {
    "EXPANDIR", "ENCOLHER", "MULTIBOLA", "LASER", "LENTIDAO",
    "GRUDAR", "VIDA +1", "BONUS", "ATRAVESSAR"
};
static const char* pu_letra[N_PU] = { "E","S","M","L","W","G","V","B","T" };
static const uint32_t pu_cor[N_PU] = {
    0x2E8B57, 0xB03030, 0x2D6CDF, 0xD08000, 0x8A2BE2,
    0x20B2AA, 0xFF4080, 0xFFD700, 0x00CED1
};

/* ============================================================================
   [3] ESTADO
============================================================================ */

static Bloco g_blocos[ROWS][COLS];
static Bola  g_bolas[MAX_BALLS];
static Drop  g_drops[MAX_DROPS];
static Tiro  g_tiros[MAX_SHOTS];
static Particula g_parts[MAX_PARTS];

static float paddle_x, paddle_w;
static float paddle_alvo;         /* alvo do mouse */
static bool  usa_mouse = false;

static int vidas, score, fase, hiscore;
static int combo, combo_max;
static int blocos_restantes;

static bool sticky, laser, thru_ativo;
static int  laser_cool;
static float vel_base;

static bool pausado = false;
static bool mudo = false;
static bool game_over = false;
static bool fase_pronta = false;   /* esperando ESPACO para lancar */
static bool fase_limpa = false;
static bool bola_presa = true;

static int tick = 0;
static int msg_timer = 0;
static char msg[64] = "";

static int shake = 0;              /* tremor de tela ao perder vida */

/* Estado das teclas pressionadas (para movimento continuo) */
static bool key_esq = false, key_dir = false;
static int  key_esq_hold = 0, key_dir_hold = 0;

/* ============================================================================
   [4] AUDIO — sintetizador de efeitos
============================================================================ */

#define SFX_CURTO   3000
#define SFX_MEDIO   7000
#define SFX_LONGO   14000

enum {
    S_PADDLE = 0, S_BLOCO, S_BLOCO_DURO, S_PAREDE, S_METAL,
    S_PERDE, S_POWERUP, S_FASE, S_LASER, S_GAMEOVER, S_BONUS, S_VIDA,
    N_SFX
};

static int16_t sfx[N_SFX][SFX_LONGO * 2] __attribute__((aligned(4096)));
static uint32_t sfx_len[N_SFX];

static float msin(float x) {
    while (x >  M_PI_F) x -= 2.0f * M_PI_F;
    while (x < -M_PI_F) x += 2.0f * M_PI_F;
    float x2 = x * x;
    float x3 = x * x2;
    float x5 = x3 * x2;
    float x7 = x5 * x2;
    return x - x3/6.0f + x5/120.0f - x7/5040.0f;
}

static float mcos(float x) { return msin(x + M_PI_F * 0.5f); }

/* ruido deterministico simples */
static uint32_t rng_state = 12345;
static float frand(void) {
    rng_state = rng_state * 1103515245u + 12345u;
    return (float)((rng_state >> 16) & 0x7FFF) / 32767.0f;
}

static void Gerar_SFX(void) {
    const float sr = 48000.0f;

    for (int s = 0; s < N_SFX; s++) {
        int n;
        switch (s) {
            case S_PADDLE: case S_BLOCO: case S_PAREDE:
            case S_BLOCO_DURO: case S_METAL: case S_LASER:
                n = SFX_CURTO; break;
            case S_POWERUP: case S_BONUS: case S_VIDA:
                n = SFX_MEDIO; break;
            default:
                n = SFX_LONGO; break;
        }
        sfx_len[s] = (uint32_t)(n * 4);   /* bytes: n frames * 2 canais * 2 bytes */

        float fase_acc = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)n;
            float env = 1.0f - t;
            float freq, val;

            switch (s) {
                case S_PADDLE:
                    freq = 520.0f + 180.0f * t;
                    env = (1.0f - t) * (1.0f - t);
                    val = msin(fase_acc) * 13000.0f * env;
                    break;
                case S_BLOCO:
                    freq = 1100.0f - 350.0f * t;
                    env = (1.0f - t);
                    val = (msin(fase_acc) * 0.7f + msin(fase_acc * 2.0f) * 0.3f) * 15000.0f * env;
                    break;
                case S_BLOCO_DURO:
                    freq = 700.0f - 150.0f * t;
                    val = (msin(fase_acc) * 0.6f + (frand() - 0.5f) * 0.4f) * 13000.0f * env;
                    break;
                case S_PAREDE:
                    freq = 260.0f;
                    env = (1.0f - t) * (1.0f - t);
                    val = msin(fase_acc) * 11000.0f * env;
                    break;
                case S_METAL:
                    freq = 1800.0f + 400.0f * msin(t * 40.0f);
                    val = (msin(fase_acc) * 0.5f + msin(fase_acc * 1.41f) * 0.5f) * 12000.0f * env;
                    break;
                case S_LASER:
                    freq = 2200.0f - 1600.0f * t;
                    val = (msin(fase_acc) * 0.5f + (frand() - 0.5f) * 0.5f) * 12000.0f * env;
                    break;
                case S_POWERUP:
                    freq = 500.0f + 900.0f * t;
                    val = msin(fase_acc) * 15000.0f * (1.0f - t * 0.6f);
                    break;
                case S_BONUS:
                    freq = 800.0f + 600.0f * msin(t * 25.0f);
                    val = msin(fase_acc) * 14000.0f * env;
                    break;
                case S_VIDA:
                    freq = 600.0f + 400.0f * t + 200.0f * msin(t * 18.0f);
                    val = (msin(fase_acc) + msin(fase_acc * 1.5f) * 0.4f) * 12000.0f * env;
                    break;
                case S_PERDE:
                    freq = 420.0f - 340.0f * t;
                    if (freq < 60.0f) freq = 60.0f;
                    val = (msin(fase_acc) * 0.8f + (frand() - 0.5f) * 0.2f) * 17000.0f * env;
                    break;
                case S_FASE: {
                    /* arpejo ascendente */
                    int degrau = (int)(t * 6.0f);
                    float base = 440.0f;
                    float mult[] = {1.0f, 1.25f, 1.5f, 2.0f, 2.5f, 3.0f};
                    freq = base * mult[degrau > 5 ? 5 : degrau];
                    float local = (t * 6.0f) - (float)degrau;
                    val = msin(fase_acc) * 16000.0f * (1.0f - local * 0.5f);
                    break;
                }
                case S_GAMEOVER: {
                    int degrau = (int)(t * 4.0f);
                    float mult[] = {1.0f, 0.8f, 0.65f, 0.5f};
                    freq = 400.0f * mult[degrau > 3 ? 3 : degrau];
                    float local = (t * 4.0f) - (float)degrau;
                    val = (msin(fase_acc) * 0.7f + msin(fase_acc * 0.5f) * 0.3f)
                          * 17000.0f * (1.0f - local * 0.4f);
                    break;
                }
                default:
                    freq = 440.0f; val = 0.0f; break;
            }

            fase_acc += (2.0f * M_PI_F * freq) / sr;
            if (fase_acc > 2.0f * M_PI_F) fase_acc -= 2.0f * M_PI_F;

            int16_t v = (int16_t)val;
            sfx[s][i*2]   = v;
            sfx[s][i*2+1] = v;
        }
    }
}

static int sfx_cool = 0;
static int sfx_prio_atual = 0;
static int sfx_busy_frames = 0;

/* prio: 0 comum (nao interrompe), 1 medio, 2 alto (sempre toca) */
static void Tocar(int id, int prio) {
    if (mudo) return;
    if (id < 0 || id >= N_SFX) return;

    if (sfx_busy_frames > 0 && prio < sfx_prio_atual) return;
    if (sfx_cool > 0 && prio == 0) return;

    if (sfx_busy_frames > 0) sys_audio_stop();

    sys_audio_play(sfx[id], sfx_len[id], false);
    sfx_prio_atual = prio;
    sfx_cool = (prio == 0) ? 2 : 0;

    /* frames aproximados que o efeito ocupa (a 60fps) */
    int frames = (int)(sfx_len[id] / 4 / 800);
    if (frames < 2) frames = 2;
    if (frames > 20) frames = 20;
    sfx_busy_frames = frames;
}

static void Audio_Tick(void) {
    if (sfx_cool > 0) sfx_cool--;
    if (sfx_busy_frames > 0) {
        sfx_busy_frames--;
        if (sfx_busy_frames == 0) sfx_prio_atual = 0;
    }
}

/* ============================================================================
   [5] HELPERS
============================================================================ */

static void s_copy(char* out, size_t n, const char* in) {
    if (!out || n == 0) return;
    if (!in) in = "";
    strncpy(out, in, n - 1);
    out[n - 1] = '\0';
}

static void s_cat(char* out, size_t n, const char* in) {
    if (!out || n == 0 || !in) return;
    size_t used = strlen(out);
    if (used >= n - 1) return;
    strncat(out, in, n - used - 1);
    out[n - 1] = '\0';
}

static void num_cat(char* out, size_t n, int v) {
    char b[16];
    itoa((uint64_t)(uint32_t)v, b, 10);
    s_cat(out, n, b);
}

static float fmin(float a, float b) { return a < b ? a : b; }
static float fmax(float a, float b) { return a > b ? a : b; }
static float fabsf_(float a) { return a < 0 ? -a : a; }

static void Msg(const char* m) {
    s_copy(msg, sizeof(msg), m);
    msg_timer = 90;
}

/* Escurece/clareia uma cor */
static uint32_t Cor_Shade(uint32_t c, int delta) {
    int r = (int)((c >> 16) & 0xFF) + delta;
    int g = (int)((c >> 8) & 0xFF) + delta;
    int b = (int)(c & 0xFF) + delta;
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (b < 0) b = 0; if (b > 255) b = 255;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

/* ============================================================================
   [6] HIGH SCORE
============================================================================ */

static void Carregar_Hiscore(void) {
    hiscore = 0;
    file_info_t fi;
    if (sys_fat_stat(HS_FILE, &fi) != 0) return;
    if (fi.size < 4 || fi.size > 64) return;

    char buf[64];
    int n = sys_fat_read(HS_FILE, buf, fi.size);
    if (n < 4) return;
    buf[n] = '\0';
    hiscore = atoi(buf);
    if (hiscore < 0) hiscore = 0;
}

static void Salvar_Hiscore(void) {
    char buf[32];
    buf[0] = '\0';
    num_cat(buf, sizeof(buf), hiscore);
    s_cat(buf, sizeof(buf), "\n");
    sys_fat_write(HS_FILE, buf, (uint32_t)strlen(buf));
}

/* ============================================================================
   [7] FASES — layouts desenhados
   
   Cada caractere define o bloco:
     '.' vazio    '1'..'3' golpes    '#' indestrutivel
     'a'..'g' cor com 1 golpe
============================================================================ */

static const char* g_layout[N_FASES][ROWS] = {
    /* FASE 1 — classico em faixas */
    {
        ".............",
        ".............",
        "1111111111111",
        "2222222222222",
        "aaaaaaaaaaaaa",
        "bbbbbbbbbbbbb",
        "ccccccccccccc",
        ".............",
        NULL
    },
    /* FASE 2 — piramide */
    {
        ".............",
        "......3......",
        ".....222.....",
        "....11111....",
        "...aaaaaaa...",
        "..bbbbbbbbb..",
        ".ccccccccccc.",
        "ddddddddddddd",
        ".............",
        NULL
    },
    /* FASE 3 — fortaleza com muros */
    {
        ".............",
        "#...........#",
        "#.222222222.#",
        "#.2.......2.#",
        "#.2.aaaaa.2.#",
        "#.2.a...a.2.#",
        "#.2.aaaaa.2.#",
        "#.2.......2.#",
        "#.222222222.#",
        "#...........#",
        ".............",
        NULL
    },
    /* FASE 4 — xadrez denso */
    {
        ".............",
        "1.2.1.2.1.2.1",
        ".2.1.2.1.2.1.",
        "a.b.a.b.a.b.a",
        ".b.a.b.a.b.a.",
        "2.3.2.3.2.3.2",
        ".3.2.3.2.3.2.",
        "c.d.c.d.c.d.c",
        ".d.c.d.c.d.c.",
        ".............",
        NULL
    },
    /* FASE 5 — diamante */
    {
        ".............",
        "......#......",
        ".....3a3.....",
        "....3bbb3....",
        "...3ccccc3...",
        "..3ddddddd3..",
        "...3eeeee3...",
        "....3fff3....",
        ".....3g3.....",
        "......#......",
        ".............",
        NULL
    },
    /* FASE 6 — corredores com prata */
    {
        ".............",
        "#############",
        ".............",
        "3333333333333",
        ".............",
        "##.##.##.##.#",
        ".............",
        "2222222222222",
        ".............",
        "aaaaaaaaaaaaa",
        ".............",
        NULL
    },
    /* FASE 7 — invasor */
    {
        ".............",
        "..3.......3..",
        "...3.....3...",
        "..222222222..",
        ".22.22222.22.",
        "2222222222222",
        "2.222222222.2",
        "2.2.......2.2",
        "...aa...aa...",
        ".............",
        NULL
    },
    /* FASE 8 — final: tudo duro */
    {
        ".............",
        "#3#3#3#3#3#3#",
        "3#3#3#3#3#3#3",
        "#2#2#2#2#2#2#",
        "2#2#2#2#2#2#2",
        "#3#3#3#3#3#3#",
        "3#3#3#3#3#3#3",
        "#2#2#2#2#2#2#",
        "2#2#2#2#2#2#2",
        ".............",
        NULL
    }
};

static uint32_t Cor_Letra(char c) {
    switch (c) {
        case 'a': return 0xE04040;
        case 'b': return 0xE0A020;
        case 'c': return 0x40C040;
        case 'd': return 0x4080E0;
        case 'e': return 0xA040D0;
        case 'f': return 0x20C0C0;
        case 'g': return 0xE060A0;
        default:  return 0xC0C0C0;
    }
}

static void Montar_Fase(int f) {
    if (f < 1) f = 1;
    if (f > N_FASES) f = N_FASES;
    const char** lay = g_layout[f - 1];

    blocos_restantes = 0;

    for (int r = 0; r < ROWS; r++) {
        const char* linha = (lay[r] != NULL) ? lay[r] : ".............";
        for (int c = 0; c < COLS; c++) {
            Bloco* b = &g_blocos[r][c];
            char ch = linha[c];
            if (!ch) ch = '.';

            b->hp = 0; b->maxhp = 0; b->cor = 0; b->pontos = 0;

            if (ch == '.') continue;

            if (ch == '#') {
                b->hp = -1; b->maxhp = -1;
                b->cor = (f >= 6) ? 0xD4AF37 : 0xA8A8A8;
                b->pontos = 0;
                continue;
            }

            if (ch >= '1' && ch <= '3') {
                b->hp = ch - '0';
                b->maxhp = b->hp;
                b->cor = (b->hp == 3) ? 0x8090B0 : (b->hp == 2) ? 0xC07030 : 0x40A060;
                b->pontos = 50 * b->hp;
            } else {
                b->hp = 1; b->maxhp = 1;
                b->cor = Cor_Letra(ch);
                b->pontos = 60;
            }
            blocos_restantes++;
        }
    }
}

/* ============================================================================
   [8] ENTIDADES
============================================================================ */

static void Limpar_Entidades(void) {
    for (int i = 0; i < MAX_BALLS; i++) g_bolas[i].ativa = false;
    for (int i = 0; i < MAX_DROPS; i++) g_drops[i].ativo = false;
    for (int i = 0; i < MAX_SHOTS; i++) g_tiros[i].ativo = false;
    for (int i = 0; i < MAX_PARTS; i++) g_parts[i].vida = 0;
}

static void Spawn_Particulas(float cx, float cy, uint32_t cor, int n) {
    for (int k = 0; k < n; k++) {
        for (int i = 0; i < MAX_PARTS; i++) {
            if (g_parts[i].vida > 0) continue;
            g_parts[i].x = cx;
            g_parts[i].y = cy;
            float ang = frand() * 2.0f * M_PI_F;
            float spd = 1.0f + frand() * 3.0f;
            g_parts[i].dx = mcos(ang) * spd;
            g_parts[i].dy = msin(ang) * spd - 1.0f;
            g_parts[i].vida = 14 + (int)(frand() * 12.0f);
            g_parts[i].cor = cor;
            break;
        }
    }
}

static void Reset_Bola_Presa(void) {
    for (int i = 0; i < MAX_BALLS; i++) g_bolas[i].ativa = false;
    g_bolas[0].ativa = true;
    g_bolas[0].x = paddle_x + paddle_w * 0.5f;
    g_bolas[0].y = PADDLE_Y - BALL_R - 1;
    g_bolas[0].dx = 0;
    g_bolas[0].dy = 0;
    g_bolas[0].atravessa = false;
    bola_presa = true;
    fase_pronta = true;
}

static void Lancar_Bola(void) {
    if (!bola_presa) return;
    bola_presa = false;
    fase_pronta = false;
    float ang = (-0.5f + frand()) * 0.8f;   /* leve variacao */
    g_bolas[0].dx = msin(ang) * vel_base;
    g_bolas[0].dy = -mcos(ang) * vel_base;
    Tocar(S_PADDLE, 0);
}

static void Nova_Fase(int f) {
    fase = f;
    Montar_Fase(f);
    Limpar_Entidades();

    paddle_w = 90;
    paddle_x = GX + GW * 0.5f - paddle_w * 0.5f;
    paddle_alvo = paddle_x;

    sticky = false; laser = false; thru_ativo = false;
    laser_cool = 0;
    combo = 0;
    vel_base = 4.2f + (float)(f - 1) * 0.35f;
    if (vel_base > 7.5f) vel_base = 7.5f;

    fase_limpa = false;
    Reset_Bola_Presa();

    char m[64];
    s_copy(m, sizeof(m), "FASE ");
    num_cat(m, sizeof(m), fase);
    Msg(m);
}

static void Novo_Jogo(void) {
    vidas = 3;
    score = 0;
    combo = 0; combo_max = 0;
    game_over = false;
    pausado = false;
    shake = 0;
    Nova_Fase(1);
    Msg("BOA SORTE!");
}

static void Perder_Vida(void) {
    vidas--;
    combo = 0;
    shake = 12;
    sticky = false; laser = false; thru_ativo = false;
    paddle_w = 90;

    if (vidas <= 0) {
        game_over = true;
        Tocar(S_GAMEOVER, 2);
        if (score > hiscore) {
            hiscore = score;
            Salvar_Hiscore();
            Msg("NOVO RECORDE!");
        }
    } else {
        Tocar(S_PERDE, 2);
        Limpar_Entidades();
        Reset_Bola_Presa();
        Msg("VIDA PERDIDA");
    }
}

static void Spawn_Drop(float x, float y) {
    /* chance de cair: ~22% */
    if (frand() > 0.22f) return;

    for (int i = 0; i < MAX_DROPS; i++) {
        if (g_drops[i].ativo) continue;
        g_drops[i].ativo = true;
        g_drops[i].x = x;
        g_drops[i].y = y;
        /* distribuicao: vida e bonus mais raros */
        float r = frand();
        int t;
        if (r < 0.16f)      t = PU_EXPAND;
        else if (r < 0.28f) t = PU_MULTI;
        else if (r < 0.42f) t = PU_LASER;
        else if (r < 0.54f) t = PU_SLOW;
        else if (r < 0.66f) t = PU_STICKY;
        else if (r < 0.76f) t = PU_THRU;
        else if (r < 0.86f) t = PU_SHRINK;
        else if (r < 0.95f) t = PU_BONUS;
        else                t = PU_VIDA;
        g_drops[i].tipo = t;
        return;
    }
}

static void Aplicar_Powerup(int t) {
    char m[80];
    s_copy(m, sizeof(m), pu_nome[t]);

    switch (t) {
        case PU_EXPAND:
            paddle_w += 26;
            if (paddle_w > 180) paddle_w = 180;
            Tocar(S_POWERUP, 1);
            break;
        case PU_SHRINK:
            paddle_w -= 22;
            if (paddle_w < 46) paddle_w = 46;
            Tocar(S_BLOCO_DURO, 1);
            break;
        case PU_MULTI: {
            /* duplica as bolas ativas ate o limite */
            int criadas = 0;
            for (int i = 0; i < MAX_BALLS && criadas < 3; i++) {
                if (!g_bolas[i].ativa) continue;
                for (int j = 0; j < MAX_BALLS; j++) {
                    if (g_bolas[j].ativa) continue;
                    g_bolas[j] = g_bolas[i];
                    float ang = (frand() - 0.5f) * 1.2f;
                    float dx = g_bolas[i].dx, dy = g_bolas[i].dy;
                    g_bolas[j].dx = dx * mcos(ang) - dy * msin(ang);
                    g_bolas[j].dy = dx * msin(ang) + dy * mcos(ang);
                    criadas++;
                    break;
                }
            }
            Tocar(S_POWERUP, 1);
            break;
        }
        case PU_LASER:
            laser = true;
            Tocar(S_POWERUP, 1);
            break;
        case PU_SLOW:
            for (int i = 0; i < MAX_BALLS; i++) {
                if (!g_bolas[i].ativa) continue;
                g_bolas[i].dx *= 0.72f;
                g_bolas[i].dy *= 0.72f;
            }
            Tocar(S_POWERUP, 1);
            break;
        case PU_STICKY:
            sticky = true;
            Tocar(S_POWERUP, 1);
            break;
        case PU_VIDA:
            vidas++;
            if (vidas > 9) vidas = 9;
            Tocar(S_VIDA, 2);
            break;
        case PU_BONUS:
            score += 500;
            Tocar(S_BONUS, 1);
            break;
        case PU_THRU:
            thru_ativo = true;
            for (int i = 0; i < MAX_BALLS; i++)
                if (g_bolas[i].ativa) g_bolas[i].atravessa = true;
            Tocar(S_POWERUP, 1);
            break;
    }
    Msg(m);
}

static void Atirar(void) {
    if (!laser || laser_cool > 0) return;
    int feitos = 0;
    for (int i = 0; i < MAX_SHOTS && feitos < 2; i++) {
        if (g_tiros[i].ativo) continue;
        g_tiros[i].ativo = true;
        g_tiros[i].x = paddle_x + (feitos == 0 ? 6 : paddle_w - 6);
        g_tiros[i].y = PADDLE_Y - 4;
        feitos++;
    }
    if (feitos) {
        laser_cool = 12;
        Tocar(S_LASER, 0);
    }
}

/* ============================================================================
   [9] COLISAO E FISICA
============================================================================ */

/* Devolve true se destruiu o bloco */
static bool Bater_Bloco(int r, int c, float bx, float by) {
    Bloco* b = &g_blocos[r][c];
    if (b->hp == 0) return false;

    float cx = GRID_X + c * BW + BW * 0.5f;
    float cy = GRID_Y + r * BH + BH * 0.5f;

    if (b->hp < 0) {
        /* indestrutivel: so faisca */
        Tocar(S_METAL, 0);
        Spawn_Particulas(bx, by, 0xFFFFFF, 3);
        return false;
    }

    b->hp--;
    if (b->hp > 0) {
        b->cor = Cor_Shade(b->cor, -28);
        Tocar(S_BLOCO_DURO, 0);
        Spawn_Particulas(bx, by, b->cor, 4);
        score += 10;
        return false;
    }

    /* destruiu */
    Spawn_Particulas(cx, cy, b->cor, 9);
    b->hp = 0;
    blocos_restantes--;

    combo++;
    if (combo > combo_max) combo_max = combo;
    int mult = 1 + (combo / 4);
    if (mult > 5) mult = 5;
    score += b->pontos * mult;

    Tocar(S_BLOCO, 0);
    Spawn_Drop(cx, cy);
    return true;
}

static void Colisao_Blocos(Bola* b) {
    /* varre so a faixa de linhas proxima da bola */
    int r0 = (int)((b->y - BALL_R - GRID_Y) / BH) - 1;
    int r1 = (int)((b->y + BALL_R - GRID_Y) / BH) + 1;
    int c0 = (int)((b->x - BALL_R - GRID_X) / BW) - 1;
    int c1 = (int)((b->x + BALL_R - GRID_X) / BW) + 1;
    if (r0 < 0) r0 = 0; if (r1 >= ROWS) r1 = ROWS - 1;
    if (c0 < 0) c0 = 0; if (c1 >= COLS) c1 = COLS - 1;

    for (int r = r0; r <= r1; r++) {
        for (int c = c0; c <= c1; c++) {
            if (g_blocos[r][c].hp == 0) continue;

            float bx = GRID_X + c * BW + BPAD;
            float by = GRID_Y + r * BH + BPAD;
            float bw = BW - BPAD * 2;
            float bh = BH - BPAD * 2;

            if (b->x + BALL_R <= bx || b->x - BALL_R >= bx + bw) continue;
            if (b->y + BALL_R <= by || b->y - BALL_R >= by + bh) continue;

            bool destruiu = Bater_Bloco(r, c, b->x, b->y);

            /* atravessar: nao ricocheteia em bloco destrutivel morto */
            if (b->atravessa && destruiu) continue;

            /* ricochete pelo menor overlap */
            float ox = fmin(b->x + BALL_R, bx + bw) - fmax(b->x - BALL_R, bx);
            float oy = fmin(b->y + BALL_R, by + bh) - fmax(b->y - BALL_R, by);

            if (ox < oy) {
                b->dx = -b->dx;
                b->x += (b->dx > 0) ? ox : -ox;
            } else {
                b->dy = -b->dy;
                b->y += (b->dy > 0) ? oy : -oy;
            }
            return;   /* uma colisao por frame */
        }
    }
}

static void Update_Bolas(void) {
    int ativas = 0;

    for (int i = 0; i < MAX_BALLS; i++) {
        Bola* b = &g_bolas[i];
        if (!b->ativa) continue;

        if (bola_presa && i == 0) {
            b->x = paddle_x + paddle_w * 0.5f;
            b->y = PADDLE_Y - BALL_R - 1;
            ativas++;
            continue;
        }

        /* sub-passos para nao atravessar bloco em alta velocidade */
        int passos = 2;
        float pdx = b->dx / (float)passos;
        float pdy = b->dy / (float)passos;

        for (int s = 0; s < passos; s++) {
            b->x += pdx;
            b->y += pdy;

            /* paredes */
            if (b->x - BALL_R <= GX) {
                b->x = GX + BALL_R;
                b->dx = fabsf_(b->dx);
                pdx = fabsf_(pdx);
                Tocar(S_PAREDE, 0);
            } else if (b->x + BALL_R >= GX + GW) {
                b->x = GX + GW - BALL_R;
                b->dx = -fabsf_(b->dx);
                pdx = -fabsf_(pdx);
                Tocar(S_PAREDE, 0);
            }
            if (b->y - BALL_R <= GY) {
                b->y = GY + BALL_R;
                b->dy = fabsf_(b->dy);
                pdy = fabsf_(pdy);
                Tocar(S_PAREDE, 0);
            }

            /* raquete */
            if (b->dy > 0 &&
                b->y + BALL_R >= PADDLE_Y && b->y - BALL_R <= PADDLE_Y + PADDLE_H &&
                b->x >= paddle_x - BALL_R && b->x <= paddle_x + paddle_w + BALL_R) {

                b->y = PADDLE_Y - BALL_R;
                float hit = (b->x - (paddle_x + paddle_w * 0.5f)) / (paddle_w * 0.5f);
                if (hit < -1.0f) hit = -1.0f;
                if (hit >  1.0f) hit =  1.0f;

                float ang = hit * 1.05f;          /* ate ~60 graus */
                float spd = vel_base;
                /* acelera levemente a cada rebatida, com teto */
                float atual = fabsf_(b->dx) + fabsf_(b->dy);
                if (atual < vel_base * 1.6f) spd = atual * 0.52f + 0.15f;
                if (spd < vel_base) spd = vel_base;
                if (spd > 9.0f) spd = 9.0f;

                b->dx = msin(ang) * spd;
                b->dy = -mcos(ang) * spd;
                pdx = b->dx / (float)passos;
                pdy = b->dy / (float)passos;

                combo = 0;
                Tocar(S_PADDLE, 0);

                if (sticky) {
                    /* prende só esta bola; vira a "presa" se for a unica */
                    b->dx = 0; b->dy = 0;
                    int outras = 0;
                    for (int k = 0; k < MAX_BALLS; k++)
                        if (g_bolas[k].ativa && k != i) outras++;
                    if (outras == 0) {
                        bola_presa = true;
                        fase_pronta = true;
                        /* move para o indice 0 para o codigo de presa funcionar */
                        if (i != 0) { g_bolas[0] = *b; b->ativa = false; }
                    }
                    return;
                }
            }

            Colisao_Blocos(b);
        }

        /* caiu */
        if (b->y - BALL_R > GY + GH) {
            b->ativa = false;
            continue;
        }
        ativas++;
    }

    if (ativas == 0 && !game_over && !fase_limpa) Perder_Vida();
}

static void Update_Drops(void) {
    for (int i = 0; i < MAX_DROPS; i++) {
        Drop* d = &g_drops[i];
        if (!d->ativo) continue;
        d->y += 2.6f;

        if (d->y > GY + GH) { d->ativo = false; continue; }

        /* pega com a raquete */
        if (d->y + 8 >= PADDLE_Y && d->y <= PADDLE_Y + PADDLE_H &&
            d->x + 8 >= paddle_x && d->x - 8 <= paddle_x + paddle_w) {
            d->ativo = false;
            Aplicar_Powerup(d->tipo);
        }
    }
}

static void Update_Tiros(void) {
    if (laser_cool > 0) laser_cool--;

    for (int i = 0; i < MAX_SHOTS; i++) {
        Tiro* t = &g_tiros[i];
        if (!t->ativo) continue;
        t->y -= 9.0f;
        if (t->y < GY) { t->ativo = false; continue; }

        int c = (int)((t->x - GRID_X) / BW);
        int r = (int)((t->y - GRID_Y) / BH);
        if (r < 0 || r >= ROWS || c < 0 || c >= COLS) continue;
        if (g_blocos[r][c].hp == 0) continue;

        Bater_Bloco(r, c, t->x, t->y);
        t->ativo = false;
    }
}

static void Update_Particulas(void) {
    for (int i = 0; i < MAX_PARTS; i++) {
        Particula* p = &g_parts[i];
        if (p->vida <= 0) continue;
        p->x += p->dx;
        p->y += p->dy;
        p->dy += 0.22f;
        p->vida--;
    }
}

static void Update_Paddle(void) {
    float vel = 11.0f;

    if (usa_mouse) {
        float alvo = paddle_alvo - paddle_w * 0.5f;
        float dif = alvo - paddle_x;
        if (dif > vel) dif = vel;
        if (dif < -vel) dif = -vel;
        paddle_x += dif;
    } else {
        if (key_esq) paddle_x -= vel;
        if (key_dir) paddle_x += vel;
    }

    if (paddle_x < GX + 2) paddle_x = GX + 2;
    if (paddle_x + paddle_w > GX + GW - 2) paddle_x = GX + GW - 2 - paddle_w;
}

static void Update_Game(void) {
    tick++;
    Audio_Tick();
    if (msg_timer > 0) msg_timer--;
    if (shake > 0) shake--;

    /* decaimento do hold das teclas: se nao chegar repeticao, solta */
    if (key_esq_hold > 0) { key_esq_hold--; if (key_esq_hold == 0) key_esq = false; }
    if (key_dir_hold > 0) { key_dir_hold--; if (key_dir_hold == 0) key_dir = false; }

    Update_Particulas();

    if (pausado || game_over || fase_limpa) return;

    Update_Paddle();
    Update_Bolas();
    Update_Drops();
    Update_Tiros();

    if (blocos_restantes <= 0 && !fase_limpa) {
        fase_limpa = true;
        score += 1000 + vidas * 200;
        Tocar(S_FASE, 2);
        if (score > hiscore) { hiscore = score; Salvar_Hiscore(); }
        Msg("FASE CONCLUIDA!");
    }
}

/* ============================================================================
   [10] RENDER
============================================================================ */

static void Draw_Bloco(int x, int y, int w, int h, uint32_t cor, int hp, int maxhp) {
    graphics_fill_rect(x, y, w, h, cor);
    /* bisel classico */
    graphics_fill_rect(x, y, w, 2, Cor_Shade(cor, 55));
    graphics_fill_rect(x, y, 2, h, Cor_Shade(cor, 35));
    graphics_fill_rect(x, y + h - 2, w, 2, Cor_Shade(cor, -55));
    graphics_fill_rect(x + w - 2, y, 2, h, Cor_Shade(cor, -35));

    /* marca de dano: riscos quando hp < maxhp */
    if (maxhp > 1 && hp < maxhp) {
        uint32_t esc = Cor_Shade(cor, -70);
        int n = maxhp - hp;
        for (int k = 0; k < n && k < 2; k++) {
            int lx = x + 8 + k * 14;
            graphics_fill_rect(lx, y + 4, 2, h - 8, esc);
            graphics_fill_rect(lx + 3, y + 6, 2, h - 12, esc);
        }
    }
    /* indestrutivel: brilho metalico */
    if (maxhp < 0) {
        graphics_fill_rect(x + 4, y + 4, w - 8, 2, Cor_Shade(cor, 70));
        graphics_fill_rect(x + 4, y + h - 6, w - 8, 1, Cor_Shade(cor, -40));
    }
}

static void Render_Painel(void) {
    graphics_fill_rect(PX, PY, PW, GH, 0x101828);
    graphics_draw_rect(PX, PY, PW, GH, 0x405070);

    int y = PY + 12;
    char b[80];

    sys_draw_string(PX + 12, y, "ARKANOID", 0xFFD700, 1); y += 14;
    sys_draw_string(PX + 12, y, "LBF v2.0", 0x607090, 1); y += 24;

    sys_draw_string(PX + 12, y, "PONTOS", 0x8090A0, 1); y += 12;
    b[0] = '\0'; num_cat(b, sizeof(b), score);
    sys_draw_string(PX + 12, y, b, 0xFFFFFF, 1); y += 20;

    sys_draw_string(PX + 12, y, "RECORDE", 0x8090A0, 1); y += 12;
    b[0] = '\0'; num_cat(b, sizeof(b), hiscore);
    sys_draw_string(PX + 12, y, b, 0xFFD700, 1); y += 20;

    sys_draw_string(PX + 12, y, "FASE", 0x8090A0, 1); y += 12;
    b[0] = '\0'; num_cat(b, sizeof(b), fase);
    s_cat(b, sizeof(b), " / "); num_cat(b, sizeof(b), N_FASES);
    sys_draw_string(PX + 12, y, b, 0x00E0FF, 1); y += 20;

    sys_draw_string(PX + 12, y, "VIDAS", 0x8090A0, 1); y += 12;
    for (int i = 0; i < vidas && i < 9; i++)
        graphics_fill_rect(PX + 12 + i * 14, y, 10, 8, 0xFF4060);
    y += 20;

    sys_draw_string(PX + 12, y, "COMBO", 0x8090A0, 1); y += 12;
    b[0] = '\0';
    num_cat(b, sizeof(b), combo);
    if (combo >= 4) {
        int mult = 1 + combo / 4; if (mult > 5) mult = 5;
        s_cat(b, sizeof(b), "  x"); num_cat(b, sizeof(b), mult);
    }
    sys_draw_string(PX + 12, y, b, combo >= 4 ? 0xFF8000 : 0xC0C0C0, 1); y += 20;

    sys_draw_string(PX + 12, y, "TIJOLOS", 0x8090A0, 1); y += 12;
    b[0] = '\0'; num_cat(b, sizeof(b), blocos_restantes);
    sys_draw_string(PX + 12, y, b, 0xC0C0C0, 1); y += 24;

    /* poderes ativos */
    sys_draw_string(PX + 12, y, "ATIVOS", 0x8090A0, 1); y += 14;
    int ny = y;
    if (laser)      { sys_draw_string(PX + 12, ny, "LASER", 0xD08000, 1); ny += 12; }
    if (sticky)     { sys_draw_string(PX + 12, ny, "GRUDAR", 0x20B2AA, 1); ny += 12; }
    if (thru_ativo) { sys_draw_string(PX + 12, ny, "ATRAVESSA", 0x00CED1, 1); ny += 12; }
    if (ny == y)    { sys_draw_string(PX + 12, ny, "(nenhum)", 0x506070, 1); ny += 12; }
    y = ny + 12;

    /* legenda dos power-ups */
    sys_draw_string(PX + 12, y, "POWER-UPS", 0x8090A0, 1); y += 14;
    for (int i = 0; i < N_PU; i++) {
        graphics_fill_rect(PX + 12, y, 10, 9, pu_cor[i]);
        sys_draw_string(PX + 14, y + 1, pu_letra[i], 0x000000, 1);
        sys_draw_string(PX + 28, y + 1, pu_nome[i], 0x90A0B0, 1);
        y += 12;
    }

    y += 10;
    sys_draw_string(PX + 12, y, "A/D ou mouse", 0x607080, 1); y += 12;
    sys_draw_string(PX + 12, y, "ESPACO lanca", 0x607080, 1); y += 12;
    sys_draw_string(PX + 12, y, "F tiro  P pause", 0x607080, 1); y += 12;
    sys_draw_string(PX + 12, y, "M som  R restart", 0x607080, 1); y += 14;

    sys_draw_string(PX + 12, y, mudo ? "SOM: OFF" : "SOM: ON",
                    mudo ? 0x804040 : 0x40A060, 1);
}

static void Render_Game(void) {
    int sx = 0, sy = 0;
    if (shake > 0) {
        sx = (int)((frand() - 0.5f) * (float)shake * 0.6f);
        sy = (int)((frand() - 0.5f) * (float)shake * 0.6f);
    }

    /* fundo da arena com gradiente simulado por faixas */
    for (int i = 0; i < 8; i++) {
        uint32_t c = 0x080C18 + (uint32_t)(i * 2) * 0x010102;
        graphics_fill_rect(GX, GY + i * (GH / 8), GW, GH / 8, c);
    }
    graphics_draw_rect(GX - 2, GY - 2, GW + 4, GH + 4, 0x506890);
    graphics_draw_rect(GX - 1, GY - 1, GW + 2, GH + 2, 0x283848);

    /* blocos */
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            Bloco* b = &g_blocos[r][c];
            if (b->hp == 0) continue;
            Draw_Bloco(GRID_X + c * BW + BPAD + sx, GRID_Y + r * BH + BPAD + sy,
                       BW - BPAD * 2, BH - BPAD * 2, b->cor, b->hp, b->maxhp);
        }
    }

    /* particulas */
    for (int i = 0; i < MAX_PARTS; i++) {
        Particula* p = &g_parts[i];
        if (p->vida <= 0) continue;
        int sz = (p->vida > 10) ? 3 : 2;
        graphics_fill_rect((int)p->x + sx, (int)p->y + sy, sz, sz, p->cor);
    }

    /* drops */
    for (int i = 0; i < MAX_DROPS; i++) {
        Drop* d = &g_drops[i];
        if (!d->ativo) continue;
        int dx = (int)d->x - 9 + sx, dy = (int)d->y - 5 + sy;
        graphics_fill_rect(dx, dy, 18, 11, pu_cor[d->tipo]);
        graphics_fill_rect(dx, dy, 18, 2, Cor_Shade(pu_cor[d->tipo], 60));
        graphics_draw_rect(dx, dy, 18, 11, 0x000000);
        sys_draw_string(dx + 6, dy + 2, pu_letra[d->tipo], 0x000000, 1);
    }

    /* tiros */
    for (int i = 0; i < MAX_SHOTS; i++) {
        Tiro* t = &g_tiros[i];
        if (!t->ativo) continue;
        graphics_fill_rect((int)t->x - 1 + sx, (int)t->y + sy, 3, 10, 0xFFE040);
        graphics_fill_rect((int)t->x + sx, (int)t->y + 2 + sy, 1, 6, 0xFFFFFF);
    }

    /* raquete */
    int px = (int)paddle_x + sx, py = PADDLE_Y + sy;
    int pw = (int)paddle_w;
    uint32_t base = laser ? 0xD08000 : (sticky ? 0x20B2AA : 0x4080D0);
    graphics_fill_rect(px, py, pw, PADDLE_H, base);
    graphics_fill_rect(px, py, pw, 3, Cor_Shade(base, 70));
    graphics_fill_rect(px, py + PADDLE_H - 3, pw, 3, Cor_Shade(base, -60));
    graphics_fill_rect(px + 2, py + 3, 4, PADDLE_H - 6, 0xE0E0E0);
    graphics_fill_rect(px + pw - 6, py + 3, 4, PADDLE_H - 6, 0xE0E0E0);
    if (laser) {
        graphics_fill_rect(px + 4, py - 4, 4, 4, 0xFFE040);
        graphics_fill_rect(px + pw - 8, py - 4, 4, 4, 0xFFE040);
    }

    /* bolas */
    for (int i = 0; i < MAX_BALLS; i++) {
        Bola* b = &g_bolas[i];
        if (!b->ativa) continue;
        int bx = (int)b->x - BALL_R + sx, by = (int)b->y - BALL_R + sy;
        uint32_t cb = b->atravessa ? 0x00FFD0 : 0xFFFFFF;
        graphics_fill_rect(bx + 1, by, BALL_R * 2 - 2, BALL_R * 2, cb);
        graphics_fill_rect(bx, by + 1, BALL_R * 2, BALL_R * 2 - 2, cb);
        graphics_fill_rect(bx + 2, by + 2, 3, 3, 0xFFFFFF);
    }

    /* mensagem temporaria no topo da arena */
    if (msg_timer > 0) {
        int tw = (int)strlen(msg) * 8;
        int mx = GX + (GW - tw) / 2;
        graphics_fill_rect(mx - 8, GY + 8, tw + 16, 16, 0x000000);
        sys_draw_string(mx, GY + 12, msg, 0xFFD700, 1);
    }

    /* overlays */
    if (pausado) {
        graphics_fill_rect(GX + GW/2 - 110, GY + GH/2 - 30, 220, 60, 0x102040);
        graphics_draw_rect(GX + GW/2 - 110, GY + GH/2 - 30, 220, 60, 0x4080D0);
        sys_draw_string(GX + GW/2 - 44, GY + GH/2 - 16, "PAUSADO", 0xFFFFFF, 1);
        sys_draw_string(GX + GW/2 - 84, GY + GH/2 + 6, "P para continuar", 0xFFD700, 1);
    } else if (game_over) {
        graphics_fill_rect(GX + GW/2 - 150, GY + GH/2 - 50, 300, 100, 0x301010);
        graphics_draw_rect(GX + GW/2 - 150, GY + GH/2 - 50, 300, 100, 0xA03030);
        sys_draw_string(GX + GW/2 - 40, GY + GH/2 - 34, "GAME OVER", 0xFFFFFF, 1);
        char b[64];
        s_copy(b, sizeof(b), "PONTOS: "); num_cat(b, sizeof(b), score);
        sys_draw_string(GX + GW/2 - 60, GY + GH/2 - 10, b, 0xFFD700, 1);
        s_copy(b, sizeof(b), "COMBO MAX: "); num_cat(b, sizeof(b), combo_max);
        sys_draw_string(GX + GW/2 - 68, GY + GH/2 + 6, b, 0xC0C0C0, 1);
        sys_draw_string(GX + GW/2 - 108, GY + GH/2 + 28, "ESPACO ou R para recomecar", 0xFFFF00, 1);
    } else if (fase_limpa) {
        graphics_fill_rect(GX + GW/2 - 160, GY + GH/2 - 50, 320, 100, 0x103010);
        graphics_draw_rect(GX + GW/2 - 160, GY + GH/2 - 50, 320, 100, 0x30A030);
        if (fase >= N_FASES) {
            sys_draw_string(GX + GW/2 - 76, GY + GH/2 - 34, "JOGO COMPLETO!", 0xFFFFFF, 1);
            char b[64];
            s_copy(b, sizeof(b), "TOTAL: "); num_cat(b, sizeof(b), score);
            sys_draw_string(GX + GW/2 - 56, GY + GH/2 - 8, b, 0xFFD700, 1);
            sys_draw_string(GX + GW/2 - 100, GY + GH/2 + 20, "ESPACO para jogar de novo", 0xFFFF00, 1);
        } else {
            sys_draw_string(GX + GW/2 - 68, GY + GH/2 - 34, "FASE CONCLUIDA", 0xFFFFFF, 1);
            char b[64];
            s_copy(b, sizeof(b), "BONUS: "); num_cat(b, sizeof(b), 1000 + vidas * 200);
            sys_draw_string(GX + GW/2 - 52, GY + GH/2 - 8, b, 0xFFD700, 1);
            sys_draw_string(GX + GW/2 - 116, GY + GH/2 + 20, "ESPACO para a proxima fase", 0xFFFF00, 1);
        }
    } else if (fase_pronta) {
        sys_draw_string(GX + GW/2 - 108, PADDLE_Y - 40,
                        "ESPACO para lancar a bola", 0x90C0FF, 1);
    }

    Render_Painel();
}

static void Flush_Grafico_Janela(void) {
    if (my_app_slot < 0 || !MyApp.MainWindow) return;
    gui_draw_form((TForm*)MyApp.MainWindow);
    gui_render_form((TForm*)MyApp.MainWindow);
    Render_Game();
    OS_IPC_FlipBuffers(my_app_slot, WIN_W, WIN_H);
}

/* ============================================================================
   [11] IPC
============================================================================ */

typedef struct {
    uint8_t dummy[sizeof(IPC_WINDOW_LIST[0])];
    volatile uint8_t fila_teclado_virtual;
    volatile uint8_t tem_evento_teclado;
} __attribute__((packed)) AppWindowInfoExtended;

static char Obter_Tecla_Entrada(void) {
    if (my_app_slot < 0) return 0;
    AppWindowInfoExtended* ext = (AppWindowInfoExtended*)&IPC_WINDOW_LIST[my_app_slot];
    if (ext->tem_evento_teclado == 1) {
        char key = (char)ext->fila_teclado_virtual;
        ext->tem_evento_teclado = 0;
        return key;
    }
    return get_key();
}

static void Tratar_Fechamento_Software(void) {
    if (my_app_slot < 0) return;
    sys_audio_stop();
    if (score > hiscore) { hiscore = score; Salvar_Hiscore(); }
    if (MyApp.MainWindow) gui_set_prop(MyApp.MainWindow, PROP_VISIBLE, 0);
    uint32_t* b0 = (uint32_t*)(uintptr_t)IPC_WINDOW_LIST[my_app_slot].buffer_ptr_0;
    uint32_t* b1 = (uint32_t*)(uintptr_t)IPC_WINDOW_LIST[my_app_slot].buffer_ptr_1;
    if (b0) memset(b0, 0, WIN_W * WIN_H * 4);
    if (b1) memset(b1, 0, WIN_W * WIN_H * 4);
    IPC_WINDOW_LIST[my_app_slot].is_active = 0;
    sys_sleep(50);
}

/* ============================================================================
   [12] ENTRADA
============================================================================ */

static void Tratar_Tecla(unsigned char k) {
    if (k == 0) return;

    /* movimento: marca hold para durar alguns frames sem repeticao */
    if (k == 'a' || k == 'A' || k == K_LEFT) {
        key_esq = true; key_esq_hold = 6; usa_mouse = false; return;
    }
    if (k == 'd' || k == 'D' || k == K_RIGHT) {
        key_dir = true; key_dir_hold = 6; usa_mouse = false; return;
    }

    if (k == ' ') {
        if (game_over) { Novo_Jogo(); return; }
        if (fase_limpa) {
            if (fase >= N_FASES) Novo_Jogo();
            else Nova_Fase(fase + 1);
            return;
        }
        if (bola_presa) { Lancar_Bola(); return; }
        if (laser) { Atirar(); return; }
        return;
    }

    if (k == 'f' || k == 'F') { Atirar(); return; }

    if (k == 'p' || k == 'P') {
        if (!game_over && !fase_limpa) {
            pausado = !pausado;
            Msg(pausado ? "PAUSADO" : "CONTINUANDO");
        }
        return;
    }

    if (k == 'm' || k == 'M') {
        mudo = !mudo;
        if (mudo) sys_audio_stop();
        Msg(mudo ? "SOM DESLIGADO" : "SOM LIGADO");
        return;
    }

    if (k == 'r' || k == 'R') { Novo_Jogo(); return; }

    if (k == K_ESC) {
        if (bola_presa && !fase_pronta) { Lancar_Bola(); return; }
        return;
    }
}

/* ============================================================================
   [13] MAIN
============================================================================ */

int main(int argc, char** argv) {
    (void)argc; (void)argv;

    graphics_init_app(WIN_W, WIN_H);
    wm_init();

    my_app_slot = OS_IPC_RegisterApp(APP_TITLE, WIN_W, WIN_H);
    if (my_app_slot == -1) return -1;

    graphics_set_slot(my_app_slot);
    GUI_InitApplication(&MyApp, my_app_slot, APP_TITLE, WIN_W, WIN_H);
    if (MyApp.MainWindow) gui_set_prop(MyApp.MainWindow, PROP_COLOR, 0x0A0E18);

    Gerar_SFX();
    Carregar_Hiscore();
    Novo_Jogo();
    Flush_Grafico_Janela();

    bool ultimo_foco = false;
    static int ultimo_mx = -1;
    static int mouse_down = 0, click_quiet = 3;
    static int ultimo_x = 0, ultimo_y = 0;

    while (1) {
        if (IPC_WINDOW_LIST[my_app_slot].is_active == 0) {
            Tratar_Fechamento_Software();
            break;
        }

        bool focado = (IPC_CONTROL->active_focus_slot == my_app_slot);
        if (focado != ultimo_foco) {
            ultimo_foco = focado;
            if (MyApp.MainWindow) ((TForm*)MyApp.MainWindow)->ActiveFocus = focado;
            if (!focado) { key_esq = false; key_dir = false; }
        }

        /* --- TECLADO --- */
        if (focado) {
            char key = Obter_Tecla_Entrada();
            if (key != 0) Tratar_Tecla((unsigned char)key);
        }

        /* --- MOUSE: arrastar na arena move a raquete --- */
        if (IPC_WINDOW_LIST[my_app_slot].has_click_event == 1) {
            IPC_WINDOW_LIST[my_app_slot].has_click_event = 0;
            click_quiet = 0;

            if (focado) {
                int rx = IPC_WINDOW_LIST[my_app_slot].local_click_x;
                int ry = IPC_WINDOW_LIST[my_app_slot].local_click_y;
                ultimo_x = rx; ultimo_y = ry;
                mouse_down = 1;

                if (rx >= GX && rx < GX + GW && ry >= GY && ry < GY + GH) {
                    if (rx != ultimo_mx) {
                        paddle_alvo = (float)rx;
                        usa_mouse = true;
                        ultimo_mx = rx;
                    }
                }
                events_process_mouse(rx, ry, 1, 0);
                GUI_ProcessMouseClick(&MyApp, rx, ry);
            }
        } else {
            if (click_quiet < 3) click_quiet++;
        }

        if (click_quiet >= 3 && mouse_down) {
            events_process_mouse(ultimo_x, ultimo_y, 0, 0);
            GUI_MouseRelease(&MyApp);
            mouse_down = 0;
        }

        Update_Game();
        Flush_Grafico_Janela();
        sys_sleep(focado ? 16 : 32);
    }

    sys_exit();
    return 0;
}
