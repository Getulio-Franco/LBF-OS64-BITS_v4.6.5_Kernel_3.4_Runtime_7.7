#include "../gui/gui.h"
#include "../system/graphics.h" 
#include "../system/liblib.h"
#include "../gui/wm.h"
#include "../system/string.h" 
#include "../events/cursor_engine.h"
#include "../system/utf_8.h"
#include "../system/sysutils.h"

// Protótipos para renderização manual de overlays
extern void gui_draw_form(TForm* form);
extern void gui_render_form(TForm* form);
static void Explorer_Lancar(const char* caminho);
extern uint8_t* ram_buffer; 

// z_stack gerencia os 15 slots externos (5 a 19)
int z_stack[MAX_EXTERNAL_APPS - 5];
int dragging_slot = -1;
int offX = 0, offY = 0;

// Elementos Nativos da Interface
TForm* frmTaskbar  = NULL;
TLabel* lblStatus  = NULL;
TLabel* lblClock   = NULL;
TButton* btnStart  = NULL;

// Novos Elementos: Menu Iniciar
TForm* frmStartMenu = NULL;
TButton* btnAppTarefa = NULL;
TButton* btnAppGpci = NULL;
TButton* btnAppSerial = NULL;
TButton* btnAppTerminal = NULL;
TButton* btnAppGfile = NULL;

int is_start_menu_open = 0;

/* ============================================================================
 * LAUNCH PENDENTE
 * O sys_exec retorna antes de o app registrar a janela IPC. Em vez de
 * bloquear o compositor esperando, guardamos os PIDs de antes e resolvemos
 * no loop principal — que ja roda a cada 10ms e desenha normalmente.
 * ============================================================================ */
#define LAUNCH_ESPERA_TICKS 100     /* ~1s com sys_sleep(10) */

static uint64_t g_launch_pids[MAX_EXTERNAL_APPS];
static int      g_launch_n     = 0;
static int      g_launch_ticks = -1;   /* -1 = nada pendente */

/* ============================================================================
 * [NOVO] ÍCONES DA ÁREA DE TRABALHO
 * Bloco autocontido: não depende de lv_icons.h nem de nenhum componente novo.
 * Usa apenas sys_draw_rect / sys_draw_string / sys_draw_string_width.
 * ============================================================================ */
#define DESK_ICON_SIZE      48      /* ícone 48x48 */
#define DESK_ICON_START_X   20
#define DESK_ICON_START_Y   20
#define DESK_ICON_SPACING_Y 90
#define DESK_ICON_LABEL_H   20      /* espaço do texto abaixo do ícone */
#define DESK_TASKBAR_H      40

/* IDs locais (não conflitam com lv_icons.h) */
#define DICON_FOLDER  1
#define DICON_ELF     2
#define DICON_CFG     3
#define DICON_FILE    4

typedef struct {
    const char* label;
    const char* exec_path;
    int  icon_id;
    int  x, y, w, h;
    unsigned int last_click_tick;
    int  selected;
} DesktopIcon;

static DesktopIcon desktop_icons[] = {
    { "Arquivos",     "gfileico.elf", DICON_FOLDER, 0,0,0,0, 0, 0 },
    { "Terminal",     "terminal.elf", DICON_ELF,    0,0,0,0, 0, 0 },
    { "Tarefas",      "tarefa.elf",   DICON_CFG,    0,0,0,0, 0, 0 },
    { "Dispositivos", "gpci.elf",     DICON_FILE,   0,0,0,0, 0, 0 },
};
static int num_desktop_icons = (int)(sizeof(desktop_icons) / sizeof(desktop_icons[0]));

static unsigned int g_desk_tick = 0;
static int g_desk_selected = -1;
#define DESK_DBLCLICK_DELAY 40      /* ~400ms com sys_sleep(10) */

static void Init_Desktop_Icons(void) {
    for (int i = 0; i < num_desktop_icons; i++) {
        desktop_icons[i].x = DESK_ICON_START_X;
        desktop_icons[i].y = DESK_ICON_START_Y + (i * DESK_ICON_SPACING_Y);
        desktop_icons[i].w = DESK_ICON_SIZE;
        desktop_icons[i].h = DESK_ICON_SIZE + DESK_ICON_LABEL_H;
        desktop_icons[i].last_click_tick = 0;
        desktop_icons[i].selected = 0;
    }
}

