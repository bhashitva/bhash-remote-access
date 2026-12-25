#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bhashopenssl.h>
#include <bcrypt.h>
#include <time.h>
#include <openssl/ssl.h>
#include "internal.h"
#include <openssl/evp.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>

#ifndef DESKTOP_PORT
#define DESKTOP_PORT 3389
#endif

typedef struct {
    SOCKET network, local;
    bhash_tls13 tls;
    bhash_bio input, output;
    unsigned char wire[65536];
    int pending, offset;
    struct { uint64_t length; unsigned char list[32768]; } peer;
    uint64_t verification;
    int home, verified;
    int preface_received;

    ULONGLONG deadline;
    unsigned char pin[32];
    unsigned char outgoing[16384], incoming[16384];
} Session;

extern int64_t bhash_remote_session(Session *session);

static int nonblocking(SOCKET socket) {
    u_long on = 1;
    return ioctlsocket(socket, FIONBIO, &on) == 0;
}

static struct sockaddr_in address(unsigned long ip, unsigned short port) {
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = ip;
    addr.sin_port = htons(port);
    return addr;
}

static SOCKET dial(struct sockaddr_in addr) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return s;
    if (nonblocking(s)) {
        if (connect(s, (struct sockaddr *)&addr, sizeof(addr)) == 0) return s;
        if (WSAGetLastError() == WSAEWOULDBLOCK) {
            WSAPOLLFD fd = {s, POLLWRNORM, 0};
            int error;
            int len = sizeof(error);
            if (WSAPoll(&fd, 1, 8000) == 1 && (fd.revents & POLLWRNORM) &&
                !getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&error, &len) && !error) return s;
        }
    }
    closesocket(s);
    return INVALID_SOCKET;
}

static SOCKET listen_on(struct sockaddr_in addr) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return s;
    int exclusive = 1;
    if (!setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (char *)&exclusive, sizeof(exclusive)) &&
        !bind(s, (struct sockaddr *)&addr, sizeof(addr)) && !listen(s, 1)) return s;
    closesocket(s);
    return INVALID_SOCKET;
}

// Keep the provider's in-memory BIOs bounded, including during TCP backpressure.
static int flush(Session *s) {
    for (;;) {
        if (!s->pending) {
            int64_t available = bhash_bio_pending(s->output);
            if (available < 0 || available > (int64_t)sizeof(s->wire)) return -1;
            if (!available) return 1;
            if (bhash_bio_read(s->output, (uintptr_t)s->wire, available) != available) return -1;
            s->pending = (int)available;
            s->offset = 0;
        }
        int n = send(s->network, (char *)s->wire + s->offset, s->pending, 0);
        if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) return 0;
        if (n <= 0) return -1;
        s->offset += n;
        s->pending -= n;
    }
}

static int receive_wire(Session *s) {
    unsigned char buffer[16384];
    if (bhash_bio_pending(s->input) > 32768) return -1;
    int n = recv(s->network, (char *)buffer, sizeof(buffer), 0);
    if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) return 0;
    if (n <= 0) return -1;
    int start = 0;
    if (s->home && s->preface_received < 8) {
        // Identify the application and protocol version before accepting TLS records.
        const char *preface = "BRDP/1\r\n";
        start = 8 - s->preface_received;
        if (start > n) start = n;
        if (memcmp(buffer, preface + s->preface_received, start)) return -1;
        s->preface_received += start;
        if (start == n) return 0;
    }
    if (bhash_bio_write(s->input, (uintptr_t)(buffer + start), n - start) != n - start) return -1;
    return 1;
}

