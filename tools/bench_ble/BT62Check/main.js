// Bancada local. Sem pareamento, aceita somente as 50 mensagens de teste.
function run() {
    if (typeof BT === 'undefined' || typeof CelerLink === 'undefined') {
        throw new Error('BLE HID ou Celer Link indisponivel');
    }
    var i, start, msg, count = 0;
    for (i = 0; i < 10; i++) {
        start = System.millis();
        if (!BT.scan(600)) throw new Error('Falha no scan HID ' + i);
        CelerLink.scan(500);
        // Uma busca sem resultados tambem deve cumprir a janela pedida.
        if (System.millis() - start < 1050) throw new Error('Busca interrompida ' + i);
        System.delay(90);
    }
    System.print('BT62CHECK scans=10+10');
    if (!CelerLink.start('Celer-BT62Check', {pairing: false})) {
        throw new Error('Falha ao anunciar');
    }
    try {
        start = System.millis();
        while (System.millis() - start < 100000 && count < 50) {
            msg = CelerLink.poll();
            if (msg === 'check' + count && CelerLink.send('ok' + msg)) count++;
            System.delay(12);
        }
        System.print('BT62CHECK respostas=' + count);
    } finally {
        CelerLink.stop();
    }
}
run();
