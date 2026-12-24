/**
 * lz4pack: concatenate files and compress them as one LZ4 block
 *
 * @file    lz4pack.c
 * @brief   build tool for help.txt.compress (read by LZ4_decompress_safe() in main.cpp)
 * @author  Shouji, Igarashi
 *
 * usage: lz4pack OUTPUT INPUT...       the files one after another, as one LZ4 block
 *        lz4pack -a OUTPUT INPUT...    a script pack (Include/pack.hpp): "EKP1", the raw size
 *                                      (uint32 LE), then one LZ4 block of
 *                                      { name '\0', size (uint32 LE), data } for each file;
 *                                      an INPUT NAME=PATH is the file PATH under the name NAME
 *
 * (c) 2026 Shouji, Igarashi.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lz4.h"

static int append(char ** buf, size_t * size, const void * data, size_t len)
{
    char * p = realloc(*buf, *size + len);
    if(NULL == p) { return 1; }
    *buf = p;
    memcpy(&p[*size], data, len);
    *size += len;
    return 0;
}

static void put_u32(char * dst, unsigned long value)
{
    for(int idx = 0; idx < 4; idx ++) { dst[idx] = (char)((value >> (8 * idx)) & 0xFF); }
}

int main(int argc, char * argv[])
{
    if(argc < 3)
    {
        fprintf(stderr, "usage: %s OUTPUT INPUT...\n", argv[0]);
        return 1;
    }
    int archive = (0 == strcmp(argv[1], "-a"));
    if(archive && (argc < 4))
    {
        fprintf(stderr, "usage: %s -a OUTPUT INPUT...\n", argv[0]);
        return 1;
    }
    const char * output = argv[archive ? 2 : 1];
    char * src  = NULL;
    size_t size = 0;
    for(int idx = (archive ? 3 : 2); idx < argc; idx ++)
    {
        const char * name = argv[idx];
        const char * path = argv[idx];
        size_t       nlen = strlen(name);
        const char * eq   = archive ? strchr(name, '=') : NULL;
        if(NULL != eq) { nlen = (size_t)(eq - name); path = eq + 1; }
        FILE * fp = fopen(path, "rb");
        if(NULL == fp) { perror(path); return 1; }
        size_t head = size;
        if(archive)
        {
            if(0 != append(&src, &size, name, nlen))   { fclose(fp); return 1; }
            if(0 != append(&src, &size, "", 1))        { fclose(fp); return 1; }
            if(0 != append(&src, &size, "\0\0\0\0", 4))   { fclose(fp); return 1; }
            head = size;
        }
        char buf[4096];
        size_t len;
        while(0 < (len = fread(buf, 1, sizeof(buf), fp)))
        {
            if(0 != append(&src, &size, buf, len)) { fclose(fp); return 1; }
        }
        fclose(fp);
        if(archive) { put_u32(&src[head - 4], (unsigned long)(size - head)); }
    }
    int    bound = LZ4_compressBound((int)size);
    char * dst   = malloc((size_t)bound);
    if(NULL == dst) { return 1; }
    int csize = LZ4_compress_default(src, dst, (int)size, bound);
    if(csize <= 0) { fprintf(stderr, "lz4 compress error\n"); return 1; }
    FILE * fp = fopen(output, "wb");
    if(NULL == fp) { perror(output); return 1; }
    if(archive)
    {
        char raw[4];
        fwrite("EKP1", 1, 4, fp);
        put_u32(raw, (unsigned long)size);
        fwrite(raw, 1, sizeof(raw), fp);
    }
    fwrite(dst, 1, (size_t)csize, fp);
    fclose(fp);
    free(src);
    free(dst);
    return 0;
}
