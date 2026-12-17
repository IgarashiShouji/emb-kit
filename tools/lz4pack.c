/**
 * lz4pack: concatenate files and compress them as one LZ4 block
 *
 * @file    lz4pack.c
 * @brief   build tool for help.txt.compress (read by LZ4_decompress_safe() in main.cpp)
 * @author  Shouji, Igarashi
 *
 * usage: lz4pack OUTPUT INPUT...
 *
 * (c) 2026 Shouji, Igarashi.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lz4.h"

int main(int argc, char * argv[])
{
    if(argc < 3)
    {
        fprintf(stderr, "usage: %s OUTPUT INPUT...\n", argv[0]);
        return 1;
    }
    char * src  = NULL;
    size_t size = 0;
    for(int idx = 2; idx < argc; idx ++)
    {
        FILE * fp = fopen(argv[idx], "rb");
        if(NULL == fp) { perror(argv[idx]); return 1; }
        char buf[4096];
        size_t len;
        while(0 < (len = fread(buf, 1, sizeof(buf), fp)))
        {
            char * p = realloc(src, size + len);
            if(NULL == p) { fclose(fp); return 1; }
            src = p;
            memcpy(&src[size], buf, len);
            size += len;
        }
        fclose(fp);
    }
    int    bound = LZ4_compressBound((int)size);
    char * dst   = malloc((size_t)bound);
    if(NULL == dst) { return 1; }
    int csize = LZ4_compress_default(src, dst, (int)size, bound);
    if(csize <= 0) { fprintf(stderr, "lz4 compress error\n"); return 1; }
    FILE * fp = fopen(argv[1], "wb");
    if(NULL == fp) { perror(argv[1]); return 1; }
    fwrite(dst, 1, (size_t)csize, fp);
    fclose(fp);
    free(src);
    free(dst);
    return 0;
}
