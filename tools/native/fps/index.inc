#include "wadindex.h"
// Cabecalhos de sprite para o R_Init, sem milhares de seeks na abertura.
void spriteHeader(int i,void *out) {
    memcpy(out,gamemode==commercial?sprites2[i]:sprites1[i],8);
}
// Detecta troca ou corrupcao dos dados no SD antes de usa-los.
void verifyLump(int i,const void *data,int n) {
    static const uint32_t crc4[]={
        0x00000000,0x1db71064,0x3b6e20c8,0x26d930ac,
        0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,
        0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,
        0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c};
    uint32_t crc=~0u;
    const byte *p=data;
    while(n-->0) {
        crc^=*p++;
        crc=(crc>>4)^crc4[crc&15];
        crc=(crc>>4)^crc4[crc&15];
    }
    if(~crc!=(gamemode==commercial?checks2:checks1)[i])
        I_Error("WAD incompatível. Use Freedoom 0.13.0");
}