int64_t tls_step(Session *s) {
    if (GetTickCount64() >= s->deadline) return -1;
    int sent = flush(s);
    if (sent <= 0) return sent;
    if (!s->verified) {
        int wire = receive_wire(s);
        if (wire < 0) return -1;
        int64_t result = bhash_tls13_step(s->tls);
        if (result < 0 || result > 1) return -1;
        if (!result) return flush(s) < 0 ? -1 : 0;
    }
    unsigned char digest[32];
    if (s->home) {
        if (bhash_tls13_server_client_cert_sha256(s->tls, (uintptr_t)digest) != 1) return -1;
    } else {
        const unsigned char *p = s->peer.list;
        size_t size = ((size_t)p[0] << 16) | ((size_t)p[1] << 8) | p[2];
        if (!size || size + 3 > s->peer.length || s->peer.length > sizeof(s->peer.list)) return -1;
        p += 3;
        X509 *cert = d2i_X509(NULL, &p, (long)size);
        unsigned int length = 0;
        int ok = cert && X509_digest(cert, EVP_sha256(), digest, &length) && length == sizeof(digest);
        X509_free(cert);
        if (!ok) return -1;
    }
    if (memcmp(digest, s->pin, sizeof(digest))) {
        fputs("Peer certificate pin mismatch.\n", stderr);
        return -1;
    }
    s->verified = 1;
    return flush(s);
}

int64_t open_desktop(Session *s) {
    if (!s->verified) return -1;
    if (s->home) s->local = dial(address(htonl(INADDR_LOOPBACK), DESKTOP_PORT));
    if (s->local == INVALID_SOCKET) return -1;
    puts("Authenticated desktop session established.");
    return 1;
}

int64_t local_read(Session *s) {
    int n = recv(s->local, (char *)s->outgoing, sizeof(s->outgoing), 0);
    if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) return 0;
    return n == 0 ? -2 : n;
}

int64_t local_write(Session *s, int64_t offset, int64_t count) {
    int n = send(s->local, (char *)s->incoming + offset, (int)count, 0);
    if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) return 0;
    return n > 0 ? n : -1;
}

int64_t tls_read(Session *s) {
    int64_t n = bhash_tls13_read(s->tls, (uintptr_t)s->incoming, sizeof(s->incoming));
    if (n == 0) {
        int ready = receive_wire(s);
        if (ready <= 0) return ready;
        n = bhash_tls13_read(s->tls, (uintptr_t)s->incoming, sizeof(s->incoming));
    }
    if (flush(s) < 0) return -1;
    return n;
}

int64_t tls_write(Session *s, int64_t count) {
    int sent = flush(s);
    if (sent <= 0) return sent;
    int64_t n = bhash_tls13_write(s->tls, (uintptr_t)s->outgoing, count);
    return flush(s) < 0 ? -1 : n;
}

int64_t wait_io(Session *s, int64_t sending, int64_t receiving) {
    WSAPOLLFD fds[2] = {{s->network, 0, 0}, {s->local, 0, 0}};
    if (s->pending) fds[0].events |= POLLWRNORM;
    if (!receiving && !sending) fds[0].events |= POLLRDNORM;
    if (!sending && !receiving) fds[1].events |= POLLRDNORM;
    if (receiving) fds[1].events |= POLLWRNORM;
    int count = s->verified ? 2 : 1;
    int ready = WSAPoll(fds, count, s->verified ? 30000 : 1000);
    if (ready < 0) return -1;
    for (int i = 0; i < count; ++i)
        if (fds[i].revents & (POLLERR | POLLNVAL)) return -1;
    if (s->pending && flush(s) < 0) return -1;
    return 0;
}

static size_t load(const char *path, unsigned char *dest, size_t capacity) {
    FILE *file;
    if (fopen_s(&file, path, "rb")) return 0;
    size_t n = fread(dest, 1, capacity, file);
    if (fgetc(file) != EOF || ferror(file)) n = 0;
    fclose(file);
    return n;
}

