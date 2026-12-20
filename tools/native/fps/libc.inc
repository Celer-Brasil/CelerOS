// Apenas o subconjunto ASCII usado pelos nomes de recursos do IWAD.
int abs(int x) { return x<0?-x:x; }
size_t strlen(const char *s) { const char *b=s; while(*s) ++s; return s-b; }
char *strncpy(char *d,const char *s,size_t n) {
    size_t i=0;
    for(;i<n && s[i];i++) d[i]=s[i];
    for(;i<n;i++) d[i]=0;
    return d;
}
char *strrchr(const char *s,int ch) {
    const char *r=NULL;
    do { if(*s==(char)ch) r=s; } while(*s++);
    return (char*)r;
}
int strncmp(const char *a,const char *b,size_t n) {
    while(n--) { int d=(byte)*a-(byte)*b; if(d || !*a) return d; ++a; ++b; }
    return 0;
}
int upcase(int x) { return x>='a' && x<='z'?x-32:x; }
int strncasecmp(const char *a,const char *b,size_t n) {
    while(n--) { int d=upcase((byte)*a)-upcase((byte)*b); if(d || !*a) return d; ++a; ++b; }
    return 0;
}
int strcasecmp(const char *a,const char *b) { return strncasecmp(a,b,SIZE_MAX); }
int vsnprintf(char *s,size_t size,const char *fmt,va_list args) {
    return io.format(s,size,fmt,args);
}
float sqrtf(float x) {
    float in=x,r;
    __asm__("fsqrt.s %0,%1":"=f"(r):"f"(in));
    return r;
}
float floorf(float x) { int i=(int)x; return i-(x<i); }

// A libgcc do SDK usa enderecos absolutos. Divisao sem tabelas externas.
uint64_t __udivdi3(uint64_t a,uint64_t b) {
    if (!b) return UINT64_MAX;
    if (!((a|b)>>32)) return (uint32_t)a/(uint32_t)b;
    uint64_t q=0,bit=1;
    while(b<=(a>>1)) { b<<=1; bit<<=1; }
    while(bit) {
        if(a>=b) { a-=b; q|=bit; }
        b>>=1;
        bit>>=1;
    }
    return q;
}
int64_t __divdi3(int64_t a,int64_t b) {
    uint64_t x=a,y=b;
    uint64_t q=__udivdi3(a<0?-x:x,b<0?-y:y);
    return (a<0)!=(b<0)?-q:q;
}
int64_t __ashrdi3(int64_t a,int n) {
    int32_t hi=a>>32;
    if(n>=32) return hi>>(n-32);
    if(!n) return a;
    return ((uint64_t)(hi>>n)<<32) | ((uint32_t)hi<<(32-n)) | ((uint32_t)a>>n);
}
