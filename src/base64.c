/* by chatgpt */
#include <lib.h>

#ifdef _WIN32
    #define _CRT_SECURE_NO_WARNINGS
    #pragma warning(disable : 4996)
#endif
#include <stdio.h>

static const char alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

shared struct result base64(struct vm *pvm, uint8_t argc, struct value **argv) {
    FILE *fp;
    unsigned char buf[3];
    char out[4];
    size_t n;
    unsigned int v;
    if (argc < 1) return failure_einval(pvm);
    if (argv[0]->body.type != vt_string) return failure_einval(pvm);
    fp = fopen(argv[0]->body.string.base, "rb");
    if (!fp) return failure_posix(pvm);
    struct value *pv = alloc_string(pvm, NULL, 0);
    while ((n = fread(buf, 1, 3, fp)) != 0) {
        v = (unsigned int)buf[0] << 16 |
            (unsigned int)(n > 1 ? buf[1] : 0) << 8 |
            (unsigned int)(n > 2 ? buf[2] : 0);
        out[0] = alphabet[(v >> 18) & 63];
        out[1] = alphabet[(v >> 12) & 63];
        out[2] = n > 1 ? alphabet[(v >> 6) & 63] : '=';
        out[3] = n > 2 ? alphabet[v & 63] : '=';
        write_to_string(&(pv->body.string), out, sizeof out);
    }
    if (ferror(fp)) {
        reap_value(pvm, pv);
        fclose(fp);
        return failure_posix(pvm);
    }
    if (fclose(fp) != 0) {
        reap_value(pvm, pv);
        return failure_posix(pvm);
    }
    return success(pv);
}
