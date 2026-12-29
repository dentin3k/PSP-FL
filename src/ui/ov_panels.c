#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"
#include "storage.h"
#include "midi_import.h"

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

enum { M_NEW, M_OPEN, M_SAVE, M_SAVEAS, M_SEP1, M_EXPSONG, M_EXPPAT, M_MIDI, M_USB, M_SHARE, M_SEP2, M_BPM, M_SWING, M_METRO, M_GB, M_SEP3, M_SETTINGS, M_THEME, M_HELP, M_QUIT, M_N };
static const char *k_menu[M_N] = { "Nova musica...", "Abrir musica...", "Salvar", "Salvar como...", "", "Exportar musica WAV", "Exportar padrao WAV",
    "Importar MIDI...", "USB: por sons...", "Enviar ao celular...", "", "Tempo", "Swing", "Metronomo", "Gross Beef...", "", "Ajustes...", "Tema...", "Como usar o PSP-FL", "Sair" };
#define MN_X 2
#define MN_Y (TB_H - 1)
#define MN_W 190
#define MN_RH 12
#define MN_SEP 6

static int item_y(int i)
{
    int y = MN_Y + 4;
    for (int k = 0; k < i; k++) y += k_menu[k][0] ? MN_RH : MN_SEP;
    return y;
}
static int is_sep(int i) { return !k_menu[i][0]; }

void menu_draw(App *a, Surf *s)
{
    int h = item_y(M_N) - MN_Y + 3;
    audit_overlay(MN_X, MN_Y, MN_W + 4, h + 4);
    ui_shadow(s, MN_X, MN_Y, MN_W, h, 8);
    gfx_fill(s, MN_X, MN_Y, MN_W, h, HEXC(0x343D43));
    gfx_rect(s, MN_X, MN_Y, MN_W, h, HEXC(0x1A1F22));
    audit_border(MN_X, MN_Y, MN_W, h, 0, "menu edge");
    for (int i = 0; i < M_N; i++) {
        int y = item_y(i);
        if (is_sep(i)) {
            gfx_hline(s, MN_X + 6, y + 2, MN_W - 12, HEXC(0x4A555C));
            continue;
        }
        int cur = i == a->ovSel;
        if (cur) gfx_fill(s, MN_X + 2, y, MN_W - 4, MN_RH, HEXC(0x55626A));
        ui_text_box(s, F_SMALL, MN_X + 10, y, 112, MN_RH, k_menu[i], cur ? HEXC(0xFFC27A) : C_TEXT, AL_L);
        char v[24] = "";
        if (i == M_BPM) snprintf(v, sizeof(v), cur ? "< %d >" : "%d", a->proj.bpm);
        if (i == M_SWING) snprintf(v, sizeof(v), cur ? "< %d%% >" : "%d%%", a->proj.swing);
        if (i == M_METRO) snprintf(v, sizeof(v), "%s", a->proj.metro ? "sim" : "nao");
        if (i == M_GB) snprintf(v, sizeof(v), "%s", a->proj.gb.on ? "sim" : gb_lane_active(&a->proj.gb) ? "alguns" : "nao");
        if (i == M_SAVE && a->dirty) snprintf(v, sizeof(v), "nao salvo");
        ui_text_box(s, F_SMALL, MN_X + 124, y, MN_W - 132, MN_RH, v, i == M_SAVE ? C_ACCENT : C_TEXT, AL_R);
    }
}

