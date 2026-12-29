// Wire de teste do Settings (nunca vai ao aparelho): poda os recursos que
// variam por placa (sensores, som, notificacoes, relogio) para o menu ficar
// deterministico e atravessa as telas principais: Wi-Fi, Aplicativos, Hora
// (toggle NTP + seletor de fuso), Seguranca, Tela (aba de tempo de tela),
// Atualizacao (check sem Wi-Fi -> aviso) e Sobre. Com __gate, o app sobe
// pelo gate de PIN (bloqueante antes do A.run) aceitando '1234'. Usado por
// `node tools/sdk/celer.js test|emu "data/apps/Settings"`. O flag
// __noAppTaps (posto por um --events) deixa o teste de toques de fora para
// o emulador dirigir so pelo --input.
module.exports.wire = function (env) {
    if (env.__gate) {
        env.System.pinState = function () { return 1; };
        var vp = env.System.verifyPin;
        env.System.verifyPin = function (p) { return p === '1234' ? true : vp(p); };
        env.__harness.pushPrompt(['1234']);   // entra no menu; o voltar final sai
    }
    // menu fixo: Wi-Fi, Bluetooth, Aplicativos, Seguranca, Hora, Tela,
    // Dispositivos, Atualizacao (9 linhas rolam: Sobre fica abaixo do corte e
    // este wire nao rola)
    env.Sensors = {};
    env.System.getVolume = undefined;
    env.System.notifications = undefined;
    var getInfo = env.System.getInfo;
    env.System.getInfo = function () {
        var i = getInfo();
        i.hasImu = false;
        return i;
    };
    env.Net.isConnected = function () { return false; };
    if (env.__noAppTaps) return;

    var t = env.__harness.tap;
    // Wi-Fi (row 0): card de estado; volta
    t(120, 66);
    t(20, 20);
    // Aplicativos (row 2): lista + espaco livre; volta
    t(120, 138);
    t(20, 20);
    // Hora e fuso (row 4): toggle NTP (linha 2 do form, y=144), seletor de
    // fuso (linha 4 em y=212), escolhe "UTC-11 Midway" (linha 1 do picker em
    // y=102 — o seletor fecha sozinho), volta p/ menu
    t(120, 210);
    t(198, 144);
    t(120, 212);
    t(120, 102);
    t(20, 20);
    // Seguranca (row 3): tela do A.form; volta
    t(120, 174);
    t(20, 20);
    // Tela (row 5): "Tela apaga após" e a linha 2 do form (y=140); o choice
    // cicla 30 s -> 1 min. volta
    t(120, 246);
    t(120, 140);
    t(120, 140);
    t(20, 20);
    // Dispositivos (row 6) > Entrada: form de teclado/mouse; "Teclado na tela" (1a acao,
    // y=102) cicla kbd_keys; volta
    t(120, 282);
    t(120, 66);
    t(120, 102);
    t(20, 20);
    t(20, 20);
    // Bluetooth (row 1): lista (sem bond, sem scan); volta
    t(120, 102);
    t(20, 20);
    // Atualizacao (row 7, no corte inferior): "Procurar atualizacao" (y=176)
    // sem Wi-Fi -> aviso; um tap neutro da tempo do estado desenhar
    t(120, 318);
    t(120, 176);
    t(120, 305);
    t(20, 20);
    // volta no menu raiz encerra o app
    t(20, 20);
};
