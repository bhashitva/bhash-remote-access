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
#ifndef HOME_PORT
#define HOME_PORT 43489
#endif
#ifndef VIEWER_PORT
#define VIEWER_PORT 43389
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
    int preface_received, peer_closed, viewer_hangup;
    unsigned long long tunnel_id;
    uint64_t from_desktop, to_desktop;


    ULONGLONG deadline;
    unsigned char pin[32];
    unsigned char outgoing[16384], incoming[16384];
} Session;

extern int64_t bhash_remote_session(Session *session);

static int socket_error(const char *operation, int error) {
    fprintf(stderr, "%s failed (Winsock %d).\n", operation, error);
    return -1;
}

static int provider_error(const char *operation, int64_t result) {
    fprintf(stderr, "%s failed (TLS/BIO result %lld).\n", operation, (long long)result);
    return -1;
}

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

// RDP negotiation is client-initiated. Peek without consuming application bytes.
// A bare TCP probe must not open a desktop connection or consume the listener.
static int wait_for_viewer(SOCKET client) {
    ULONGLONG deadline = GetTickCount64() + 30000;
    for (;;) {
        char first;
        int n = recv(client, &first, 1, MSG_PEEK);
        if (n > 0) return 1;
        if (n == 0) return 0;
        int error = WSAGetLastError();
        if (error == WSAECONNRESET || error == WSAECONNABORTED) return 0;
        if (error != WSAEWOULDBLOCK) return socket_error("Viewer peek", error);
        ULONGLONG now = GetTickCount64();
        if (now >= deadline) return 0;
        WSAPOLLFD fd = {client, POLLRDNORM, 0};
        int ready = WSAPoll(&fd, 1, (int)(deadline - now));
        if (ready < 0) return socket_error("Viewer poll", WSAGetLastError());
        if (!ready) return 0;
        if (fd.revents & POLLNVAL) return socket_error("Viewer poll", WSAENOTSOCK);
        // On HUP or ERR, recv reports the reason, including a normal EOF.
    }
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
            if (available < 0 || available > (int64_t)sizeof(s->wire)) return provider_error("Output BIO size", available);
            if (!available) return 1;
            int64_t read = bhash_bio_read(s->output, (uintptr_t)s->wire, available);
            if (read != available) return provider_error("Output BIO read", read);
            s->pending = (int)available;
            s->offset = 0;
        }
        int n = send(s->network, (char *)s->wire + s->offset, s->pending, 0);
        if (n == SOCKET_ERROR) {
            int error = WSAGetLastError();
            return error == WSAEWOULDBLOCK ? 0 : socket_error("Relay send", error);
        }
        if (n == 0) return provider_error("Relay send returned zero", n);
        s->offset += n;
        s->pending -= n;
    }
}

static int receive_wire(Session *s) {
    unsigned char buffer[16384];
    int64_t queued = bhash_bio_pending(s->input);
    if (queued < 0 || queued > 32768) return provider_error("Input BIO size", queued);
    int n = recv(s->network, (char *)buffer, sizeof(buffer), 0);
    if (n == SOCKET_ERROR) {
        int error = WSAGetLastError();
        return error == WSAEWOULDBLOCK ? 0 : socket_error("Relay receive", error);
    }
    if (n == 0) {
        fputs("Relay TCP EOF before authenticated TLS close.\n", stderr);
        return -1;
    }
    int start = 0;
    if (s->home && s->preface_received < 8) {
        // Identify the application and protocol version before accepting TLS records.
        const char *preface = "BRDP/1\r\n";
        start = 8 - s->preface_received;
        if (start > n) start = n;
        if (memcmp(buffer, preface + s->preface_received, start)) {
            fputs("Invalid relay protocol preface.\n", stderr);
            return -1;
        }
        s->preface_received += start;
        if (start == n) return 0;
    }
    int64_t written = bhash_bio_write(s->input, (uintptr_t)(buffer + start), n - start);
    if (written != n - start) return provider_error("Input BIO write", written);
    return 1;
}

