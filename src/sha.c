/* by chatgpt */
#include <lib.h>

#ifdef _WIN32
    #define _CRT_SECURE_NO_WARNINGS
    #pragma warning(disable : 4996)
#endif
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define MAX_FILE_SIZE (100L * 1024 * 1024)

struct sha1 {
    uint32_t h[5];
    uint64_t bytes;
    unsigned char buffer[64];
    size_t used;
};

static uint32_t rol(uint32_t x, unsigned n)
{
    return (x << n) | (x >> (32 - n));
}

static uint32_t load_be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) |
        ((uint32_t)p[1] << 16) |
        ((uint32_t)p[2] << 8) |
        p[3];
}

static void store_be32(unsigned char *p, uint32_t x)
{
    p[0] = (unsigned char)(x >> 24);
    p[1] = (unsigned char)(x >> 16);
    p[2] = (unsigned char)(x >> 8);
    p[3] = (unsigned char)x;
}

static void sha1_transform(struct sha1 *s, const unsigned char *p)
{
    uint32_t w[80], a, b, c, d, e, f, k, t;
    unsigned i;
    for (i = 0; i < 16; ++i)
        w[i] = load_be32(p + i * 4);
    for (; i < 80; ++i)
        w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    a = s->h[0];
    b = s->h[1];
    c = s->h[2];
    d = s->h[3];
    e = s->h[4];
    for (i = 0; i < 80; ++i) {
        if (i < 20) {
            f = (b & c) | (~b & d);
            k = 0x5a827999;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ed9eba1;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8f1bbcdc;
        } else {
            f = b ^ c ^ d;
            k = 0xca62c1d6;
        }
        t = rol(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = rol(b, 30);
        b = a;
        a = t;
    }
    s->h[0] += a;
    s->h[1] += b;
    s->h[2] += c;
    s->h[3] += d;
    s->h[4] += e;
}

static void sha1_init(struct sha1 *s)
{
    static const uint32_t initial[5] = {
        0x67452301, 0xefcdab89, 0x98badcfe,
        0x10325476, 0xc3d2e1f0
    };
    memcpy(s->h, initial, sizeof initial);
    s->bytes = 0;
    s->used = 0;
}

static void sha1_update(struct sha1 *s, const void *data, size_t len)
{
    const unsigned char *p = data;
    size_t n;
    s->bytes += len;
    while (len) {
        n = 64 - s->used;
        if (n > len)
            n = len;
        memcpy(s->buffer + s->used, p, n);
        s->used += n;
        p += n;
        len -= n;
        if (s->used == 64) {
            sha1_transform(s, s->buffer);
            s->used = 0;
        }
    }
}

static void sha1_final(struct sha1 *s, unsigned char digest[20])
{
    uint64_t bits = s->bytes * 8;
    unsigned i;
    s->buffer[s->used++] = 0x80;
    if (s->used > 56) {
        memset(s->buffer + s->used, 0, 64 - s->used);
        sha1_transform(s, s->buffer);
        s->used = 0;
    }
    memset(s->buffer + s->used, 0, 56 - s->used);
    for (i = 0; i < 8; ++i)
        s->buffer[63 - i] = (unsigned char)(bits >> (i * 8));
    sha1_transform(s, s->buffer);
    for (i = 0; i < 5; ++i)
        store_be32(digest + i * 4, s->h[i]);
}

static int git_blob_sha1(FILE *fp, long size, unsigned char digest[20])
{
    struct sha1 s;
    unsigned char buffer[64 * 1024];
    char header[32];
    int header_len;
    size_t n;
    long total = 0;
    header_len = snprintf(header, sizeof header, "blob %ld", size);
    if (header_len < 0 || (size_t)header_len >= sizeof header)
        return -1;
    sha1_init(&s);
    sha1_update(&s, header, (size_t)header_len);
    sha1_update(&s, "\0", 1);
    while ((n = fread(buffer, 1, sizeof buffer, fp)) != 0) {
        if (n > (size_t)(size - total))
            return -1;
        total += (long)n;
        sha1_update(&s, buffer, n);
    }
    if (ferror(fp) || total != size)
        return -1;
    sha1_final(&s, digest);
    return 0;
}

shared struct result sha(struct vm *pvm, uint8_t argc, struct value **argv) {
    FILE *fp;
    long size;
    unsigned char digest[20];
    unsigned i;
    if (argc < 1) return failure_einval(pvm);
    if (argv[0]->body.type != vt_string) return failure_einval(pvm);
    fp = fopen(argv[0]->body.string.base, "rb");
    if (!fp) return failure_posix(pvm);
    if (fseek(fp, 0, SEEK_END) != 0 || (size = ftell(fp)) < 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return failure(alloc_sz(pvm, "Cannot determine file size"));
    }
    if (size > MAX_FILE_SIZE) {
        fclose(fp);
        return failure(alloc_sz(pvm, "File exceeds 100 MiB"));
    }
    if (git_blob_sha1(fp, size, digest) != 0) {
        fclose(fp);
        return failure(alloc_sz(pvm, "Cannot read file or file changed while reading"));
    }
    fclose(fp);
    struct value *pv = alloc_string(pvm, NULL, 0);
    for (i = 0; i < sizeof digest; ++i)
        printf_to_string(&(pv->body.string), "%02x", (unsigned)digest[i]);
    return success(pv);
}
