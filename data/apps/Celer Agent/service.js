// Celer Agent - service.js (API 50).
//
// Porteiro do agente de frota. O trabalho mora em frota.js, que junto com o
// celeros.cloud ocupa dezenas de KB no heap do svchost. Aparelho sem plano de
// controle (o caso comum) nao paga por isso: o agente so carrega quando
// /local/celercloud.json existe. Quem gravar a config depois e atendido no
// proximo giro, sem reiniciar.
//
// ES5 (Duktape). Nunca chame present()/UI daqui: o svchost nao tem vidro.

var CONFIG_PATH = "/local/celercloud.json";
var POLL_MS = 30000;
var timer = null;

function load() {
    var ok = false;
    try { ok = FS.exists(CONFIG_PATH) === true; } catch (e) { ok = false; }
    if (!ok) return false;
    if (timer !== null) { clearInterval(timer); timer = null; }
    require("frota");
    return true;
}

if (!load()) {
    Storage.set("last_error", "config ausente/incompleta em " + CONFIG_PATH);
    System.print("[agent] aguardando config: " + CONFIG_PATH);
    timer = setInterval(load, POLL_MS);
}
