#pragma once
namespace rv_display {
// -28 abre a pagina. -29 envia apenas os valores visiveis quando mudam.
static unsigned settingsView;
static uint8_t settingValues[10];
static bool setSettingsView(unsigned value) {
    unsigned tab = (value >> 2) & 7;
    if (tab > 4 || (tab && !(value & 2)))
        return false;
    settingsView = value;
    return true;
}
static bool setVisibleValue(unsigned arg) {
    unsigned i = arg & 255;
    if (i >= 10 || (arg >> 8) > 255)
        return false;
    settingValues[i] = arg >> 8;
    return true;
}
static void keyCap(int x, int y, int key, Ink color) {
    if (key == 43 || key == 44)
        label(x - 9, y, key == 43 ? "TAB" : "ESPACO", color);
    else if (key >= 59 && key <= 69) {
        label(x - 2, y, "F", color);
        number(x + 5, y, key - 57, color);
    } else if (key >= 30 && key <= 39)
        number(x + 4, y, (key - 29) % 10, color);
    else if (key >= 4 && key <= 29) {
        char name[] = {char('A' + key - 4), 0};
        label(x + 4, y, name, color);
    }
}
static void settingsPanel() {
    bool hid = settingsView & 2, waiting = settingsView & 512;
    int tab = (settingsView >> 2) & 7, focus = (settingsView >> 5) & 15;
    int error = (settingsView >> 10) & 3;
    const char *tabs[] = {"TOQUE", "MOVIMENTO", "EQUIPAMENTO", "FEITICOS", "ATALHOS"};
    label(22, 32, "AJUSTES", White, 3);
    label(181, 42, settingsView & 4096 ? "ALTERACOES PENDENTES" : "CONTROLES DA PARTIDA", Fog);
    rect(392, 30, 98, 26, Steel);
    label(410, 39, "CANCELAR", White);
    if (hid) {
        for (int i = 0; i < 5; ++i) {
            int x = 22 + i * 94;
            rect(x, 67, 92, 26, tab == i ? Gold : Steel);
            label(x + 10, 76, tabs[i], tab == i ? Black : White);
        }
    } else {
        label(23, 75, "TOQUE", Gold, 2);
        label(183, 79, "TOQUE NA LINHA PARA MUDAR O VALOR", Fog);
    }
    if (!tab) {
        const char *names[] = {"MIRA INICIAL", "ZONA MORTA", "CORRIDA", "SILENCIO INICIAL"};
        const char *notes[] = {"AO TOCAR NA ARENA", "CENTRO DO DIRECIONAL", "DISTANCIA PARA CORRER",
                               "ANDAR SEM CORRER"};
        const char *choices[][3] = {{"MIRA E TIRO", "SO MIRA", ""},
                                    {"PEQUENA", "MEDIA", "GRANDE"},
                                    {"CURTA", "MEDIA", "LONGA"},
                                    {"DESLIGADO", "LIGADO", ""}};
        for (int i = 0; i < 4; ++i) {
            int y = 105 + i * 33;
            rect(22, y, 468, 29, Steel);
            rect(22, y, 3, 29, focus == i ? Gold : Steel);
            label(34, y + 11, names[i], White);
            label(181, y + 11, notes[i], Fog);
            label(355, y + 11, choices[i][settingValues[i] % 3], Ice);
            line(475, y + 10, 479, y + 14, Gold);
            line(479, y + 14, 475, y + 18, Gold);
        }
    } else {
        const char *names[] = {
            "CIMA",       "BAIXO",         "ESQUERDA",   "DIREITA",   "IMPULSO",   "USAR",      "RECARREGAR",
            "BOMBA",      "LOJA",          "INVENTARIO", "PLACAR",    "ANTERIOR",  "SOLTAR",    "GUARDAR",
            "ARREMESSAR", "INTERFERENCIA", "FEITICO 1",  "FEITICO 2", "FEITICO 3", "FEITICO 4", "FEITICO 5",
            "FEITICO 6",  "ATALHO 1",      "ATALHO 2",   "ATALHO 3",  "ATALHO 4",  "ATALHO 5",  "ATALHO 6",
            "ATALHO 7",   "ATALHO 8",      "ATALHO 9",   "ATALHO 0"};
        int first = tab == 4 ? 22 : (tab - 1) * 8;
        int count = tab == 3 ? 6 : tab == 4 ? 10 : 8;
        for (int i = 0; i < count; ++i) {
            int x = 22 + (i % 2) * 236, y = 105 + (i / 2) * 26;
            bool active = focus == i;
            rect(x, y, 232, 23, active ? Gold : Steel);
            label(x + 9, y + 8, names[first + i], active ? Black : White);
            rect(x + 163, y + 3, 65, 17, Black);
            if (active && waiting)
                label(x + 177, y + 8, "TECLA", Gold);
            else
                keyCap(x + 187, y + 8, settingValues[i], Ice);
        }
    }
    const char *hint = !tab      ? "OS VALORES VALEM A PARTIR DA PROXIMA PARTIDA"
                       : waiting ? "PRESSIONE UMA TECLA   ESC CANCELA"
                                 : "ESCOLHA UMA ACAO   TECLAS EM USO TROCAM DE LUGAR";
    if (error)
        hint = error == 1 ? "FALHA AO SALVAR   TENTE NOVAMENTE OU CANCELE"
                          : "USE LETRAS, NUMEROS, TAB, ESPACO OU F2 A F12";
    label(23, 242, hint, error ? Red : waiting ? Gold : Fog);
    rect(22, 258, 145, 30, Steel);
    label(42, 269, "RESTAURAR PADRAO", White);
    rect(346, 258, 144, 30, Gold);
    label(383, 266, "SALVAR", Black, 2);
}
} // namespace rv_display