void menu_input(App *a, In *in)
{
    if (in->rep & BT_UP) do a->ovSel = (a->ovSel + M_N - 1) % M_N; while (is_sep(a->ovSel));
    if (in->rep & BT_DOWN) do a->ovSel = (a->ovSel + 1) % M_N; while (is_sep(a->ovSel));
    if (in->down & BT_CIR) a->overlay = OV_NONE;
    int d = (in->rep & BT_RIGHT) ? 1 : (in->rep & BT_LEFT) ? -1 : 0;
    if (in->L || in->R) d *= 10;
    if (d && a->ovSel == M_BPM) a->proj.bpm = (uint16_t)engine_clamp_bpm(a->proj.bpm + d);
    if (d && a->ovSel == M_SWING) a->proj.swing = (uint8_t)clampi(a->proj.swing + d, 0, 100);
    if (d && a->ovSel == M_METRO) a->proj.metro = d > 0;
    if (!(in->down & BT_CRO)) return;
    switch (a->ovSel) {
    case M_SAVE:
        if (!a->proj.name[0]) kb_open(a, KB_PROJECT, "");
        else {
            act_save(a, 0);
            a->overlay = OV_NONE;
        }
        break;
    case M_SAVEAS: saveas_open(a); break;
    case M_OPEN: song_guard(a, P_OPEN, NULL); break;
    case M_MIDI: song_guard(a, P_MIDI, NULL); break;
    case M_NEW: song_guard(a, P_NEW, NULL); break;
    case M_EXPSONG: a->overlay = OV_NONE; act_export(a, 1); break;
    case M_EXPPAT: a->overlay = OV_NONE; act_export(a, 0); break;
    case M_METRO: a->proj.metro ^= 1; break;
    case M_GB: gb_open(a); break;
    case M_SETTINGS: settings_open(a); break;
    case M_THEME: theme_open(a); break;
    case M_USB: usb_open(a); break;
    case M_SHARE: share_open(a); break;
    case M_HELP: a->overlay = OV_HELP; a->ovSel = 0; break;
    case M_QUIT:
        if (a->dirty) act_save(a, 0);
        plat_quit();
        break;
    }
}

static const char *k_kb[4] = { "1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM_ ." };
#define KB_X 118
#define KB_Y 52
#define KB_W 244
#define KB_H 158

void kb_open(App *a, int target, const char *init)
{
    a->kbTarget = target;
    snprintf(a->kbBuf, sizeof(a->kbBuf), "%s", init);
    a->kbLen = (int)strlen(a->kbBuf);
    a->kbRow = 1;
    a->kbCol = 0;
    a->overlay = OV_KB;
}

void kb_draw(App *a, Surf *s)
{
    static const char *t[] = { "Nome da musica", "Nome do canal", "Nome do padrao", "Nome da faixa", "Nome do modelo", "Nome da pasta" };
    ui_dialog(s, KB_X, KB_Y, KB_W, KB_H, t[a->kbTarget]);
    int y = KB_Y + TITLE_H + 6;
    gfx_fill(s, KB_X + 8, y, KB_W - 16, 18, C_LCD);
    char b[32];
    snprintf(b, sizeof(b), "%s%s", a->kbBuf, (a->frame / 20) & 1 ? "_" : "");
    ui_text_box(s, F_BODY, KB_X + 12, y, KB_W - 24, 18, b, C_ACCENT, AL_L);
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 10; c++) {
            int x = KB_X + 8 + c * 23, yy = y + 26 + r * 25;
            char one[2] = { k_kb[r][c], 0 };
            ui_btn(s, x, yy, 21, 20, one[0] == ' ' ? "sp" : one, 0, r == a->kbRow && c == a->kbCol);
        }
}

static int max_len(int t) { return t == KB_PROJECT || t == KB_TRACK || t == KB_TEMPLATE || t == KB_COLLECT ? 15 : DSFL_LONG_NAME - 1; }

