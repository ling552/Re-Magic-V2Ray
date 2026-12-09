// quicping: one QUIC handshake to a Hysteria2 server, printed as milliseconds.
//
// A Hysteria2 server answers a plain HTTP/3 request on its own QUIC port (its
// masquerade page), so the handshake completes without auth and without a valid
// certificate. CURLINFO_APPCONNECT_TIME_T is the point where curl's ngtcp2 backend
// finished the handshake - one round trip, which is what a latency test wants.
//
// The name is resolved first, as the caller: root mode's tun rules capture every
// packet of every uid except xray's own dedicated uid (MV_XRAY_UID, see
// service/paths.h), so after resolving we switch to that uid and the handshake
// leaves through the real interface instead of being looped into the tunnel.
// Non-root has nothing to switch: the app is already outside its own VPN.

#include <arpa/inet.h>
#include <curl/curl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "service/paths.h"

namespace {

bool is_ip(const char* h) {
    in_addr v4;
    in6_addr v6;
    return inet_pton(AF_INET, h, &v4) == 1 || inet_pton(AF_INET6, h, &v6) == 1;
}

bool is_ip6(const char* h) {
    in6_addr v6;
    return inet_pton(AF_INET6, h, &v6) == 1;
}

// First address of <host>, IPv4 preferred (the tun carries both). Returns false when
// it does not resolve; the caller then reports a failure instead of dialling DNS.
bool resolve_first(const char* host, std::string& out) {
    struct addrinfo hints;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo* res = nullptr;
    if (getaddrinfo(host, nullptr, &hints, &res) != 0 || !res) return false;
    const struct addrinfo* best = nullptr;
    for (const struct addrinfo* ai = res; ai; ai = ai->ai_next) {
        if (ai->ai_family == AF_INET) { best = ai; break; }
        if (!best && ai->ai_family == AF_INET6) best = ai;
    }
    bool ok = false;
    if (best) {
        char buf[INET6_ADDRSTRLEN] = {0};
        if (getnameinfo(best->ai_addr, best->ai_addrlen, buf, sizeof buf, nullptr, 0, NI_NUMERICHOST) == 0) {
            out = buf; ok = true;
        }
    }
    freeaddrinfo(res);
    return ok;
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

    // SNI / Host header keeps the name the node expects; the socket dials a numeric
    // address, resolved above while still root.
    std::string addr;
    if (is_ip(host)) addr = host;
    else if (!resolve_first(host, addr)) {
        fprintf(stderr, "quicping: cannot resolve %s\n", host);
        return 1;
    }

    std::string url_host = is_ip6(sni) ? std::string("[") + sni + "]" : std::string(sni);
    std::string url = "https://" + url_host + ":" + std::to_string(port) + "/";

    struct curl_slist* resolve = nullptr;
    std::string entry = std::string(sni) + ":" + std::to_string(port) + ":" +
                        (is_ip6(addr.c_str()) ? std::string("[") + addr + "]" : addr);
    resolve = curl_slist_append(nullptr, entry.c_str());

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
    if (resolve) curl_easy_setopt(h, CURLOPT_RESOLVE, resolve);

    // Everything this process still needs is in memory and the address is resolved:
    // leave the tun's reach the same way xray does.
    if (geteuid() == 0) (void)!setresuid(MV_XRAY_UID, MV_XRAY_UID, MV_XRAY_UID);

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