static int run(Session *s) {
    if (s->network == INVALID_SOCKET || !nonblocking(s->network)) return 1;
    s->input = bhash_bio_new();
    s->output = bhash_bio_new();
    if (!s->input || !s->output) return 1;
    unsigned char cert[8192], key[8192], entropy[64], root[8192];
    size_t rootsize = load("ca.der", root, sizeof(root));
    size_t size = load("device.der", cert, sizeof(cert));
    size_t keysize = load("device.key", key, sizeof(key));
    int ready = 0;
    if (rootsize && size && keysize && !BCryptGenRandom(NULL, entropy, sizeof(entropy), BCRYPT_USE_SYSTEM_PREFERRED_RNG)) {
        bhash_tls13_der_certificate chain = {(uintptr_t)cert, size};
        const char *name = "home.remote.invalid";
        if (s->home) {
            s->tls = bhash_tls13_server_new_x509_p256((uintptr_t)&chain, 1, (uintptr_t)key, keysize,
                (uintptr_t)entropy, s->input, s->output);
            ready = s->tls && bhash_tls13_server_require_client_cert(s->tls, (uintptr_t)root, rootsize, time(NULL));
        } else {
            s->tls = bhash_tls13_new_x509((uintptr_t)root, rootsize, (uintptr_t)name, strlen(name),
                time(NULL), (uintptr_t)entropy, s->input, s->output);
            ready = s->tls && bhash_tls13_client_set_certificate(s->tls, (uintptr_t)&chain, 1, (uintptr_t)key, keysize)
                && bhash_compat_verify_peer(s->tls, 0, 0, 1, (uintptr_t)&s->peer, 0, (uintptr_t)&s->verification);
        }
    }
    SecureZeroMemory(key, sizeof(key));
    SecureZeroMemory(entropy, sizeof(entropy));
    if (!ready) return 1;
    s->preface_received = 0;
    if (!s->home) {
        memcpy(s->wire, "BRDP/1\r\n", 8);
        s->offset = 0;
        s->pending = 8;
    }
    s->deadline = GetTickCount64() + 15000;
    int status = (int)bhash_remote_session(s);
    if (status == 0) {
        if (bhash_tls13_shutdown(s->tls) != 1) return 4;
        int sent = flush(s);
        if (sent == 0) {
            WSAPOLLFD fd = {s->network, POLLWRNORM, 0};
            if (WSAPoll(&fd, 1, 2000) != 1 || flush(s) != 1) return 4;
        } else if (sent < 0) return 4;
        puts("Session closed.");
    }
    return status;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    int home = argc == 3 && !strcmp(argv[1], "home");
    struct in_addr ip;
    int relay = argc == 3 && !home && !strcmp(argv[2], "127.0.0.1:43490");
    if (argc != 3 || (!home && strcmp(argv[1], "laptop")) ||
        inet_pton(AF_INET, relay ? "127.0.0.1" : argv[2], &ip) != 1 ||
        (ntohl(ip.s_addr) != INADDR_LOOPBACK && (ntohl(ip.s_addr) & 0xffc00000) != 0x64400000)) {
        fputs("Usage: remote home|laptop <home Tailscale IPv4 or 127.0.0.1>\n", stderr);
        return 1;
    }
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data)) return 1;
    Session s = {.home = home, .local = INVALID_SOCKET, .network = INVALID_SOCKET};
    if (load("peer.sha256", s.pin, sizeof(s.pin)) != sizeof(s.pin)) {
        fputs("Invalid or missing device credentials.\n", stderr);
        return 1;
    }
    struct sockaddr_in remote = address(ip.s_addr, relay ? 43490 : 43489);
    SOCKET listener = listen_on(home ? remote : address(htonl(INADDR_LOOPBACK), 43389));
    if (listener == INVALID_SOCKET) {
        fputs("Could not bind the session listener.\n", stderr);
        return 1;
    }
    int status = 0;
    do {
        puts(home ? "Waiting for laptop." : "Connect Remote Desktop to 127.0.0.1:43389.");
        SOCKET client = accept(listener, NULL, NULL);
        if (client == INVALID_SOCKET) return 1;
        if (home) s.network = client;
        else {
            s.local = client;
            if (!nonblocking(client)) return 1;
            s.network = dial(remote);
        }
        status = run(&s);
        if (status) {
            fprintf(stderr, "%s session failed (%d).\n", home ? "Home" : "Laptop", status);
        }
        if (s.tls) bhash_tls13_free(s.tls);
        if (s.input) bhash_bio_free(s.input);
        if (s.output) bhash_bio_free(s.output);
        s.input = s.output = 0;
        s.pending = 0;
        s.peer.length = 0;
        s.verification = 0;
        if (s.network != INVALID_SOCKET) closesocket(s.network);
        if (s.local != INVALID_SOCKET) closesocket(s.local);
        s.network = s.local = INVALID_SOCKET;
        s.tls = 0;
        s.verified = 0;
        SecureZeroMemory(s.incoming, sizeof(s.incoming));
        SecureZeroMemory(s.outgoing, sizeof(s.outgoing));
    } while (home);
    closesocket(listener);
    WSACleanup();
    return status;
}