void kb_input(App *a, In *in)
{
    if (in->rep & BT_LEFT) a->kbCol = (a->kbCol + 9) % 10;
    if (in->rep & BT_RIGHT) a->kbCol = (a->kbCol + 1) % 10;
    if (in->rep & BT_UP) a->kbRow = (a->kbRow + 3) % 4;
    if (in->rep & BT_DOWN) a->kbRow = (a->kbRow + 1) % 4;
    int ml = max_len(a->kbTarget);
    if ((in->rep & BT_CRO) && a->kbLen < ml) {
        char ch = k_kb[a->kbRow][a->kbCol];
        if (ch >= 'A' && ch <= 'Z' && a->kbLen > 0 && a->kbBuf[a->kbLen - 1] != ' ') ch = (char)(ch + 32);
        a->kbBuf[a->kbLen++] = ch;
        a->kbBuf[a->kbLen] = 0;
    }
    if ((in->rep & BT_TRI) && a->kbLen < ml) {
        a->kbBuf[a->kbLen++] = ' ';
        a->kbBuf[a->kbLen] = 0;
    }
    if ((in->rep & BT_SQU) && a->kbLen > 0) a->kbBuf[--a->kbLen] = 0;
    if (in->down & BT_CIR) a->overlay = OV_NONE;
    if ((in->down & BT_START) && (a->kbTarget == KB_TEMPLATE || a->kbTarget == KB_COLLECT)) {
        a->overlay = OV_NONE;
        if (!a->kbLen) {
            app_status(a, "Digite um nome");
            return;
        }
        if (a->kbTarget == KB_TEMPLATE) act_save_template(a, a->kbBuf);
        else act_collect(a, a->kbBuf);
        return;
    }
    if (in->down & BT_START) {
        hist_push(a);
        Project *p = &a->proj;
        if (a->kbTarget == KB_PROJECT) snprintf(p->name, sizeof(p->name), "%s", a->kbBuf);
        if (a->kbTarget == KB_CHANNEL) {
            memset(p->ch[a->sel].name, 0, sizeof(p->ch[0].name));
            snprintf(p->ch[a->sel].name, sizeof(p->ch[0].name), "%s", a->kbBuf);
        }
        if (a->kbTarget == KB_PATTERN) {
            memset(p->pat[p->curPat].name, 0, sizeof(p->pat[0].name));
            snprintf(p->pat[p->curPat].name, sizeof(p->pat[0].name), "%s", a->kbBuf);
        }
        if (a->kbTarget == KB_TRACK && a->plTrack >= 0 && a->plTrack < DSFL_PL_TRACKS)
            snprintf(p->trackName[a->plTrack], sizeof(p->trackName[0]), "%s", a->kbBuf);
        a->overlay = OV_NONE;
        if (a->kbTarget == KB_PROJECT) act_save(a, 0);
    }
}

#define MAXF 96
static char s_files[MAXF][48];
static int s_nf, s_nBuilt;
#define FD_X 100
#define FD_Y 32
#define FD_W 280
#define FD_H 214
#define FD_ROWS 12

static int want(int mode, const char *n)
{
    const char *dot = strrchr(n, '.');
    if (n[0] == '.' || !dot) return 0;
    if (mode == 1) return !strcasecmp(dot, ".mid") || !strcasecmp(dot, ".midi");
    return !strcasecmp(dot, ".dsfl");
}

static int file_cmp(const char *x, const char *y)
{
    int ux = x[0] == '_', uy = y[0] == '_';
    if (ux != uy) return ux - uy;
    return strcasecmp(x, y);
}

static int listed(const char *n)
{
    for (int i = s_nBuilt; i < s_nf; i++)
        if (!strcmp(s_files[i], n)) return 1;
    return 0;
}

static void scan(App *a)
{
    s_nf = s_nBuilt = 0;
    if (a->fileMode == 2) {
        snprintf(s_files[s_nf++], 48, "Musica vazia (sem batida)");
        snprintf(s_files[s_nf++], 48, "Batida inicial");
        s_nBuilt = 2;
    }
    char dir[DSFL_PATH_MAX];
    const char *sub = a->fileMode == 1 ? "midi" : a->fileMode == 2 ? "templates" : "projects";
    for (int root2 = 0; root2 < 2; root2++) {
    if (!root2) storage_path(dir, sizeof(dir), sub);
    else if (!storage_alt_path(dir, sizeof(dir), sub)) break;
    DIR *d = opendir(dir);
    if (!d) continue;
    struct dirent *e;
    while ((e = readdir(d)) && s_nf < MAXF) {
        const char *n = e->d_name;
        if (n[0] == '.') continue;
        if (want(a->fileMode, n)) {
            if (!listed(n)) snprintf(s_files[s_nf++], sizeof(s_files[0]), "%s", n);
            continue;
        }
        if (a->fileMode != 0 || strchr(n, '.')) continue;
        char sub[DSFL_PATH_MAX + 64];
        snprintf(sub, sizeof(sub), "%s/%s", dir, n);
        DIR *d2 = opendir(sub);
        if (!d2) continue;
        struct dirent *e2;
        while ((e2 = readdir(d2)) && s_nf < MAXF)
            if (want(0, e2->d_name) && strlen(n) + strlen(e2->d_name) < 46) {
                char both[48];
                snprintf(both, sizeof(both), "%s/%s", n, e2->d_name);
                if (!listed(both)) snprintf(s_files[s_nf++], sizeof(s_files[0]), "%s", both);
            }
        closedir(d2);
    }
    closedir(d);
    }
    for (int i = s_nBuilt + 1; i < s_nf; i++)
        for (int j = i; j > s_nBuilt && file_cmp(s_files[j - 1], s_files[j]) > 0; j--) {
            char t[48];
            memcpy(t, s_files[j], 48), memcpy(s_files[j], s_files[j - 1], 48), memcpy(s_files[j - 1], t, 48);
        }
}

