/* by chatgpt */
#include <lib.h>

#if defined(_WIN32)
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #if defined(_MSC_VER)
        #pragma comment(lib, "Ws2_32.lib")
    #endif
#else
    #include <sys/types.h>
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <netdb.h>
#endif

#include "mongoose.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <time.h>

#if MG_TLS != MG_TLS_BUILTIN
    #error "This wrapper requires MG_TLS_BUILTIN"
#endif

#define TLS_TIMEOUT_MS  30000
#define TLS_POLL_MS     50
#define TLS_CA_LIMIT    (16U * 1024U * 1024U)
#define TLS_CHUNK_SIZE  16384
#define TLS_RECV_INIT   4096

#if defined(_WIN32)
    #define tls_inet_ntop InetNtopA
#else
    #define tls_inet_ntop inet_ntop
#endif

enum tls_stage {
    TLS_INIT,
    TLS_RESOLVED,
    TLS_CONNECTED,
    TLS_HANDSHAKE
};

struct tls {
    struct mg_mgr mgr;
    struct mg_connection *conn;

    char host[254];
    char error[256];
    char *ca;
    size_t ca_len;

    char *recv;
    size_t recv_len;
    size_t recv_cap;

    enum tls_stage stage;
    int mgr_initialized;
    int handshake;
    int closed;
    int failed;
};

static void tls_error_set(struct tls *tls, const char *msg) {
    if (tls->failed) return;
    tls->failed = 1;
    snprintf(tls->error, sizeof(tls->error), "%s",
        msg != NULL ? msg : "Unknown error");
}

static void tls_error_copy(char *dst, size_t size, const char *src) {
    if (dst != NULL && size > 0)
        snprintf(dst, size, "%s", src != NULL ? src : "Unknown error");
}

/* Use system time instead of SNTP. */
static int tls_init_time(void) {
    time_t now = time(NULL);
    uint64_t ms, uptime;
    if (mg_boot_timestamp_ms != 0) return 1;
    if (now <= 0 || (uint64_t) now > UINT64_MAX / 1000) return 0;
    ms = (uint64_t) now * 1000;
    uptime = mg_millis();
    if (ms <= uptime) return 0;
    mg_boot_timestamp_ms = ms - uptime;
    return 1;
}

/* Load a PEM CA file. */
static char *tls_load_ca(const char *path, size_t *len) {
    FILE *fp;
    long size;
    char *buf;
    fp = fopen(path, "rb");
    if (fp == NULL) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0 ||
        (size = ftell(fp)) <= 0 ||
        (unsigned long) size > TLS_CA_LIMIT ||
        fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return NULL;
    }
    buf = (char *) malloc((size_t) size + 1);
    if (buf == NULL) {
        fclose(fp);
        return NULL;
    }
    if (fread(buf, 1, (size_t) size, fp) != (size_t) size) {
        free(buf);
        fclose(fp);
        return NULL;
    }
    fclose(fp);
    buf[size] = '\0';
    *len = (size_t) size;
    return buf;
}

/* System DNS resolver, IPv4 only. */
static int tls_resolve(const char *host, char *ip, size_t ip_size) {
    struct addrinfo hints, *result = NULL, *ai;
    int ok = 0;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, NULL, &hints, &result) != 0)
        return 0;
    for (ai = result; ai != NULL; ai = ai->ai_next) {
        struct sockaddr_in *addr = (struct sockaddr_in *) ai->ai_addr;
        if (tls_inet_ntop(AF_INET, &addr->sin_addr, ip, ip_size) != NULL) {
            ok = 1;
            break;
        }
    }
    freeaddrinfo(result);
    return ok;
}

/* Append data to the dynamic receive buffer. */
static int tls_recv_append(struct tls *tls, const char *data, size_t size) {
    size_t need, cap;
    char *p;
    if (size > SIZE_MAX - tls->recv_len) return 0;
    need = tls->recv_len + size;
    if (need > tls->recv_cap) {
        cap = tls->recv_cap ? tls->recv_cap : TLS_RECV_INIT;
        while (cap < need) {
            if (cap > SIZE_MAX / 2) {
                cap = need;
                break;
            }
            cap *= 2;
        }
        p = (char *) realloc(tls->recv, cap);
        if (p == NULL) return 0;
        tls->recv = p;
        tls->recv_cap = cap;
    }
    memcpy(tls->recv + tls->recv_len, data, size);
    tls->recv_len = need;
    return 1;
}

static const char *tls_stage_error(const struct tls *tls) {
    switch (tls->stage) {
        case TLS_INIT: return "Connection initialization failed";
        case TLS_RESOLVED: return "TCP connection failed";
        case TLS_CONNECTED:
        case TLS_HANDSHAKE: return "TLS handshake failed";
        default: return "Connection closed";
    }
}