static void Draw_Desktop_Icon(int icon_id, int x, int y, int selected) {
    if (!ram_buffer) return;

    /* Fundo azul de seleção (ícone + rótulo) */
    if (selected) {
        sys_draw_rect(x - 4, y - 4,
                      DESK_ICON_SIZE + 8,
                      DESK_ICON_SIZE + 8 + DESK_ICON_LABEL_H,
                      0x000080);
    }

    uint32_t color_main = 0xFFFFFF;
    uint32_t color_sec  = 0xA0A0A0;

    if      (icon_id == DICON_FOLDER) { color_main = 0xF2C14E; color_sec = 0xD9A63C; }
    else if (icon_id == DICON_ELF)    { color_main = 0x2D6CDF; color_sec = 0x102040; }
    else if (icon_id == DICON_CFG)    { color_main = 0x8A2BE2; color_sec = 0x4B0082; }

    sys_draw_rect(x,     y,     DESK_ICON_SIZE,     DESK_ICON_SIZE,     color_sec);
    sys_draw_rect(x + 2, y + 2, DESK_ICON_SIZE - 4, DESK_ICON_SIZE - 4, color_main);

    if (icon_id == DICON_FOLDER) {
        sys_draw_rect(x + 2, y + 2, DESK_ICON_SIZE / 2, 6, 0xFFD76A);
    } else if (icon_id == DICON_ELF) {
        sys_draw_rect(x + DESK_ICON_SIZE / 4, y + DESK_ICON_SIZE / 4,
                      DESK_ICON_SIZE / 2, DESK_ICON_SIZE / 2, 0xFFFFFF);
    }
}

static void Draw_Desktop_Icon_Label(const char* text, int x, int y, int selected) {
    int tw = sys_draw_string_width(text, 1);
    int tx = x + (DESK_ICON_SIZE - tw) / 2;
    int ty = y + DESK_ICON_SIZE + 4;

    if (selected) {
        sys_draw_string(tx, ty, text, 0xFFFFFF, 1);
    } else {
        sys_draw_string(tx + 1, ty + 1, text, 0x000000, 1);  /* sombra */
        sys_draw_string(tx,     ty,     text, 0xFFFFFF, 1);
    }
}

static void Draw_Desktop_Icons(void) {
    for (int i = 0; i < num_desktop_icons; i++) {
        Draw_Desktop_Icon(desktop_icons[i].icon_id,
                          desktop_icons[i].x, desktop_icons[i].y,
                          desktop_icons[i].selected);
        Draw_Desktop_Icon_Label(desktop_icons[i].label,
                                desktop_icons[i].x, desktop_icons[i].y,
                                desktop_icons[i].selected);
    }
}

static void Desktop_Clear_Selection(void) {
    if (g_desk_selected >= 0 && g_desk_selected < num_desktop_icons) {
        desktop_icons[g_desk_selected].selected = 0;
    }
    g_desk_selected = -1;
}

/* Retorna 1 se o clique foi consumido por um ícone (ou pelo vazio do desktop).
   Só é chamado quando o clique NÃO caiu em taskbar/menu/janela. */
static int Processar_Clique_Desktop(mouse_t* m) {
    int clicked_icon = -1;
    
    for (int i = 0; i < num_desktop_icons; i++) {
        if (m->x >= desktop_icons[i].x && m->x <= (desktop_icons[i].x + desktop_icons[i].w) &&
            m->y >= desktop_icons[i].y && m->y <= (desktop_icons[i].y + desktop_icons[i].h)) {
            clicked_icon = i;
            break;
        }
    }

    if (clicked_icon == -1) {
        Desktop_Clear_Selection();
        return 0;   /* clique no vazio: deixa seguir para as janelas */
    }

    if (g_desk_selected != clicked_icon) {
        /* Primeiro clique (ou troca de ícone): apenas seleciona */
        Desktop_Clear_Selection();
        g_desk_selected = clicked_icon;
        desktop_icons[clicked_icon].selected = 1;
        desktop_icons[clicked_icon].last_click_tick = g_desk_tick;
    } else {
        /* Mesmo ícone: verifica duplo clique */
        unsigned int diff = g_desk_tick - desktop_icons[clicked_icon].last_click_tick;
        if (diff < DESK_DBLCLICK_DELAY) {
            Explorer_Lancar(desktop_icons[clicked_icon].exec_path);   // era sys_exec(...)
            Desktop_Clear_Selection();
        } else {
            desktop_icons[clicked_icon].last_click_tick = g_desk_tick;
        }
    }
    return 1;
}

