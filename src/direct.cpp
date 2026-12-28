#include "direct.h"
#include <time.h>
#include "roots.h"
#include <mbedtls/hmac_drbg.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/ssl.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <fcntl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <memory>
#include <new>

#if defined(LOCAL_TLS_TEST) && defined(__WIIU__)
#error Test transport cannot be built for Wii U
#endif
#ifdef LOCAL_TLS_TEST
extern int testPort;
extern std::string testCA;
#endif

namespace Discord {

struct Session {
    mbedtls_ssl_context ssl{};
    mbedtls_ssl_config cfg{};
    mbedtls_x509_crt roots{};
    mbedtls_hmac_drbg_context rng{};
    const std::atomic<bool> &stop;
    int64_t (*clockMs)();
    int64_t deadline = 0;
    int fd = -1;
    Metrics *measure = nullptr;
    const Endpoint *owner = nullptr;
    void sample() {
        char marker;
        uintptr_t address = reinterpret_cast<uintptr_t>(&marker);
        if (measure && measure->stackTop > address && measure->stackTop-address <= 131072 &&
            measure->stackTop-address > measure->stackSample)
            measure->stackSample = unsigned(measure->stackTop-address);
    }

    Session(const std::atomic<bool> &flag, int64_t (*clock)()) : stop(flag), clockMs(clock) {
        mbedtls_ssl_init(&ssl);
        mbedtls_ssl_config_init(&cfg);
        mbedtls_x509_crt_init(&roots);
        mbedtls_hmac_drbg_init(&rng);
    }
    ~Session() {
        if (fd >= 0) close(fd);
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_config_free(&cfg);
        mbedtls_x509_crt_free(&roots);
        mbedtls_hmac_drbg_free(&rng);
    }