/* Mongoose event callback. */
static void tls_event(struct mg_connection *c, int ev, void *ev_data) {
    struct tls *tls = (struct tls *) c->fn_data;
    switch (ev) {
        case MG_EV_CONNECT: {
            struct mg_tls_opts opts = {
                .ca = mg_str_n(tls->ca, tls->ca_len),
                .name = mg_str(tls->host)
            };
            tls->stage = TLS_CONNECTED;
            mg_tls_init(c, &opts);
            if (!tls->failed) tls->stage = TLS_HANDSHAKE;
            break;
        }
        case MG_EV_TLS_HS:
            tls->handshake = 1;
            break;
        case MG_EV_READ: {
            size_t n = c->recv.len;
            c->recv.len = 0;
            if (n > 0 && !tls->failed &&
                !tls_recv_append(tls, (const char *) c->recv.buf, n)) {
                tls_error_set(tls, "Receive buffer allocation failed");
                mg_error(c, "Receive buffer allocation failed");
            }
            break;
        }
        case MG_EV_ERROR:
            tls_error_set(tls,
                ev_data != NULL ? (const char *) ev_data : "Mongoose error");
            break;
        case MG_EV_POLL:
            if (c->is_closing && !tls->handshake && !tls->failed)
                tls_error_set(tls, tls_stage_error(tls));
            break;
        case MG_EV_CLOSE:
            tls->closed = 1;
            tls->conn = NULL;
            if (!tls->handshake && !tls->failed)
                tls_error_set(tls, "Connection closed before TLS handshake");
            break;
    }
}

/* Connect and complete the TLS handshake. */
static struct tls *tls_connect(const char *host, int port,
    const char *ca_file, char *error, size_t error_size) {
    struct tls *tls;
    char url[512], ip[16];
    size_t host_len;
    uint64_t start;
    tls_error_copy(error, error_size, "");
    if (host == NULL || ca_file == NULL || port < 1 || port > 65535) {
        tls_error_copy(error, error_size, "Invalid arguments");
        return NULL;
    }
    host_len = strlen(host);
    if (host_len == 0 || host_len >= 254 ||
        strpbrk(host, "/?#@: \t\r\n") != NULL) {
        tls_error_copy(error, error_size, "Invalid hostname");
        return NULL;
    }
    tls = (struct tls *) calloc(1, sizeof(*tls));
    if (tls == NULL) {
        tls_error_copy(error, error_size, "Out of memory");
        return NULL;
    }
    memcpy(tls->host, host, host_len + 1);
    tls->ca = tls_load_ca(ca_file, &tls->ca_len);
    if (tls->ca == NULL) {
        tls_error_set(tls, "Cannot load CA certificate file");
        goto fail;
    }
    mg_mgr_init(&tls->mgr);
    tls->mgr_initialized = 1;
    if (!tls_init_time()) {
        tls_error_set(tls, "Cannot initialize system time");
        goto fail;
    }
    if (!tls_resolve(host, ip, sizeof(ip))) {
        tls_error_set(tls, "System DNS resolution failed");
        goto fail;
    }
    tls->stage = TLS_RESOLVED;
    if (snprintf(url, sizeof(url), "tcp://%s:%d", ip, port) >=
        (int) sizeof(url)) {
        tls_error_set(tls, "Connection URL too long");
        goto fail;
    }
    tls->conn = mg_connect(&tls->mgr, url, tls_event, tls);
    if (tls->conn == NULL) {
        tls_error_set(tls, "mg_connect() failed");
        goto fail;
    }
    start = mg_millis();
    while (!tls->handshake && !tls->failed && !tls->closed) {
        if (mg_millis() - start >= TLS_TIMEOUT_MS) {
            tls_error_set(tls, "Connection/TLS handshake timeout");
            break;
        }
        mg_mgr_poll(&tls->mgr, TLS_POLL_MS);
    }
    if (!tls->handshake || tls->failed || tls->closed) {
        if (!tls->failed)
            tls_error_set(tls, tls_stage_error(tls));
        goto fail;
    }
    return tls;
fail:
    if (tls->mgr_initialized) mg_mgr_free(&tls->mgr);
    tls_error_copy(error, error_size, tls->error);
    free(tls->recv);
    free(tls->ca);
    free(tls);
    return NULL;
}

/* Send all bytes. Returns size on success, -1 on error. */
static int tls_send(struct tls *tls, const char *data, size_t size) {
    size_t total = size;
    uint64_t start;
    if (tls == NULL) return -1;
    if (tls->failed || tls->closed || !tls->handshake) {
        if (!tls->error[0])
            tls_error_set(tls, tls->closed ?
                "Connection closed" : "Connection unavailable");
        return -1;
    }
    tls->error[0] = '\0';
    if ((data == NULL && size != 0) || size > INT_MAX) {
        tls_error_set(tls, "Invalid send arguments");
        return -1;
    }
    if (size == 0) return 0;
    start = mg_millis();
    while (size > 0) {
        size_t n = size < TLS_CHUNK_SIZE ? size : TLS_CHUNK_SIZE;
        if (tls->conn == NULL || !mg_send(tls->conn, data, n)) {
            tls_error_set(tls, "mg_send() failed");
            return -1;
        }
        while (tls->conn != NULL && tls->conn->send.len != 0 &&
            !tls->failed && !tls->closed) {
            if (mg_millis() - start >= TLS_TIMEOUT_MS) {
                tls_error_set(tls, "Send timeout");
                if (tls->conn != NULL)
                    tls->conn->is_closing = 1;
                return -1;
            }
            mg_mgr_poll(&tls->mgr, TLS_POLL_MS);
        }
        if (tls->failed || tls->closed || tls->conn == NULL) {
            if (!tls->error[0])
                tls_error_set(tls, "Connection closed during send");
            return -1;
        }
        data += n;
        size -= n;
    }
    return (int) total;
}