void files_draw(App *a, Surf *s)
{
    if (a->ovArg != 1000 + a->fileMode) {
        scan(a);
        a->ovArg = 1000 + a->fileMode;
    }
    static const char *k_t[3] = { "Abrir  (PSPFL/projects)", "Importar MIDI  (PSPFL/midi)", "Nova musica - comecar de" };
    ui_dialog(s, FD_X, FD_Y, FD_W, FD_H, k_t[a->fileMode]);
    int y0 = FD_Y + TITLE_H + 4;
    if (!s_nf) {
        ui_text_c(s, F_SMALL, FD_X, FD_W, y0 + 60, a->fileMode ? "Nenhum .mid em PSPFL/midi" : "Nenhuma musica salva", C_TEXT);
        ui_text_c(s, F_SMALL, FD_X, FD_W, y0 + 76, a->fileMode ? "Ponha .mid com USB: por sons" : "Musicas .dsfl tambem abrem", HEXC(0xAEB9C0));
        return;
    }
    a->ovScroll = ui_keep_visible(a->ovSel, a->ovScroll, FD_ROWS, s_nf);
    for (int r = 0; r < FD_ROWS && a->ovScroll + r < s_nf; r++) {
        int i = a->ovScroll + r, y = y0 + r * 15, cur = i == a->ovSel;
        gfx_fill(s, FD_X + 6, y, FD_W - 18, 15, cur ? HEXC(0x55626A) : (r & 1) ? C_WINBG : C_WINBG2);
        ui_icon(s, FD_X + 10, y + 1, i < s_nBuilt ? IC_STAR : strchr(s_files[i], '/') ? IC_FOLDER : IC_SONG, i < s_nBuilt ? C_ACCENT : C_TEXT);
        char shown[48];
        snprintf(shown, sizeof(shown), "%s", s_files[i]);
        if (a->fileMode == 2 && i >= s_nBuilt) {
            char *dot = strrchr(shown, '.');
            if (dot) *dot = 0;
        }
        ui_text_box(s, F_SMALL, FD_X + 28, y, FD_W - 44, 15, ui_fit(F_SMALL, shown, FD_W - 44), cur ? HEXC(0xFFC27A) : C_TEXT, AL_L);
    }
    ui_scroll(s, FD_X + FD_W - 10, y0, FD_ROWS * 15, a->ovScroll, FD_ROWS, s_nf);
}

void files_input(App *a, In *in)
{
    if (in->rep & BT_UP && s_nf) a->ovSel = (a->ovSel + s_nf - 1) % s_nf;
    if (in->rep & BT_DOWN && s_nf) a->ovSel = (a->ovSel + 1) % s_nf;
    if (in->down & BT_CIR) {
        a->overlay = OV_MENU;
        a->ovSel = a->fileMode == 1 ? M_MIDI : a->fileMode == 2 ? M_NEW : M_OPEN;
        return;
    }
    if ((in->down & BT_CRO) && s_nf) {
        const char *f = s_files[a->ovSel];
        a->overlay = OV_NONE;
        if (a->fileMode == 2) {
            if (a->ovSel < s_nBuilt) act_new_from(a, a->ovSel, NULL);
            else act_new_from(a, 0, f);
            return;
        }
        if (!a->fileMode) {
            act_open(a, f);
            return;
        }
        static Project p;
        char path[DSFL_PATH_MAX + 64], err[80];
        char rel[DSFL_PATH_MAX];
        snprintf(rel, sizeof(rel), "midi/%s", f);
        storage_find(path, sizeof(path), rel);
        if (midi_import(&p, path, NULL, err, sizeof(err))) {
            audio_stop();
            audio_replace_project(&p);
            a->projFile[0] = 0;
            act_project_changed(a, "MIDI importado - salve");
        } else app_status(a, err);
    }
}