int64_t tls_step(Session *s) {
    if (GetTickCount64() >= s->deadline) {
        fputs("TLS handshake timed out.\n", stderr);
        return -1;
    }
    int sent = flush(s);
    if (sent <= 0) return sent;
    if (!s->verified) {
        int wire = receive_wire(s);
        if (wire < 0) return -1;
        int64_t result = bhash_tls13_step(s->tls);
        if (result < 0 || result > 1) return provider_error("TLS handshake", result);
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
    if (s->local == INVALID_SOCKET) {
        fprintf(stderr, "Could not connect to local desktop port %d.\n", DESKTOP_PORT);
        return -1;
    }
    printf("Bhash tunnel #%llu connected. %s\n", s->tunnel_id,
           s->home ? "Windows RDP is reachable." : "Windows sign-in happens in Remote Desktop.");
    return 1;
}

// MSTSC can abandon one TCP connection and immediately open another.
// A viewer reset must still send an authenticated close to the home agent.
static int64_t local_socket_error(Session *s, const char *operation, int error) {
    if (!s->home && (error == WSAECONNRESET || error == WSAECONNABORTED ||
                     (error == WSAEWOULDBLOCK && s->viewer_hangup))) {
        printf("Remote Desktop closed its local connection. Closing Bhash tunnel #%llu.\n", s->tunnel_id);
        return -2;
    }
    return error == WSAEWOULDBLOCK ? 0 : socket_error(operation, error);
}

int64_t local_read(Session *s) {
    int n = recv(s->local, (char *)s->outgoing, sizeof(s->outgoing), 0);
    if (n == SOCKET_ERROR) {
        int error = WSAGetLastError();
        return local_socket_error(s, "Local receive", error);
    }
    if (!n) return -2;
    s->from_desktop += (uint64_t)n;
    return n;
}

int64_t local_write(Session *s, int64_t offset, int64_t count) {
    int n = send(s->local, (char *)s->incoming + offset, (int)count, 0);
    if (n == SOCKET_ERROR) {
        int error = WSAGetLastError();
        return local_socket_error(s, "Local send", error);
    }
    if (!n) return provider_error("Local send returned zero", n);
    s->to_desktop += (uint64_t)n;
    return n;
}

int64_t tls_read(Session *s) {
    int64_t n = bhash_tls13_read(s->tls, (uintptr_t)s->incoming, sizeof(s->incoming));
    if (n == 0) {
        int ready = receive_wire(s);
        if (ready < 0) return ready;
        if (ready > 0) n = bhash_tls13_read(s->tls, (uintptr_t)s->incoming, sizeof(s->incoming));
    }
    if (n == -2) s->peer_closed = 1;
    if (n < 0 && n != -2) return provider_error("TLS read", n);
    if (flush(s) < 0) return -1;
    return n;
}

int64_t tls_write(Session *s, int64_t count) {
    int sent = flush(s);
    if (sent <= 0) return sent;
    int64_t n = bhash_tls13_write(s->tls, (uintptr_t)s->outgoing, count);
    if (n < 0) return provider_error("TLS write", n);
    if (n > 0 && n != count) return provider_error("Partial TLS write", n);
    return flush(s) < 0 ? -1 : n;
}

int64_t wait_io(Session *s, int64_t sending, int64_t receiving) {
    WSAPOLLFD fds[2] = {{s->network, 0, 0}, {s->local, 0, 0}};
    if (s->pending) fds[0].events |= POLLWRNORM;
    if (!receiving) fds[0].events |= POLLRDNORM;
    if (!sending) fds[1].events |= POLLRDNORM;
    if (receiving) fds[1].events |= POLLWRNORM;
    int count = s->verified && s->local != INVALID_SOCKET ? 2 : 1;
    int ready = WSAPoll(fds, count, s->verified ? 30000 : 1000);
    if (ready < 0) return socket_error("Session poll", WSAGetLastError());
    for (int i = 0; i < count; ++i) {
        if (fds[i].revents & (POLLERR | POLLNVAL)) {
            int error = 0, len = sizeof(error);
            if (getsockopt(fds[i].fd, SOL_SOCKET, SO_ERROR, (char *)&error, &len))
                error = WSAGetLastError();
            if (i == 1 && !s->home && !(fds[i].revents & POLLNVAL) &&
                (error == WSAECONNRESET || error == WSAECONNABORTED ||
                 (error == 0 && (fds[i].revents & POLLHUP)))) {
                // SO_ERROR can consume the reset. Let recv drain any final bytes first.
                s->viewer_hangup = 1;
                continue;
            }
            fprintf(stderr, "%s poll failed (events 0x%x, Winsock %d).\n",
                    i == 0 ? "Relay" : "Local", (unsigned short)fds[i].revents, error);
            return -1;
        }
    }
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
    if (s->network == INVALID_SOCKET) {
        fputs("Relay connection could not be established.\n", stderr);
        return 1;
    }
    if (!nonblocking(s->network)) {
        socket_error("Relay nonblocking", WSAGetLastError());
        return 1;
    }
    s->input = bhash_bio_new();
    s->output = bhash_bio_new();
    if (!s->input || !s->output) { fputs("Could not allocate TLS BIOs.\n", stderr); return 1; }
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
    if (!ready) { fputs("Could not initialize TLS or device credentials.\n", stderr); return 1; }
    s->preface_received = 0;
    if (!s->home) {
        memcpy(s->wire, "BRDP/1\r\n", 8);
        s->offset = 0;
        s->pending = 8;
    }
    s->deadline = GetTickCount64() + 15000;
    int status = (int)bhash_remote_session(s);
    if (status == 0) {
        int64_t result = bhash_tls13_shutdown(s->tls);
        if (result != 1) {
            provider_error("TLS shutdown", result);
            return 4;
        }
        ULONGLONG deadline = GetTickCount64() + 5000;
        // Drain all encrypted output, not just one writable notification.
        // Wait briefly for the authenticated peer's close_notify before closing TCP.
        for (;;) {
            if (GetTickCount64() >= deadline) {
                fputs("TLS shutdown timed out waiting for the peer.\n", stderr);
                return 4;
            }
            int sent = flush(s);
            if (sent < 0) return 4;
            if (sent == 1 && s->peer_closed) break;
            if (!s->peer_closed) {
                int64_t n = tls_read(s);
                if (n < 0 && n != -2) return 4;
                if (n > 0 || n == -2) continue;
            }
            ULONGLONG now = GetTickCount64();
            if (now >= deadline) {
                fputs("TLS shutdown timed out waiting for the peer.\n", stderr);
                return 4;
            }
            WSAPOLLFD fd = {s->network, 0, 0};
            if (!s->peer_closed) fd.events |= POLLRDNORM;
            if (s->pending) fd.events |= POLLWRNORM;
            int ready = WSAPoll(&fd, 1, (int)(deadline - now));
            if (ready < 0) { socket_error("TLS shutdown poll", WSAGetLastError()); return 4; }
            if (!ready) { fputs("TLS shutdown timed out.\n", stderr); return 4; }
        }
        printf("Bhash tunnel #%llu closed.\n", s->tunnel_id);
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
    unsigned char pin[32];
    if (load("peer.sha256", pin, sizeof(pin)) != sizeof(pin)) {
        fputs("Invalid or missing device credentials.\n", stderr);
        return 1;
    }
    struct sockaddr_in remote = address(ip.s_addr, relay ? 43490 : HOME_PORT);
    SOCKET listener = listen_on(home ? remote : address(htonl(INADDR_LOOPBACK), VIEWER_PORT));
    if (listener == INVALID_SOCKET) {
        fputs("Could not bind the session listener.\n", stderr);
        return 1;
    }
    unsigned long long next_tunnel = 0;
    if (home) puts("Waiting for laptop.");
    else printf("Connect Remote Desktop to 127.0.0.1:%d.\n", VIEWER_PORT);
    for (;;) {
        // Use a new session for every accepted connection; no TLS state or buffered
        // payload survives a failed authentication or a disconnected viewer.
        Session s = {.home = home, .local = INVALID_SOCKET, .network = INVALID_SOCKET};
        memcpy(s.pin, pin, sizeof(pin));
        SOCKET client = accept(listener, NULL, NULL);
        if (client == INVALID_SOCKET) {
            socket_error("Accept", WSAGetLastError());
            break;
        }
        if (home) s.network = client;
        else {
            if (!nonblocking(client)) {
                socket_error("Viewer nonblocking", WSAGetLastError());
                closesocket(client);
                continue;
            }
            int viewer = wait_for_viewer(client);
            if (viewer <= 0) {
                if (viewer == 0) puts("Viewer disconnected or sent no data; waiting again.");
                closesocket(client);
                continue;
            }
            s.local = client;
            s.network = dial(remote);
        }
        s.tunnel_id = ++next_tunnel;
        int status = run(&s);
        if (status) {
            SYSTEMTIME now;
            GetLocalTime(&now);
            fprintf(stderr, "%04u-%02u-%02u %02u:%02u:%02u.%03u from_local=%llu to_local=%llu\n",
                    now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds,
                    (unsigned long long)s.from_desktop, (unsigned long long)s.to_desktop);
            fprintf(stderr, "%s Bhash tunnel #%llu failed (%d).\n",
                    home ? "Home" : "Laptop", s.tunnel_id, status);
        }
        if (s.tls) bhash_tls13_free(s.tls);
        if (s.input) bhash_bio_free(s.input);
        if (s.output) bhash_bio_free(s.output);
        if (s.network != INVALID_SOCKET) closesocket(s.network);
        if (s.local != INVALID_SOCKET) closesocket(s.local);
        SecureZeroMemory(&s, sizeof(s));
    }
    closesocket(listener);
    WSACleanup();
    return 1;
}
