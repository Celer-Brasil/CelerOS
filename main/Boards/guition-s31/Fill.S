// Faixas RGB565 alinhadas de largura e altura positivas.
// a0 = destino, a1 = cor, a2 = grupos de 8, a3 = linhas, a4 = salto em bytes.
    .text
    .balign 4
    .global guition_fill_rows
    .type guition_fill_rows, @function
guition_fill_rows:
    esp.vldbc.16.ip q0, a1, 0
1:
    mv a5, a2
2:
    esp.vst.128.ip q0, a0, 16
    addi a5, a5, -1
    bnez a5, 2b
    add a0, a0, a4
    addi a3, a3, -1
    bnez a3, 1b
    ret
    .size guition_fill_rows, .-guition_fill_rows