static const struct {
    const char *name;
    int n;
    int8_t iv[5];
} k_chords[] = { { "Nota unica", 1, { 0 } }, { "Maior", 3, { 0, 4, 7 } }, { "Menor", 3, { 0, 3, 7 } }, { "Menor 7", 4, { 0, 3, 7, 10 } },
    { "Maior 7", 4, { 0, 4, 7, 11 } }, { "Dominante 7", 4, { 0, 4, 7, 10 } }, { "Menor 9", 5, { 0, 3, 7, 10, 14 } },
    { "Sus 2", 3, { 0, 2, 7 } }, { "Sus 4", 3, { 0, 5, 7 } }, { "Diminuto", 3, { 0, 3, 6 } }, { "Power", 2, { 0, 7 } },
    { "Oitava", 2, { 0, 12 } } };
#define NCHORDS (int)(sizeof(k_chords) / sizeof(k_chords[0]))
int chord_count(void) { return NCHORDS; }
int chord_notes(int i, int8_t *iv)
{
    memcpy(iv, k_chords[i].iv, 5);
    return k_chords[i].n;
}
const char *chord_name(int i) { return k_chords[i].name; }

#define CD_X 318
#define CD_Y 40
#define CD_W 150

void chord_draw(App *a, Surf *s)
{
    int h = TITLE_H + 6 + NCHORDS * 14 + 4;
    ui_dialog(s, CD_X, CD_Y, CD_W, h, "Acordes");
    for (int i = 0; i < NCHORDS; i++) {
        int y = CD_Y + TITLE_H + 4 + i * 14, cur = i == a->chord;
        if (cur) gfx_fill(s, CD_X + 3, y, CD_W - 6, 14, HEXC(0x55626A));
        ui_text_box(s, F_SMALL, CD_X + 10, y, CD_W - 20, 14, k_chords[i].name, cur ? HEXC(0xFFC27A) : C_TEXT, AL_L);
    }
}

void chord_input(App *a, In *in)
{
    if (in->rep & BT_UP) a->chord = (a->chord + NCHORDS - 1) % NCHORDS;
    if (in->rep & BT_DOWN) a->chord = (a->chord + 1) % NCHORDS;
    if (in->down & (BT_CRO | BT_CIR | BT_TRI)) {
        a->overlay = OV_NONE;
        if (in->down & BT_CRO) app_status(a, k_chords[a->chord].name);
    }
}

