/**
 * @file StdioBuffer.c
 * @brief Buffer do fopen limitado a 512 B nas placas sem PSRAM.
 *
 * A libc aloca o buffer do FILE com o st_blksize que o fstat devolve, e o
 * LittleFS devolve o bloco de flash: 4 KB contiguos por arquivo aberto. Com o
 * heap fragmentado, nenhum arquivo abria (app, modulo, log, configuracao),
 * mesmo com 20 KB livres. 512 B e o cache do proprio LittleFS
 * (CONFIG_LITTLEFS_CACHE_SIZE), e leitura maior que o buffer vai direto ao
 * destino. O main/CMakeLists.txt redireciona o fstat para ca (--wrap).
 */
#include <sys/stat.h>

int __real_fstat(int fd, struct stat* st);

int __wrap_fstat(int fd, struct stat* st) {
    const int r = __real_fstat(fd, st);
    if (r == 0 && st->st_blksize > 512) st->st_blksize = 512;
    return r;
}