/* ============================================================================
 * ESTRUTURA ESTENDIDA DO IPC (Preservada para Teclado Virtual)
 * ============================================================================ */
typedef struct {
    uint8_t dummy[sizeof(AppWindowInfo)]; 
    volatile uint8_t fila_teclado_virtual;
    volatile uint8_t tem_evento_teclado;
} __attribute__((packed)) AppWindowInfoExtended;

/* ============================================================================
 * GERENCIAMENTO DE Z-INDEX (Isolado para slots 5 a 19)
 * ============================================================================ */
void init_z_stack() {
    for(int i = 0; i < (MAX_EXTERNAL_APPS - 5); i++) {
        z_stack[i] = i + 5;
    }
}

void bring_to_front(int slot_index) {
    if (slot_index < 5 || slot_index >= MAX_EXTERNAL_APPS) return;

    int current_pos = -1;
    for(int i = 0; i < (MAX_EXTERNAL_APPS - 5); i++) {
        if(z_stack[i] == slot_index) { current_pos = i; break; }
    }
    if(current_pos == -1) return;
    
    for(int i = current_pos; i < (MAX_EXTERNAL_APPS - 5) - 1; i++) {
        z_stack[i] = z_stack[i+1];
    }
    z_stack[(MAX_EXTERNAL_APPS - 5) - 1] = slot_index;
}

/* ============================================================================
 * Explorer_Lancar — executa um .elf e arma o pedido de trazer para frente.
 *
 * Nao bloqueia: registra os PIDs atuais e devolve. O loop principal detecta
 * a janela nova e chama bring_to_front + foco. Assim o compositor continua
 * desenhando enquanto o app inicializa.
 * ============================================================================ */
static void Explorer_Lancar(const char* caminho) {
    if (!caminho || !caminho[0]) return;

    /* Snapshot dos PIDs que ja existiam */
    ipc_lock(&IPC_CONTROL->lock);
    g_launch_n = 0;
    for (int s = 5; s < MAX_EXTERNAL_APPS; s++) {
        if (IPC_WINDOW_LIST[s].pid != 0 && g_launch_n < MAX_EXTERNAL_APPS) {
            g_launch_pids[g_launch_n++] = IPC_WINDOW_LIST[s].pid;
        }
    }
    ipc_unlock(&IPC_CONTROL->lock);

    int rc = sys_exec((char*)caminho);

    if (rc == 0) {
        g_launch_ticks = 0;      /* arma a espera */
        if (lblStatus) {
            char cap[128];
            strcpy(cap, "Abrindo: ");
            strncat(cap, caminho, sizeof(cap) - strlen(cap) - 1);
            strcpy(lblStatus->Graphic.Control.Caption, cap);
        }
    } else {
        g_launch_ticks = -1;
        if (lblStatus) {
            char cap[128], num[16];
            strcpy(cap, "Falha ao abrir ");
            strncat(cap, caminho, sizeof(cap) - strlen(cap) - 1);
            strcat(cap, " (rc ");
            IntToStr(rc, num);
            strncat(cap, num, sizeof(cap) - strlen(cap) - 1);
            strcat(cap, ")");
            strcpy(lblStatus->Graphic.Control.Caption, cap);
        }
    }
}

/* Chamada a cada volta do loop: resolve o launch pendente sem bloquear. */
static void Resolver_Launch_Pendente(void) {
    if (g_launch_ticks < 0) return;

    g_launch_ticks++;
    if (g_launch_ticks > LAUNCH_ESPERA_TICKS) {
        g_launch_ticks = -1;     /* desiste: app sem GUI ou falhou */
        return;
    }

    ipc_lock(&IPC_CONTROL->lock);

    int achou = -1;
    for (int s = 5; s < MAX_EXTERNAL_APPS; s++) {
        if (IPC_WINDOW_LIST[s].pid == 0) continue;
        if (!IPC_WINDOW_LIST[s].is_active) continue;

        bool ja_existia = false;
        for (int i = 0; i < g_launch_n; i++) {
            if (g_launch_pids[i] == IPC_WINDOW_LIST[s].pid) { ja_existia = true; break; }
        }
        if (ja_existia) continue;

        achou = s;
        break;
    }

    if (achou >= 0) {
        /* O Explorer e dono do z_stack: chama direto, sem raise_request */
        bring_to_front(achou);
        IPC_CONTROL->active_focus_slot = achou;

        if (lblStatus) {
            char cap[128];
            strcpy(cap, "Foco: ");
            strncat(cap, (char*)IPC_WINDOW_LIST[achou].title,
                    sizeof(cap) - strlen(cap) - 1);
            strcpy(lblStatus->Graphic.Control.Caption, cap);
        }
        g_launch_ticks = -1;
    }

    ipc_unlock(&IPC_CONTROL->lock);
}