typedef struct { const char *keys, *what; } HelpRow;
typedef struct { const char *title, *intro; HelpRow rows[9]; } HelpPage;
static const HelpPage k_help[] = {
    { "Basico", "Valem em todas as telas.",
        { { "\x12  \x13", "Toque: proxima / anterior" }, { "\x11", "Tocar / parar" }, { "\x1D", "Modo padrao ou musica" },
          { "\x1C", "Menu: novo, abrir, salvar, exportar, MIDI" }, { "\x12+\x0F", "Desfazer" }, { "\x13+\x0F", "Refazer" },
          { "\x10", "Opcoes do item no cursor" }, { "\x06", "Gira o botao no cursor" },
          { "Vita", "Toque na tela, traseira = L / R" } } },
    { "Sons", "Ache e carregue sons.",
        { { "\x18\x19", "Andar pela lista" }, { "\x1B  \x1A", "Abrir / fechar pasta" },
          { "\x0E", "Carregar em canal novo" }, { "\x10", "Na pasta: carregar como kit" },
          { "\x12+\x18\x19", "Pular pagina" }, { "", "WAVs tocam ao parar neles" },
          { "\x10", "No WAV: por na playlist" },
          { "", "Trocar som: Canais, \x10, Sound" }, { "\x1C", "USB: copiar WAVs do PC" } } },
    { "Canais", "Passos de cada canal do padrao.",
        { { "\x05", "Mover" }, { "\x0E  \x0F", "Liga/desliga o passo,  limpar" }, { "\x06", "No passo: forca \x1E, tom \x1F" },
          { "\x13+\x0E", "No passo: repetir x2 / x3 / x4" }, { "\x13+\x18\x19", "Proximo / anterior padrao" },
          { "\x12+\x18\x19", "Tempo" }, { "\x12+\x1A\x1B", "Tamanho do padrao" },
          { "\x0E  \x0F  \x06", "No nome: ouvir, mudo, volume/pan" }, { "\x10", "Ajustes do canal  (+ cria um)" } } },
    { "Atalhos", "Atalhos da tela de canais.",
        { { "\x12+\x11", "Preencher: 4, de novo 2, 8" }, { "\x13+\x11", "Limpar passos do canal" },
          { "\x12+\x13+\x11", "Clonar o padrao" }, { "\x12+\x13+\x10", "Duplicar o canal" },
          { "\x12+\x13+\x0F", "Silenciar o canal" }, { "\x12+\x13+\x0E", "Solo no canal" },
          { "\x12+\x13+\x1A\x1B", "Mover passos para os lados" }, { "\x12+\x13+\x18\x19", "Forca de todos os passos" } } },
    { "Piano roll", "Notas do canal selecionado.",
        { { "\x18\x19  \x1A\x1B", "Tecla,  tempo" }, { "\x0E  \x0F", "Criar nota/acorde,  apagar" },
          { "\x06", "Duracao \x1F, forca \x1E" }, { "\x13+\x05", "Mover a nota no cursor" },
          { "\x13+\x0E", "Na nota: deslizar" }, { "\x12+\x18\x19", "Oitava" }, { "\x12+\x1A\x1B", "Grade" },
          { "\x12+\x0E", "Grade liga/desliga" },
          { "\x10", "Acordes: maior, menor, 7, 9..." } } },
    { "Playlist", "Monte a musica com padroes.",
        { { "\x18\x19  \x1A\x1B", "Faixa,  compasso" }, { "\x0E  \x0F", "Por o padrao,  apagar clipe" },
          { "\x12+\x18\x19", "Escolher padrao (lista)" },
          { "\x10", "Menu: novo, clonar, cor" },
          { "\x06  \x12+\x1A\x1B", "No clipe: maior / menor" }, { "\x0E", "Na automacao: editar curva" },
          { "\x13+\x05", "Mover um clipe" }, { "\x12+\x0E  \x12+\x0F", "Tocar daqui,  silenciar faixa" },
          { "\x12+\x10", "Gross Beef neste compasso" } } },
    { "Selecionar + copiar", "No piano roll e na playlist.",
        { { "\x13+\x06", "Selecionar em caixa (copia)" }, { "\x12+\x13+\x06", "Caixa em todas as linhas" },
          { "\x12+\x13+\x11", "Selecionar tudo" }, { "\x13+\x05", "Mover a selecao" },
          { "\x12+\x11  \x13+\x11", "Duplicar,  colar aqui" }, { "\x12+\x10", "Roll: legato" },
          { "\x13+\x10  \x13+\x0E", "Cortar: nota ou clipe" }, { "\x0F  \x0E", "Apagar,  \x0E no vazio: desmarcar" },
          { "\x12+\x06", "Aproximar / afastar" } } },
    { "Sampler + Slyce-X", "\x10 no canal, Slyce-X ou Reverse.",
        { { "Slyce-X", "Desl, auto, 4, 8, 16, 32 cortes" }, { "", "Corte 1 em C4, corte 2 em C#4..." },
          { "", "Toque os cortes no piano roll" }, { "Reverse", "Toca o WAV ao contrario" },
          { "\x10", "Sons, no WAV: por na playlist" }, { "", "Carrega WAV e OGG" },
          { "", "Wavetables (Serum) folder: \x0E osc A, \x10 osc B" },
          { "", "Quadrosphere: 4 camadas" } } },
    { "Mixer", "Volume, pan e efeitos.",
        { { "\x1A\x1B", "Escolher insert (16)" }, { "\x18\x19", "Volume, pan e efeitos" }, { "\x06", "Girar" },
          { "\x0E  \x0F", "Solo,  mudo" }, { "", "Inserts: EQ, delay, reverb, duck" },
          { "", "Master: soft clipper, delay, reverb" }, { "\x10", "Insert: canal.  Master: Gross Beef" },
          { "\x12+\x10", "Gross Beef no insert (ate 4)" } } },
    { "Botoes", "Um jeito para girar tudo.",
        { { "\x06 \x1E", "Girar.  Mais longe = rapido" }, { "\x12/\x13 + \x06", "Igual, 10x mais fino" },
          { "\x12/\x13 + \x18\x19", "Um passo (segure: continua)" }, { "\x12/\x13 + \x1A\x1B", "Pular 10%" },
          { "\x1C", "Ajustes: analogico ou direcional" },
          { "", "L / R sozinhos trocam de tela" } } },
    { "Gross Beef", "Efeitos de tempo e volume.",
        { { "\x1C", "Menu > Gross Beef" }, { "\x10", "Slots TEMPO / VOLUME" },
          { "\x0E", "Liga/desliga o slot" }, { "\x1B", "Editar a curva" }, { "\x06  \x0E", "Mover ponto,  criar" },
          { "\x13+\x0E", "Apagar ponto" }, { "\x12+\x06", "Curvar" }, { "\x12+\x10", "Playlist: so este compasso" } } },
    { "Ajustes + arquivos", "Salvar, exportar e o app.",
        { { "\x1C", "Salvar, abrir, novo, exportar" }, { "\x1C", "USB: por sons do PC" },
          { "\x1C", "Ajustes: buffer, CPU, controles" }, { "\x1C", "Temas: Classic, Dark, Candy..." },
          { "", "L + R ao abrir: ajustes padrao" },
          { "\x1C", "Salvar como: nome, modelo, pasta" }, { "\x1C", "Celular: Wi-Fi + QR code" },
          { "", "Perdeu? Abra _autosave" },
          { "", "Travou? Envie boot_log.txt" } } },
};
#define NHELP (int)(sizeof(k_help) / sizeof(k_help[0]))
#define HP_X 8
#define HP_Y (TB_H + 4)
#define HP_W (GW - 16)
#define HP_H (GH - HINT_H - TB_H - 8)
#define HP_TW 96
#define HP_KW 74
#define HP_RH 17
#define HP_LH (18 * NHELP <= HP_H - TITLE_H - 15 ? 18 : (HP_H - TITLE_H - 15) / NHELP)