    // The installer provisions 64 private random bytes. Advance the seed
    // before using the connection and fail closed on any SD write error.
    bool seed(const char *name) {
        unsigned char buf[64]{};
        auto &m = *measure;
        m.seedStart = clockMs();
        auto last = m.seedStart;
        auto split = [&]() {
            auto end = clockMs();
            auto elapsed = end - last;
            last = end;
            return elapsed;
        };
        FILE *f = fopen(name, "r+b");
        m.seedOpen = split();
        if (!f) return false;
        auto tick = clockMs();
        bool ok = fread(buf, 1, sizeof(buf), f) == sizeof(buf) && fgetc(f) == EOF && !ferror(f);
        m.seedRead = split();
        bool varied = false;
        for (size_t i=1; i<sizeof(buf); ++i) varied |= buf[i] != buf[0];
        ok = ok && varied && !mbedtls_hmac_drbg_seed_buf(&rng, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), buf, sizeof(buf))
             && !mbedtls_hmac_drbg_update(&rng, reinterpret_cast<unsigned char *>(&tick), sizeof(tick))
             && !mbedtls_hmac_drbg_random(&rng, buf, sizeof(buf));
        m.seedPrepare = split();
        ok = ok && !fseek(f, 0, SEEK_SET);
        m.seedSeek = split();
        ok = ok && fwrite(buf, 1, sizeof(buf), f) == sizeof(buf);
        m.seedWrite = split();
        ok = ok && !fflush(f);
        m.seedFlush = split();
        mbedtls_platform_zeroize(buf, sizeof(buf));
        const int closed = fclose(f);
        m.seedClose = split();
        return closed == 0 && ok;
    }
    bool active() const { return !stop.load() && clockMs() < deadline; }
    bool waitFor(int result) {
        const bool read = result == MBEDTLS_ERR_SSL_WANT_READ;
        if (!read && result != MBEDTLS_ERR_SSL_WANT_WRITE) return false;
        while (active()) {
            fd_set set;
            FD_ZERO(&set);
            FD_SET(fd, &set);
            timeval timeout{0, 100000};
            int n = select(fd + 1, read ? &set : nullptr, read ? nullptr : &set, nullptr, &timeout);
            if (n > 0) return true;
            if (n < 0 && errno != EINTR) return false;
        }
        return false;
    }
    static int sendBytes(void *ctx, const unsigned char *data, size_t count) {
        static_cast<Session *>(ctx)->sample();
        int n = send(static_cast<Session *>(ctx)->fd, data, count, 0);
        if (n > 0) return n;
        return n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
            ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }
    static int readBytes(void *ctx, unsigned char *data, size_t count) {
        static_cast<Session *>(ctx)->sample();
        int n = recv(static_cast<Session *>(ctx)->fd, data, count, 0);
        if (n >= 0) return n;
        return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK
            ? MBEDTLS_ERR_SSL_WANT_READ : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }
    struct Timer {
        int64_t (*now)();
        int64_t &duration;
        int64_t start;
        Timer(int64_t (*clock)(), int64_t &field) : now(clock),duration(field),start(clock()) {}
        ~Timer() { duration=now()-start; }
    };
    int open(const char *host) {
        auto tick=clockMs();
        const char *certs = discordRoots;
        sockaddr_in address{};
        address.sin_family = AF_INET;
#ifdef LOCAL_TLS_TEST
        if (!testCA.empty()) certs = testCA.c_str();
        address.sin_port = htons(testPort);
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#else
        auto &m=*measure;
        auto resolve=[&] {
            addrinfo hints{}, *list=nullptr;
            hints.ai_family=AF_INET;
            hints.ai_socktype=SOCK_STREAM;
            ++m.dnsAttempts;
            auto start=clockMs();
            errno=0;
            m.dnsRc=getaddrinfo(host,nullptr,&hints,&list);
            m.dnsErr=m.dnsRc ? errno : 0;
            m.dns+=clockMs()-start;
            if (m.dnsRc) return false;
            if (!list) { m.dnsRc=-10001; return false; }
            bool found=false;
            for (auto *a=list;a;a=a->ai_next) {
                if (!a->ai_addr || a->ai_addrlen<sizeof(address) || a->ai_family!=AF_INET) continue;
                memcpy(&address,a->ai_addr,sizeof(address));
                found=true;
                break;
            }
            freeaddrinfo(list);
            if (!found) m.dnsRc=-10002;
            return found;
        };
        if (!resolve()) return DNS;
        address.sin_port = htons(443);
#endif
        tick=clockMs();
        if (stop.load() || mbedtls_x509_crt_parse(&roots, reinterpret_cast<const unsigned char *>(certs), strlen(certs)+1))
            return Trust;
        measure->roots=clockMs()-tick;
        {
            Timer tcpTimer(clockMs, measure->tcp);
            fd = socket(AF_INET, SOCK_STREAM, 0);
            if (fd >= FD_SETSIZE) { measure->socketError=EMFILE; return Connect; }
            if (fd < 0 || fcntl(fd, F_SETFL, O_NONBLOCK) < 0) { measure->socketError=errno; return Connect; }
            deadline = clockMs() + 8000;
            if (connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) < 0) {
                if ((errno != EINPROGRESS && errno != EWOULDBLOCK && errno != EALREADY) ||
                    !waitFor(MBEDTLS_ERR_SSL_WANT_WRITE)) {
                    measure->socketError=active()?errno:ETIMEDOUT;
                    return Connect;
                }
                int error = 0;
                socklen_t length = sizeof(error);
                if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length) || error) {
                    measure->socketError=error ? error : errno;
                    return Connect;
                }
            }
        }
        Timer tlsTimer(clockMs, measure->tls);
        if (mbedtls_ssl_config_defaults(&cfg, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT))
            return TLS;
        mbedtls_ssl_conf_authmode(&cfg, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&cfg, &roots, nullptr);
        mbedtls_ssl_conf_rng(&cfg, mbedtls_hmac_drbg_random, &rng);
        if (mbedtls_ssl_setup(&ssl, &cfg) || mbedtls_ssl_set_hostname(&ssl, host)) return TLS;
        mbedtls_ssl_set_bio(&ssl, this, sendBytes, readBytes, nullptr);
        deadline = clockMs() + 20000;
        while (active()) {
            int rc = mbedtls_ssl_handshake(&ssl);
            measure->tlsRc=rc;
            if (!rc) {
                measure->verify=mbedtls_ssl_get_verify_result(&ssl);
                return measure->verify==0 ? 0 : TLS;
            }
            if (!waitFor(rc)) { measure->verify=mbedtls_ssl_get_verify_result(&ssl); break; }
        }
        return TLS;
    }
    bool write(const char *data, size_t count) {
        while (count && active()) {
            int n = mbedtls_ssl_write(&ssl, reinterpret_cast<const unsigned char *>(data), count);
            if (n <= 0) {
                if (!waitFor(n)) return false;
                continue;
            }
            data += n;
            count -= n;
        }
        return !count;
    }
    // Never reuse a connection with an incomplete or ambiguous response.
    // Bound the header and drain only small, explicitly framed HTTP/1.1 replies.
    int status(bool &keep) {
        deadline = clockMs() + 20000;
        char buf[2048];
        std::string data;
        int code = 0;
        while (active() && data.size() < 16384) {
            int n = mbedtls_ssl_read(&ssl, reinterpret_cast<unsigned char *>(buf), sizeof(buf));
            if (n <= 0) {
                if (!waitFor(n)) break;
                continue;
            }
            data.append(buf, n);
            auto eol = data.find("\r\n");
            if (eol == std::string::npos) continue;
            if (!code) {
                if (sscanf(data.c_str(), "HTTP/1.%*1d %3d", &code) != 1 || code < 200 || code >= 600)
                    return Response;
                if (!keep || code >= 300 || !data.starts_with("HTTP/1.1 ")) {
                    keep = false;
                    return code;
                }
                deadline = clockMs() + 1500;
            }
            auto split = data.find("\r\n\r\n");
            if (split == std::string::npos) continue;
            bool lengthSet = false;
            size_t length = 0;
            for (size_t at=eol+2; at<split;) {
                auto end = data.find("\r\n", at);
                std::string h = data.substr(at, end-at);
                for (char &c : h) if (c>='A' && c<='Z') c += 'a'-'A';
                if (h.starts_with("transfer-encoding:") || h.starts_with("upgrade:") ||
                    (h.starts_with("connection:") && h.find("close") != std::string::npos)) {
                    keep=false;
                    return code;
                }
                if (h.starts_with("content-length:")) {
                    auto i = h.find_first_not_of(" \t",15);
                    if (lengthSet || i==std::string::npos || h.size()-i>5 ||
                        h.find_first_not_of("0123456789",i)!=std::string::npos) {
                        keep=false;
                        return code;
                    }
                    lengthSet=true;
                    for (;i<h.size();++i) length=length*10+(h[i]-'0');
                }
                at=end+2;
            }
            size_t received=data.size()-split-4;
            if ((!lengthSet && code!=204) || length>8192 || received>length ||
                (code==204 && length!=0)) {
                keep=false;
                return code;
            }
            if (received==length) return code;
        }
        keep=false;
        return code ? code : Response;
    }

    bool idle() {
        // A readable idle socket may contain a peer shutdown. Reconnect before
        // sending anything. Never repeat an ambiguous POST.
        if (mbedtls_ssl_check_pending(&ssl)) return false;
        fd_set set;
        FD_ZERO(&set);
        FD_SET(fd, &set);
        timeval timeout{0,0};
        return select(fd+1, &set, nullptr, nullptr, &timeout)==0;
    }
};