/*
 * Receive until connection close or timeout.
 * Returns all received data in one malloc-allocated buffer.
 * Caller must free() the returned pointer.
 * *psize receives the byte count. Data is not NUL-terminated.
 * Partial data is returned on timeout or connection error.
 */
static char *tls_recv(struct tls *tls, size_t *psize) {
    char *data;
    uint64_t start;
    if (psize != NULL) *psize = 0;
    if (tls == NULL || psize == NULL || !tls->handshake)
        return NULL;
    if (!tls->failed) tls->error[0] = '\0';
    start = mg_millis();
    while (!tls->closed && !tls->failed) {
        if (mg_millis() - start >= TLS_TIMEOUT_MS) {
            snprintf(tls->error, sizeof(tls->error), "Receive timeout");
            break;
        }
        mg_mgr_poll(&tls->mgr, TLS_POLL_MS);
    }
    if (tls->recv_len == 0) return NULL;
    data = tls->recv;
    *psize = tls->recv_len;
    tls->recv = NULL;
    tls->recv_len = 0;
    tls->recv_cap = 0;
    return data;
}

static const char *tls_error(struct tls *tls) {
    return tls != NULL ? tls->error : "Invalid TLS handle";
}

static void tls_close(struct tls *tls) {
    if (tls == NULL) return;
    if (tls->mgr_initialized) mg_mgr_free(&tls->mgr);
    free(tls->recv);
    free(tls->ca);
    free(tls);
}

shared struct result mg_disable_log(struct vm *pvm, uint8_t argc, struct value **argv) {
    mg_log_set(MG_LL_NONE);
    return success(alloc_null(pvm));
}

shared struct result sconnect(struct vm *pvm, uint8_t argc, struct value **argv) {
    if (argc < 3) return failure_einval(pvm);
    if (argv[0]->body.type != vt_string) return failure_einval(pvm);
    if (argv[1]->body.type != vt_number) return failure_einval(pvm);
    if (argv[2]->body.type != vt_string) return failure_einval(pvm);
    char error[256] = {};
    struct tls *tls = tls_connect(
            argv[0]->body.string.base,
            (int)argv[1]->body.number,
            argv[2]->body.string.base,
            error, sizeof(error));
    if (!tls) return failure(alloc_sz(pvm, error));
    return success(alloc_c_data(pvm, tls, tls_close));
}

static struct tls *get_tls_from_arg0(uint8_t argc, struct value **argv) {
    if (argc < 1) goto error;
    if (argv[0]->body.type != vt_c_data || argv[0]->body.c_data.destructor != tls_close) goto error;
    struct tls *tls = (struct tls *)(argv[0]->body.c_data.data);
    if (!tls) goto error;
    return tls;
error:
    errno = EINVAL;
    return NULL;
}

shared struct result ssend(struct vm *pvm, uint8_t argc, struct value **argv) {
    struct tls *tls = get_tls_from_arg0(argc, argv);
    if (!tls) return failure_posix(pvm);
    if (argc < 2) return failure_einval(pvm);
    if (argv[1]->body.type != vt_string) return failure_einval(pvm);
    int ret = tls_send(
            tls,
            argv[1]->body.string.base,
            argv[1]->body.string.length);
    // trace_expr("%d", ret);
    if (ret < 0) return failure(alloc_sz(pvm, tls_error(tls)));
    return success(alloc_number(pvm, (double)ret));
}

shared struct result srecv(struct vm *pvm, uint8_t argc, struct value **argv) {
    struct tls *tls = get_tls_from_arg0(argc, argv);
    if (!tls) return failure_posix(pvm);
    size_t len = 0;
    char *buf = tls_recv(tls, &len);
    if (!buf) return failure(alloc_sz(pvm, tls_error(tls)));
    struct value *pv = alloc_string(pvm, buf, len);
    free(buf);
    return success(pv);
}

shared struct result sclose(struct vm *pvm, uint8_t argc, struct value **argv) {
    struct tls *tls = get_tls_from_arg0(argc, argv);
    if (!tls) goto end; /* 资源释放函数永不抛出异常 */
    tls_close(tls);
    argv[0]->body.c_data.data = NULL; /* 务必置空 */
end:
    return success(alloc_null(pvm));
}