void help_draw(App *a, Surf *s)
{
    ui_dialog(s, HP_X, HP_Y, HP_W, HP_H, "Como usar o PSP-FL");
    int top = HP_Y + TITLE_H + 4, bottom = HP_Y + HP_H - 5;

    gfx_fill(s, HP_X + 5, top, HP_TW, bottom - top, HEXC(0x2B3337));
    for (int i = 0; i < NHELP; i++) {
        int y = top + 3 + i * HP_LH, cur = i == a->ovSel;
        if (cur) {
            gfx_round_aa(s, HP_X + 7, y, HP_TW - 4, HP_LH - 2, 3, HEXC(0x4F5B62));
            gfx_fill(s, HP_X + 7, y + 3, 2, HP_LH - 8, C_ACCENT);
        }
        ui_text_box(s, F_SMALL, HP_X + 14, y, HP_TW - 14, HP_LH - 2, k_help[i].title, cur ? HEXC(0xFFC27A) : HEXC(0xC5CED3), AL_L);
    }

    const HelpPage *pg = &k_help[a->ovSel];
    int cx = HP_X + 5 + HP_TW + 8, cw = HP_X + HP_W - 6 - cx, y = top + 1;
    ui_text_box(s, F_BODY, cx, y, cw, 16, pg->title, C_ACCENT, AL_L);
    y += 16;
    ui_text_box(s, F_SMALL, cx, y, cw, 13, pg->intro, HEXC(0xAEB9C0), AL_L);
    y += 16;
    gfx_hline(s, cx, y, cw, C_LINE);
    y += 3;
    for (int r = 0; r < 9 && pg->rows[r].what; r++, y += HP_RH) {
        if (r & 1) gfx_fill(s, cx, y, cw, HP_RH, HEXC(0x353E44));
        if (pg->rows[r].keys[0]) ui_text_box(s, F_SMALL, cx + 4, y, HP_KW - 6, HP_RH, pg->rows[r].keys, C_TEXT, AL_L);
        else gfx_fill(s, cx + 6, y + HP_RH / 2, 3, 1, HEXC(0x6E7A82));
        ui_text_box(s, F_SMALL, cx + HP_KW, y, cw - HP_KW - 4, HP_RH, pg->rows[r].what, pg->rows[r].keys[0] ? C_TEXT : HEXC(0xC5CED3), AL_L);
    }
}

