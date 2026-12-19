// Bancada S31 em pixels fisicos. Primeira passagem aquece o cache.
var nativeOk = System.setNativeCanvas(true);
function run(w, h, x, y) {
    var fill = 0, push = 0, i, t, u;
    for (i = 0; i < 13; i++) {
        t = System.millis();
        System.fillRect(x, y, w, h, i % 2 ? 0x29e7 : 0x2a8b);
        u = System.millis();
        System.present();
        if (i) {
            fill += u - t;
            push += System.millis() - u;
        }
    }
    System.print("PERF31 " + w + "x" + h + " 12x fill=" + fill + " push=" + push + " native=" + nativeOk);
}
run(1024, 600, 0, 0);
run(510, 300, 25, 51);
run(160, 120, 311, 134);
var t = System.millis(), j, ok = true;
for (j = 0; j < 4; j++) {
    ok = System.drawJPG(System.appDir() + "/test.jpg", 72, 100) && ok;
}
System.print("PERF31 jpg4=" + (System.millis() - t) + " ok=" + ok);
System.present();
// Azul, vermelho desalinhado, verde SIMD, branco por CPU.
System.fillRect(0, 500, 1024, 100, 0x001f);
System.present();
System.fillRect(15, 515, 301, 60, 0xf800);
System.present();
System.fillRect(328, 518, 128, 16, 0x07e0);
System.fillRect(511, 519, 127, 15, 0xffff);
System.present();
System.print("PERF31 pronto " + System.millis());
System.delay(8000);
