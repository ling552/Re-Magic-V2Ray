// quicping: one QUIC handshake to a Hysteria2 server, printed as milliseconds.
//
// A Hysteria2 server answers a plain HTTP/3 request on its own QUIC port (its
// masquerade page), so the handshake completes without auth and without a valid
// certificate. CURLINFO_APPCONNECT_TIME_T is the point where curl's ngtcp2 backend
// finished the handshake - one round trip, which is what a latency test wants.
//
// Every socket is opened here with SO_MARK = 255: in root mode mangle marks every
// uid, and an unmarked root socket would be routed into the tunnel, where this
// handshake could never reach the server's reply. Setting the mark is best effort
// (EPERM in non-root mode, where the app is already outside its own VPN).

#include <arpa/inet.h>
#include <curl/curl.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

constexpr int kMark = 255;

void mark_socket(curl_socket_t fd) {
    int mark = kMark;
    (void)setsockopt(fd, SOL_SOCKET, SO_MARK, &mark, sizeof mark);
}

curl_socket_t open_cb(void*, curlsocktype, struct curl_sockaddr* a) {
    curl_socket_t fd = socket(a->family, a->socktype, a->protocol);
    if (fd != CURL_SOCKET_BAD) mark_socket(fd);
    return fd;
}

int sockopt_cb(void*, curl_socket_t fd, curlsocktype) {
    mark_socket(fd);
    return CURL_SOCKOPT_OK;
}

bool is_ip(const char* h) {
    in_addr v4;
    in6_addr v6;
    return inet_pton(AF_INET, h, &v4) == 1 || inet_pton(AF_INET6, h, &v6) == 1;
}

bool is_ip6(const char* h) {
    in6_addr v6;
    return inet_pton(AF_INET6, h, &v6) == 1;
}

}  // namespace

int run_quicping(int argc, char* argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Usage: quicping <host> <port> <timeout_ms> [sni]\n");
        return 2;
    }
    const char* host = argv[1];
    int port = atoi(argv[2]);
    int timeout_ms = argc > 3 ? atoi(argv[3]) : 8000;
    const char* sni = (argc > 4 && argv[4][0]) ? argv[4] : host;
    if (!host[0] || port <= 0 || port > 65535 || timeout_ms < 1000) return 2;

    std::string url_host = is_ip6(sni) ? std::string("[") + sni + "]" : std::string(sni);
    std::string url = "https://" + url_host + ":" + std::to_string(port) + "/";

    // --resolve equivalent: dial the numeric address under the domain name, so the
    // SNI and Host header stay what the node expects.
    struct curl_slist* resolve = nullptr;
    if (is_ip(host) && strcmp(host, sni) != 0) {
        std::string addr = is_ip6(host) ? std::string("[") + host + "]" : std::string(host);
        std::string entry = std::string(sni) + ":" + std::to_string(port) + ":" + addr;
        resolve = curl_slist_append(nullptr, entry.c_str());
    }

    curl_global_init(CURL_GLOBAL_DEFAULT);
    CURL* h = curl_easy_init();
    if (!h) {
        if (resolve) curl_slist_free_all(resolve);
        curl_global_cleanup();
        return 3;
    }

    curl_easy_setopt(h, CURLOPT_URL, url.c_str());
    curl_easy_setopt(h, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_3ONLY);
    curl_easy_setopt(h, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(h, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(h, CURLOPT_NOBODY, 1L);      // HEAD: the masquerade answers it at once
    curl_easy_setopt(h, CURLOPT_TIMEOUT_MS, (long)timeout_ms);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT_MS, (long)timeout_ms);
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(h, CURLOPT_PROXY, "");       // ignore http_proxy / ALL_PROXY from the shell
    curl_easy_setopt(h, CURLOPT_OPENSOCKETFUNCTION, open_cb);
    curl_easy_setopt(h, CURLOPT_SOCKOPTFUNCTION, sockopt_cb);
    if (resolve) curl_easy_setopt(h, CURLOPT_RESOLVE, resolve);

    CURLcode rc = curl_easy_perform(h);
    curl_off_t usec = 0;
    curl_easy_getinfo(h, CURLINFO_APPCONNECT_TIME_T, &usec);

    curl_easy_cleanup(h);
    if (resolve) curl_slist_free_all(resolve);
    curl_global_cleanup();

    if (usec <= 0) {
        fprintf(stderr, "quicping: no QUIC handshake (%s)\n", curl_easy_strerror(rc));
        return 1;
    }
    long long ms = (long long)(usec / 1000);
    if (ms < 1) ms = 1;
    printf("%lld\n", ms);
    return 0;
}