void help_input(App *a, In *in)
{
    if (in->rep & (BT_UP | BT_LEFT)) a->ovSel = (a->ovSel + NHELP - 1) % NHELP;
    if (in->rep & (BT_DOWN | BT_RIGHT)) a->ovSel = (a->ovSel + 1) % NHELP;
    if (in->down & (BT_CIR | BT_CRO)) a->overlay = OV_NONE;
}

static int fake(App *a, uint32_t btn, void (*fn)(App *, In *))
{
    In f;
    memset(&f, 0, sizeof(f));
    f.down = f.rep = btn;
    fn(a, &f);
    return 1;
}

int menu_touch(App *a, In *in)
{
    if (!in->tDown) return 1;
    int h = item_y(M_N) - MN_Y + 3;
    if (in->tx < MN_X || in->tx >= MN_X + MN_W || in->ty < MN_Y || in->ty >= MN_Y + h) {
        a->overlay = OV_NONE;
        return 1;
    }
    for (int i = 0; i < M_N; i++) {
        int y = item_y(i);
        if (is_sep(i) || in->ty < y || in->ty >= y + MN_RH) continue;
        if (i == M_BPM || i == M_SWING) {
            a->ovSel = i;
            return fake(a, in->tx > MN_X + MN_W / 2 ? BT_RIGHT : BT_LEFT, menu_input);
        }
        a->ovSel = i;
        return fake(a, BT_CRO, menu_input);
    }
    return 1;
}

int files_touch(App *a, In *in)
{
    if (!in->tDown) return 1;
    if (in->tx < FD_X || in->tx >= FD_X + FD_W || in->ty < FD_Y || in->ty >= FD_Y + FD_H) return fake(a, BT_CIR, files_input);
    int y0 = FD_Y + TITLE_H + 4, r = (in->ty - y0) / 15;
    if (in->ty < y0 || r >= FD_ROWS) return 1;
    int i = a->ovScroll + r;
    if (i >= s_nf) return 1;
    if (i == a->ovSel) return fake(a, BT_CRO, files_input);
    a->ovSel = i;
    return 1;
}

int kb_touch(App *a, In *in)
{
    if (!in->tDown) return 1;
    int y = KB_Y + TITLE_H + 6;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 10; c++) {
            int x = KB_X + 8 + c * 23, yy = y + 26 + r * 25;
            if (in->tx >= x && in->tx < x + 21 && in->ty >= yy && in->ty < yy + 20) {
                a->kbRow = r, a->kbCol = c;
                return fake(a, BT_CRO, kb_input);
            }
        }
    if (in->tx >= KB_X + 8 && in->tx < KB_X + KB_W - 8 && in->ty >= y && in->ty < y + 18) return fake(a, BT_START, kb_input);
    return 1;
}

int help_touch(App *a, In *in)
{
    if (!in->tDown) return 1;
    int top = HP_Y + TITLE_H + 4;
    if (in->tx >= HP_X + 5 && in->tx < HP_X + 5 + HP_TW && in->ty >= top) {
        int i = (in->ty - top - 3) / HP_LH;
        if (i >= 0 && i < NHELP) a->ovSel = i;
        return 1;
    }
    if (in->tx < HP_X || in->tx >= HP_X + HP_W || in->ty < HP_Y || in->ty >= HP_Y + HP_H) a->overlay = OV_NONE;
    return 1;
}