/* ============================================================================
 * AUXILIARES DE FUSO HORÁRIO (USERLAND - UTC-3 BRASÍLIA)
 * ============================================================================ */
static const uint8_t days_in_month[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

static inline int is_leap_year(uint16_t year) {
    return ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0));
}

static inline uint8_t get_days_in_month(uint8_t month, uint16_t year) {
    if (month == 2 && is_leap_year(year)) return 29;
    if (month >= 1 && month <= 12) return days_in_month[month - 1];
    return 31;
}

static void apply_timezone(rtc_time_t* t, int offset) {
    int hour = (int)t->hour + offset;

    // Recuo de dia/mês/ano (Underflow ao passar da meia-noite UTC)
    if (hour < 0) {
        hour += 24;
        t->day--;
        if (t->day < 1) {
            t->month--;
            if (t->month < 1) {
                t->month = 12;
                t->year--;
            }
            t->day = get_days_in_month(t->month, t->year);
        }
    } 
    // Avanço de dia/mês/ano (Overflow)
    else if (hour >= 24) {
        hour -= 24;
        t->day++;
        uint8_t max_days = get_days_in_month(t->month, t->year);
        if (t->day > max_days) {
            t->day = 1;
            t->month++;
            if (t->month > 12) {
                t->month = 1;
                t->year++;
            }
        }
    }
    t->hour = (uint8_t)hour;
}

/* ============================================================================
 * FORMATAR DATA E HORA (DD/MM/YYYY HH:MM)
 * ============================================================================ */
static void Atualizar_Relogio_Taskbar(void) {
    if (!lblClock) return;

    rtc_time_t t;
    if (sys_get_rtc(&t)) {
        // Converte de UTC (Kernel) para Horário de Brasília (-3h)
        apply_timezone(&t, -3);

        char raw_utf8[24];

        // DD/MM/YYYY HH:MM
        raw_utf8[0]  = '0' + (t.day / 10);
        raw_utf8[1]  = '0' + (t.day % 10);
        raw_utf8[2]  = '/';
        raw_utf8[3]  = '0' + (t.month / 10);
        raw_utf8[4]  = '0' + (t.month % 10);
        raw_utf8[5]  = '/';
        raw_utf8[6]  = '0' + (t.year / 1000);
        raw_utf8[7]  = '0' + ((t.year / 100) % 10);
        raw_utf8[8]  = '0' + ((t.year / 10) % 10);
        raw_utf8[9]  = '0' + (t.year % 10);
        raw_utf8[10] = ' ';
        raw_utf8[11] = '0' + (t.hour / 10);
        raw_utf8[12] = '0' + (t.hour % 10);
        raw_utf8[13] = ':';
        raw_utf8[14] = '0' + (t.min / 10);
        raw_utf8[15] = '0' + (t.min % 10);
        raw_utf8[16] = '\0';

        char cp_buf[24];
        utf8_to_cp(raw_utf8, cp_buf, sizeof(cp_buf));
        strcpy(lblClock->Graphic.Control.Caption, cp_buf);
    }
}

/* ============================================================================
 * MOTOR DO COMPOSITOR
 * ============================================================================ */
void compose_app_window(int slot) {
    int active_idx = IPC_WINDOW_LIST[slot].active_buffer;
    uint32_t* app_fb = (active_idx == 0)
        ? (uint32_t*)(uintptr_t)IPC_WINDOW_LIST[slot].buffer_ptr_0
        : (uint32_t*)(uintptr_t)IPC_WINDOW_LIST[slot].buffer_ptr_1;
    
    if (!app_fb || !ram_buffer) return;

    int win_x = IPC_WINDOW_LIST[slot].x;
    int win_y = IPC_WINDOW_LIST[slot].y;
    int win_w = IPC_WINDOW_LIST[slot].width;
    int win_h = IPC_WINDOW_LIST[slot].height;

    int start_y = (win_y < 0) ? -win_y : 0;
    int end_y   = (win_y + win_h > screen_h) ? (screen_h - win_y) : win_h;

    int start_x = (win_x < 0) ? -win_x : 0;
    int end_x   = (win_x + win_w > screen_w) ? (screen_w - win_x) : win_w;

    int copy_w = end_x - start_x;
    if (copy_w <= 0) return; 

    for (int y = start_y; y < end_y; y++) {
        int target_y = win_y + y;
        uint8_t* dest_line = ram_buffer + (target_y * screen_pitch) + ((win_x + start_x) * bpp_bytes);
        uint32_t* src_line = app_fb + (y * win_w) + start_x;

        if (bpp_bytes == 4) {
            memcpy(dest_line, src_line, copy_w * 4);
        } else if (bpp_bytes == 3) {
            for (int x = 0; x < copy_w; x++) {
                uint32_t color = src_line[x];
                int off = x * 3;
                dest_line[off]   = color & 0xFF;
                dest_line[off+1] = (color >> 8) & 0xFF;
                dest_line[off+2] = (color >> 16) & 0xFF;
            }
        }
    }
}