PairConnection::~PairConnection() { clear(); }
void PairConnection::clear() { delete saved; saved=nullptr; }

int upload(const Endpoint &endpoint, FILE *image, const char *extension, bool tv,
           const std::atomic<bool> &stop, int64_t (*clockMs)(), const char *seedFile,
           PairConnection *pair, bool first, Metrics *metrics, const char *memory, long memorySize) {
    if (stop.load() || endpoint.path.empty()) return Config;
    if (!extension) return File;
    long length = memorySize;
    if (!memory) {
        if (!image || fseek(image, 0, SEEK_END)) return File;
        length = ftell(image);
        if (fseek(image, 0, SEEK_SET)) return File;
    }
    if (length <= 0 || length > 10*1024*1024) return File;
    const char *mime = !strcmp(extension,"jpg") ? "jpeg" : !strcmp(extension,"png") ? "png" :
                       !strcmp(extension,"bmp") ? "bmp" : nullptr;
    if (!mime || (endpoint.forward && !strcmp(extension, "bmp"))) return File;
    const char *host = endpoint.forward ? "screenuploader.bakatrouble.me" : "discord.com";
    Metrics local;
    auto &m=metrics ? *metrics : local;
    m.bytes=length;
    bool keep=pair && first && tv && endpoint.reuse;
    std::unique_ptr<Session> current;
    if (pair && pair->saved) {
        if (!tv && !first && endpoint.reuse && pair->saved->owner==&endpoint && pair->saved->idle()) {
            current.reset(pair->saved);
            pair->saved=nullptr;
            m.reused=true;
        } else {
            pair->clear();
            m.stale=true;
        }
    }
    if (!current) {
        current.reset(new (std::nothrow) Session(stop,clockMs));
        if (!current) return TLS;
        current->owner=&endpoint;
        current->measure=&m;
        auto t=clockMs();
        bool seeded=current->seed(seedFile);
        m.seed=clockMs()-t;
        if (!seeded) return Seed;
        int rc=current->open(host);
        if (rc) return rc;
    }
    Session &client=*current;
    client.measure=&m;
    unsigned char random[16];
    if (mbedtls_hmac_drbg_random(&client.rng, random, sizeof(random))) return Seed;
    char boundary[33];
    for (size_t i=0; i<sizeof(random); ++i) snprintf(boundary+2*i, 3, "%02x", unsigned(random[i]));
    std::string start = std::string("--")+boundary+"\r\nContent-Disposition: form-data; name=\"files[0]\"; filename=\"WiiU-"+
                        (tv ? "TV" : "GamePad")+"."+extension+"\"\r\nContent-Type: image/"+mime+"\r\n\r\n";
    std::string end = std::string("\r\n--")+boundary+"--\r\n";
    std::string path = endpoint.path;
    std::string type = std::string("multipart/form-data; boundary=") + boundary;
    if (endpoint.forward) {
        // ScreenUploader requires 16 timestamp digits and 32 uppercase hex characters.
        // Use a synthetic identifier, never a Switch title or user's device ID.
        time_t now = time(nullptr);
        struct tm utc{};
        char stamp[20];
        if (now == (time_t)-1 || !gmtime_r(&now, &utc) ||
            strftime(stamp, sizeof(stamp), "%Y%m%d%H%M%S", &utc) != 14) return Config;
        path += std::string("?filename=") + stamp + "00-";
        for (char *c = boundary; *c; ++c)
            path += char(*c >= 'a' && *c <= 'f' ? *c-'a'+'A' : *c);
        path += std::string(".") + extension + "&caption=Wii%20U%20" + (tv ? "TV" : "GamePad");
        start.clear();
        end.clear();
        type = std::string("image/") + mime;
    }
    std::string headers = "POST "+path+" HTTP/1.1\r\nHost: "+host+"\r\nUser-Agent: ScreenshotWUPS\r\n"
                          "Connection: "+(keep ? "keep-alive" : "close")+"\r\nContent-Type: "+type+
                          "\r\nContent-Length: "+std::to_string(start.size()+length+end.size())+"\r\n\r\n";
    {
        Session::Timer sendTimer(clockMs,m.send);
        client.deadline = clockMs() + 90000;
        if (!client.write(headers.data(), headers.size()) || !client.write(start.data(), start.size())) return Send;
        m.bodyBegin = clockMs();
        char buf[8192];
        while (length > 0 && client.active()) {
            size_t n = static_cast<size_t>(length);
            if (n > sizeof(buf)) n = sizeof(buf);
            if (!memory) n = fread(buf, 1, n, image);
            if (!n || n > static_cast<size_t>(length)) return File;
            if (!client.write(memory ? memory : buf, n)) return Send;
            if (memory) memory += n;
            length -= n;
        }
        m.bodyEnd = clockMs();
        if (length || !client.write(end.data(), end.size())) return Send;
    }
    auto responseAt=clockMs();
    int status=client.status(keep);
    m.response=clockMs()-responseAt;
    if (keep && status>=200 && status<300 && !stop.load()) {
        client.measure=nullptr;
        pair->saved=current.release();
        m.kept=true;
    }
    return status;
}
}