void Coletar_Slots_Inativos(void) {
    ipc_lock(&IPC_CONTROL->lock);

    for (int i = 5; i < MAX_EXTERNAL_APPS; i++) {
        if (IPC_WINDOW_LIST[i].pid != 0 && IPC_WINDOW_LIST[i].is_active == 0) {
            if (IPC_CONTROL->active_focus_slot == i) IPC_CONTROL->active_focus_slot = -1;
            if (dragging_slot == i) dragging_slot = -1;

            IPC_WINDOW_LIST[i].pid = 0;             
            IPC_WINDOW_LIST[i].buffer_ptr_0 = 0;    
            IPC_WINDOW_LIST[i].buffer_ptr_1 = 0;    
            IPC_WINDOW_LIST[i].width = 0;
            IPC_WINDOW_LIST[i].height = 0;
            IPC_WINDOW_LIST[i].has_click_event = 0;
            IPC_WINDOW_LIST[i].title[0] = '\0';     
        }
    }

    int algum_app_ativo = 0;
    for (int i = 5; i < MAX_EXTERNAL_APPS; i++) {
        if (IPC_WINDOW_LIST[i].pid != 0 && IPC_WINDOW_LIST[i].is_active == 1) {
            algum_app_ativo = 1;
            break;
        }
    }

    if (!algum_app_ativo && lblStatus) {
        if (strcmp(lblStatus->Graphic.Control.Caption, "LBF-OS64 BITS RUNTIME v7.7 [ KERNEL 3.2 ]") != 0) {
            strcpy(lblStatus->Graphic.Control.Caption, "LBF-OS64 BITS RUNTIME v7.7 [ KERNEL 3.2 ]");
        }
    }
    ipc_unlock(&IPC_CONTROL->lock);
}

/* ============================================================================
 * PROCESSAR CLIQUE JANELA (Com active_click_slot inteligente)
 * ============================================================================ */
int Processar_Clique_Janela(mouse_t* m) {
    int clicked_slot = -1;
    ipc_lock(&IPC_CONTROL->lock);

    for (int i = (MAX_EXTERNAL_APPS - 5) - 1; i >= 0; i--) {
        int s = z_stack[i];
        if (IPC_WINDOW_LIST[s].is_active) {
            
            int win_x = (int)IPC_WINDOW_LIST[s].x;
            int win_y = (int)IPC_WINDOW_LIST[s].y;
            int win_w = (int)IPC_WINDOW_LIST[s].width;
            int win_h = (int)IPC_WINDOW_LIST[s].height;
            int mouse_x = (int)m->x;
            int mouse_y = (int)m->y;
            
            if (mouse_x >= win_x && mouse_x <= (win_x + win_w) &&
                mouse_y >= win_y && mouse_y <= (win_y + win_h)) {
                
                clicked_slot = s;
                
                int local_x = mouse_x - win_x;
                int local_y = mouse_y - win_y;

                int eh_teclado = (strcmp((char*)IPC_WINDOW_LIST[s].title, "Teclado Virtual LBF") == 0 || 
                                  strcmp((char*)IPC_WINDOW_LIST[s].title, "Teclado Virtual OS v1.0") == 0);

                if (eh_teclado) {
                    if (local_y >= 6 && local_y <= 22 && local_x >= (win_w - 22) && local_x <= (win_w - 6)) {
                        IPC_WINDOW_LIST[s].is_active = 0; 
                        break; 
                    }
                    if (local_y > 25) { 
                        IPC_WINDOW_LIST[s].local_click_x = local_x;
                        IPC_WINDOW_LIST[s].local_click_y = local_y;
                        IPC_WINDOW_LIST[s].has_click_event = 1; 
                    } else {
                        dragging_slot = s;
                        offX = mouse_x - win_x;
                        offY = mouse_y - win_y;
                    }
                } 
                else {
                    if (IPC_CONTROL->active_focus_slot != s) {
                        IPC_CONTROL->active_focus_slot = s;
                        bring_to_front(s);
                        
                        if (lblStatus) {
                            char caption[128];
                            strcpy(caption, "Foco: ");
                            strcat(caption, (char*)IPC_WINDOW_LIST[s].title);
                            strcpy(lblStatus->Graphic.Control.Caption, caption);
                        }
                    }

                    if (local_y >= 6 && local_y <= 22 && local_x >= (win_w - 22) && local_x <= (win_w - 6)) {
                        IPC_WINDOW_LIST[s].is_active = 0; 
                        break; 
                    }

                    if (local_y <= 25) {
                        dragging_slot = s;
                        offX = mouse_x - win_x;
                        offY = mouse_y - win_y;
                    } 
                    else {
                        IPC_WINDOW_LIST[s].local_click_x = local_x;
                        IPC_WINDOW_LIST[s].local_click_y = local_y;
                        IPC_WINDOW_LIST[s].has_click_event = 1; 
                    }
                }
                break; 
            }
        }
    }
    ipc_unlock(&IPC_CONTROL->lock);
    return clicked_slot;
}

void Executar_Pipeline_Composicao(mouse_t* m) {
    graphics_clear(0x003A6EA5); 

    /* [NOVO] Ícones do desktop: desenhados sobre o fundo, ANTES das janelas */
    Draw_Desktop_Icons();

    ipc_lock(&IPC_CONTROL->lock);
    for (int i = 0; i < (MAX_EXTERNAL_APPS - 5); i++) {
        int s = z_stack[i];
        if (IPC_WINDOW_LIST[s].is_active) {
            compose_app_window(s);
        }
    }
    ipc_unlock(&IPC_CONTROL->lock);

    wm_render_pipeline();     

    if (is_start_menu_open && frmStartMenu) {
        gui_draw_form(frmStartMenu);
        gui_render_form(frmStartMenu);
    }
    
    cursor_draw(m->x, m->y, screen_w, screen_h);
    video_flip(ram_buffer);
}

void Setup_Interface_Nativa(void) {
    frmTaskbar = gui_create_form("frmTaskbar", "Taskbar", 1);
    if (frmTaskbar) {
        frmTaskbar->BorderStyle = bsNone;
        frmTaskbar->Win.Control.Left = 0;
        frmTaskbar->Win.Control.Top = screen_h - 40;
        frmTaskbar->Win.Control.Width = screen_w;
        frmTaskbar->Win.Control.Height = 40;
        frmTaskbar->Win.Control.Color = 0xC0C0C0;
        frmTaskbar->Win.Control.Visible = 1;
        
        btnStart = gui_create_button(&frmTaskbar->Win, "btnStart", "Iniciar");
        if (btnStart) {
            btnStart->Win.Control.Left = 2;
            btnStart->Win.Control.Top = 2;
            btnStart->Win.Control.Width = 80;
            btnStart->Win.Control.Height = 36;
        }
        wm_set_desktop(frmTaskbar); 
    }
    
    lblStatus = gui_create_label((TWinControl*)frmTaskbar, "lblStatus", "LBF-OS64 BITS RUNTIME v7.7 [ KERNEL 3.2 ]");
    if (lblStatus) {
        lblStatus->Graphic.Control.Left = 100;
        lblStatus->Graphic.Control.Top = 12;
    }

    // Label do Relógio no Canto Direito da Barra de Tarefas (Ajustado para DD/MM/YYYY HH:MM)
    lblClock = gui_create_label((TWinControl*)frmTaskbar, "lblClock", "--/--/---- --:--");
    if (lblClock) {
        lblClock->Graphic.Control.Left = screen_w - 145;
        lblClock->Graphic.Control.Top = 12;
    }

    frmStartMenu = gui_create_form("frmStartMenu", "StartMenu", 1);
    if (frmStartMenu) {
        frmStartMenu->BorderStyle = bsNone;
        frmStartMenu->Win.Control.Width = 320;  
        frmStartMenu->Win.Control.Height = 220; 
        frmStartMenu->Win.Control.Left = 0;
        frmStartMenu->Win.Control.Top = screen_h - 40 - frmStartMenu->Win.Control.Height;
        frmStartMenu->Win.Control.Color = 0xC0C0C0;
        frmStartMenu->Win.Control.Visible = 0; 
        
        btnAppTarefa = gui_create_button(&frmStartMenu->Win, "btnAppTarefa", "Gerenciador de Tarefas");
        btnAppTarefa->Win.Control.Left = 5; btnAppTarefa->Win.Control.Top = 5;
        btnAppTarefa->Win.Control.Width = 310; btnAppTarefa->Win.Control.Height = 35;

        btnAppGpci = gui_create_button(&frmStartMenu->Win, "btnAppGpci", "Gerenciador Dispositivos");
        btnAppGpci->Win.Control.Left = 5; btnAppGpci->Win.Control.Top = 45;
        btnAppGpci->Win.Control.Width = 310; btnAppGpci->Win.Control.Height = 35;

        btnAppSerial = gui_create_button(&frmStartMenu->Win, "btnAppSerial", "Monitor Serial");
        btnAppSerial->Win.Control.Left = 5; btnAppSerial->Win.Control.Top = 85;
        btnAppSerial->Win.Control.Width = 310; btnAppSerial->Win.Control.Height = 35;

        btnAppTerminal = gui_create_button(&frmStartMenu->Win, "btnAppTerminal", "Terminal OS");
        btnAppTerminal->Win.Control.Left = 5; btnAppTerminal->Win.Control.Top = 125;
        btnAppTerminal->Win.Control.Width = 310; btnAppTerminal->Win.Control.Height = 35;

        btnAppGfile = gui_create_button(&frmStartMenu->Win, "btnAppGfile", "Gerenciador de Arquivos");
        btnAppGfile->Win.Control.Left = 5; btnAppGfile->Win.Control.Top = 165;
        btnAppGfile->Win.Control.Width = 310; btnAppGfile->Win.Control.Height = 35;
    }
}

/* ============================================================================
 * LOOP PRINCIPAL
 * ============================================================================ */
int main() {
    graphics_init();  
    if (screen_w == 0 || screen_h == 0) sys_exit();
    
    wm_init();
    init_z_stack();
    Setup_Interface_Nativa();
    Init_Desktop_Icons();          /* [NOVO] posiciona os ícones do desktop */

    static int was_clicked = 0;
    static int active_click_slot = -1;
    static int clock_counter = 0;

    // Atualização inicial do relógio
    Atualizar_Relogio_Taskbar();

    while(1) {
        g_desk_tick++;             /* [NOVO] tick para o duplo clique */

        mouse_t m; 
        get_mouse(&m);

        // Atualiza a data e hora na barra de tarefas a cada ~500ms
        clock_counter++;
        if (clock_counter >= 50) {
            clock_counter = 0;
            Atualizar_Relogio_Taskbar();
        }

        // --- ROTEADOR CENTRAL DE TECLADO ---
        char key = get_key();
        if (key != 0) {
            ipc_lock(&IPC_CONTROL->lock);
            int focus_slot = IPC_CONTROL->active_focus_slot;
            if (focus_slot != -1 && IPC_WINDOW_LIST[focus_slot].is_active) {
                AppWindowInfoExtended* ext_slot = (AppWindowInfoExtended*)&IPC_WINDOW_LIST[focus_slot];
                ext_slot->fila_teclado_virtual = (uint8_t)key;
                ext_slot->tem_evento_teclado = 1;
            }
            ipc_unlock(&IPC_CONTROL->lock);
        }

        Coletar_Slots_Inativos();
        
        /* [NOVO] Pedido externo de raise (Gerenciador de Tarefas) */
        ipc_lock(&IPC_CONTROL->lock);
        int raise = IPC_CONTROL->raise_request;
        if (raise >= 5 && raise < MAX_EXTERNAL_APPS) {
            IPC_CONTROL->raise_request = -1;
            if (IPC_WINDOW_LIST[raise].is_active) {
                bring_to_front(raise);
                IPC_CONTROL->active_focus_slot = raise;
                if (lblStatus) {
                    char cap[128];
                    strcpy(cap, "Foco: ");
                    strcat(cap, (char*)IPC_WINDOW_LIST[raise].title);
                    strcpy(lblStatus->Graphic.Control.Caption, cap);
                }
            }
        }
        ipc_unlock(&IPC_CONTROL->lock);

        Resolver_Launch_Pendente(); // abrir software na frente de todos.

        if (m.buttons & 1) { 
            if (!was_clicked) {
                was_clicked = 1;
                active_click_slot = -1; 
                int click_handled = 0;

                int startBtn_X = frmTaskbar->Win.Control.Left + btnStart->Win.Control.Left;
                int startBtn_Y = frmTaskbar->Win.Control.Top + btnStart->Win.Control.Top;
                
                if (m.x >= startBtn_X && m.x <= (startBtn_X + btnStart->Win.Control.Width) &&
                    m.y >= startBtn_Y && m.y <= (startBtn_Y + btnStart->Win.Control.Height)) {
                    is_start_menu_open = !is_start_menu_open;
                    frmStartMenu->Win.Control.Visible = is_start_menu_open;
                    click_handled = 1;
                }
                else if (is_start_menu_open && 
                         m.x >= frmStartMenu->Win.Control.Left && m.x <= (frmStartMenu->Win.Control.Left + frmStartMenu->Win.Control.Width) &&
                         m.y >= frmStartMenu->Win.Control.Top && m.y <= (frmStartMenu->Win.Control.Top + frmStartMenu->Win.Control.Height)) {
                    
                    int local_y = m.y - frmStartMenu->Win.Control.Top;
                    if (local_y >= btnAppTarefa->Win.Control.Top && local_y <= (btnAppTarefa->Win.Control.Top + btnAppTarefa->Win.Control.Height)) { Explorer_Lancar("tarefa.elf"); }
                    else if (local_y >= btnAppGpci->Win.Control.Top && local_y <= (btnAppGpci->Win.Control.Top + btnAppGpci->Win.Control.Height)) { Explorer_Lancar("gpci.elf"); }
                    else if (local_y >= btnAppSerial->Win.Control.Top && local_y <= (btnAppSerial->Win.Control.Top + btnAppSerial->Win.Control.Height)) { Explorer_Lancar("serial.elf"); }
                    else if (local_y >= btnAppTerminal->Win.Control.Top && local_y <= (btnAppTerminal->Win.Control.Top + btnAppTerminal->Win.Control.Height)) { Explorer_Lancar("terminal.elf"); }
                    else if (local_y >= btnAppGfile->Win.Control.Top && local_y <= (btnAppGfile->Win.Control.Top + btnAppGfile->Win.Control.Height)) { Explorer_Lancar("gfileico.elf"); }
                    
                    is_start_menu_open = 0;
                    frmStartMenu->Win.Control.Visible = 0;
                    click_handled = 1;
                }
                else if (is_start_menu_open) {
                    is_start_menu_open = 0;
                    frmStartMenu->Win.Control.Visible = 0;
                }

                /* [NOVO] Ícones do desktop: testados ANTES das janelas, mas só
                   na área livre (acima da taskbar). Se o clique cair numa janela,
                   Processar_Clique_Desktop devolve 0 e o fluxo segue normal. */
                if (!click_handled && dragging_slot == -1 &&
                    m.y < (screen_h - DESK_TASKBAR_H)) {
                    if (Processar_Clique_Desktop(&m)) {
                        click_handled = 1;
                    }
                }

                if (!click_handled && dragging_slot == -1) {
                    active_click_slot = Processar_Clique_Janela(&m);
                    /* [NOVO] clicou numa janela: limpa a seleção do desktop */
                    if (active_click_slot != -1) {
                        Desktop_Clear_Selection();
                    }
                }

            } else {
                ipc_lock(&IPC_CONTROL->lock);
                if (dragging_slot != -1) {
                    IPC_WINDOW_LIST[dragging_slot].x = (int)m.x - offX;
                    IPC_WINDOW_LIST[dragging_slot].y = (int)m.y - offY;
                } else if (active_click_slot != -1) {
                    int s = active_click_slot;
                    if (IPC_WINDOW_LIST[s].is_active) {
                        IPC_WINDOW_LIST[s].local_click_x = (int)m.x - (int)IPC_WINDOW_LIST[s].x;
                        IPC_WINDOW_LIST[s].local_click_y = (int)m.y - (int)IPC_WINDOW_LIST[s].y;
                        IPC_WINDOW_LIST[s].has_click_event = 1; 
                    }
                }
                ipc_unlock(&IPC_CONTROL->lock);
            }
        } else {
            was_clicked = 0;
            dragging_slot = -1;
            active_click_slot = -1; 
        }

        Executar_Pipeline_Composicao(&m);
        sys_sleep(10);
    }
}
