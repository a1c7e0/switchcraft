#include "lan_server.hpp"
#include "autotest.hpp"
#include "metadata.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <iomanip>
#include <netinet/in.h>
#include <poll.h>
#include <sstream>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include <zlib.h>

namespace sc {
namespace {

constexpr size_t kMaxFileBytes = 8u * 1024u * 1024u;
constexpr size_t kMaxTotalZipBytes = 64u * 1024u * 1024u;
constexpr size_t kMaxAttempts = 128u;
constexpr size_t kMaxCrashReports = 32u;

bool is_digits_only(const std::string &s) {
    if (s.empty())
        return false;
    for (unsigned char ch : s) {
        if (!std::isdigit(ch))
            return false;
    }
    return true;
}

bool starts_with(const std::string &s, const std::string &prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

bool ends_with(const std::string &s, const std::string &suffix) {
    return s.size() >= suffix.size() &&
           s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool is_static_allowed_log_name(const std::string &name) {
    static const char *const kAllowed[] = {
        "switch-diagnostics.log",
        "vulkan-test.log",
        "vulkan-present.log",
        "minecraft-launcher.log",
        "java-test.log",
        "ffi-test.log",
        "snapshot-vulkan.json",
        "zero-services-test.log",
        "java25-test.log",
        "java25-vm-stdout.log",
        "java25-vm-stderr.log",
        "switchcraft-java25.log",
        "switchcraft-java25-vm-stdout.log",
        "switchcraft-java25-vm-stderr.log",
        "launcher-task-report.json",
        "vulkan-present-result.json",
        "autotest-state.json",
        "launch-plan.json",
    };
    for (const char *item : kAllowed) {
        if (name == item)
            return true;
    }
    return false;
}

bool is_attempt_log_name(const std::string &name) {
    for (const std::string &prefix :
         {std::string("java25-vm-"), std::string("switchcraft-java25-vm-")}) {
        if (starts_with(name, prefix)) {
            for (const std::string &suffix :
                 {std::string("-stdout.log"), std::string("-stderr.log")}) {
                if (ends_with(name, suffix) &&
                    name.size() > prefix.size() + suffix.size()) {
                    std::string middle = name.substr(
                        prefix.size(), name.size() - prefix.size() - suffix.size());
                    if (is_digits_only(middle))
                        return true;
                }
            }
        }
    }
    if (starts_with(name, "vulkan-present-result-") && ends_with(name, ".json") &&
        name.size() > 27) {
        std::string middle = name.substr(22, name.size() - 27);
        if (is_digits_only(middle))
            return true;
    }
    return false;
}

bool is_crash_report_name(const std::string &name) {
    if (!starts_with(name, "hs_err_pid") || !ends_with(name, ".log"))
        return false;
    std::string middle = name.substr(10, name.size() - 14);
    return is_digits_only(middle);
}

bool path_has_symlink_component(const std::string &root, const std::string &relative,
                                std::string *err) {
    std::string cur = root;
    struct stat st {};
    if (lstat(cur.c_str(), &st) == 0 && S_ISLNK(st.st_mode)) {
        if (err)
            *err = "Refusing symlink root";
        return true;
    }
    size_t pos = 0;
    while (pos < relative.size()) {
        size_t slash = relative.find('/', pos);
        std::string seg =
            slash == std::string::npos ? relative.substr(pos) : relative.substr(pos, slash - pos);
        if (seg.empty() || seg == "." || seg == ".." ||
            seg.find('\\') != std::string::npos) {
            if (err)
                *err = "Invalid path component";
            return true;
        }
        cur += "/" + seg;
        if (lstat(cur.c_str(), &st) == 0 && S_ISLNK(st.st_mode)) {
            if (err)
                *err = "Refusing symlink component: " + relative;
            return true;
        }
        if (slash == std::string::npos)
            break;
        pos = slash + 1;
    }
    return false;
}

bool read_safe_file(const std::string &root, const std::string &relative,
                    std::string &out, bool *found, std::string *err) {
    *found = false;
    out.clear();
    if (path_has_symlink_component(root, relative, err))
        return false;
    std::string full = root + "/" + relative;
    struct stat st {};
    if (lstat(full.c_str(), &st) != 0) {
        if (errno == ENOENT)
            return true;
        if (err)
            *err = "Cannot stat file: " + relative;
        return false;
    }
    if (!S_ISREG(st.st_mode)) {
        if (err)
            *err = "Not a regular file: " + relative;
        return false;
    }
    if (static_cast<uint64_t>(st.st_size) > kMaxFileBytes) {
        if (err)
            *err = "File exceeds 8 MiB: " + relative;
        return false;
    }
    int flags = O_RDONLY;
#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif
    int fd = open(full.c_str(), flags);
    if (fd < 0) {
        if (err)
            *err = "Open failed: " + relative;
        return false;
    }
    *found = true;
    out.reserve(static_cast<size_t>(st.st_size));
    char buf[8192];
    ssize_t n = 0;
    while ((n = read(fd, buf, sizeof(buf))) > 0) {
        if (out.size() + static_cast<size_t>(n) > kMaxFileBytes) {
            close(fd);
            if (err)
                *err = "File exceeds 8 MiB during read: " + relative;
            return false;
        }
        out.append(buf, static_cast<size_t>(n));
    }
    close(fd);
    if (n < 0) {
        if (err)
            *err = "Read error: " + relative;
        return false;
    }
    return true;
}

std::string sha256_hex(const std::string &data) {
    // Pure standard C++ SHA-256 so LAN feedback ZIP collection.json matches
    // Python's hashlib.sha256 without external dependencies.
    static const uint32_t k[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u,
        0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
        0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u,
        0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
        0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
        0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
        0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au,
        0x5b9cca4fu, 0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
        0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
    auto rotr = [](uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); };
    uint32_t h[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                     0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    std::vector<uint8_t> msg(data.begin(), data.end());
    uint64_t bit_len = static_cast<uint64_t>(msg.size()) * 8ULL;
    msg.push_back(0x80);
    while ((msg.size() % 64) != 56)
        msg.push_back(0);
    for (int i = 7; i >= 0; --i)
        msg.push_back(static_cast<uint8_t>((bit_len >> (i * 8)) & 0xff));
    for (size_t off = 0; off < msg.size(); off += 64) {
        uint32_t w[64]{};
        for (size_t i = 0; i < 16; ++i) {
            size_t j = off + i * 4;
            w[i] = (uint32_t(msg[j]) << 24) | (uint32_t(msg[j + 1]) << 16) |
                   (uint32_t(msg[j + 2]) << 8) | uint32_t(msg[j + 3]);
        }
        for (size_t i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (size_t i = 0; i < 64; ++i) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = hh + S1 + ch + k[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            hh = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
        h[5] += f;
        h[6] += g;
        h[7] += hh;
    }
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (uint32_t v : h)
        oss << std::setw(8) << v;
    return oss.str();
}

void put16(std::string &buf, uint16_t v) {
    buf.push_back(static_cast<char>(v & 0xff));
    buf.push_back(static_cast<char>((v >> 8) & 0xff));
}
void put32(std::string &buf, uint32_t v) {
    buf.push_back(static_cast<char>(v & 0xff));
    buf.push_back(static_cast<char>((v >> 8) & 0xff));
    buf.push_back(static_cast<char>((v >> 16) & 0xff));
    buf.push_back(static_cast<char>((v >> 24) & 0xff));
}

bool deflate_raw(const std::string &in, std::string &out) {
    z_stream zs{};
    if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) !=
        Z_OK)
        return false;
    zs.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(in.data()));
    zs.avail_in = static_cast<uInt>(in.size());
    out.resize(deflateBound(&zs, static_cast<uLong>(in.size())));
    zs.next_out = reinterpret_cast<Bytef *>(&out[0]);
    zs.avail_out = static_cast<uInt>(out.size());
    int rc = deflate(&zs, Z_FINISH);
    size_t produced = zs.total_out;
    deflateEnd(&zs);
    if (rc != Z_STREAM_END)
        return false;
    out.resize(produced);
    return true;
}

std::string build_zip_archive(const std::vector<std::pair<std::string, std::string>> &entries) {
    struct Rec {
        std::string name;
        uint32_t crc;
        uint16_t method;
        uint32_t comp_size;
        uint32_t raw_size;
        uint32_t offset;
    };
    std::string zip;
    std::vector<Rec> recs;
    recs.reserve(entries.size());

    for (const auto &kv : entries) {
        const std::string &name = kv.first;
        const std::string &raw = kv.second;
        uint32_t crc = static_cast<uint32_t>(
            crc32(0L, reinterpret_cast<const Bytef *>(raw.data()), static_cast<uInt>(raw.size())));
        std::string compressed;
        uint16_t method = 0;
        const std::string *payload = &raw;
        if (!raw.empty() && deflate_raw(raw, compressed) && compressed.size() < raw.size()) {
            method = 8;
            payload = &compressed;
        }
        uint32_t offset = static_cast<uint32_t>(zip.size());
        put32(zip, 0x04034b50u);
        put16(zip, 20);
        put16(zip, 0x0800u); // UTF-8
        put16(zip, method);
        put16(zip, 0);
        put16(zip, 0x5421u);
        put32(zip, crc);
        put32(zip, static_cast<uint32_t>(payload->size()));
        put32(zip, static_cast<uint32_t>(raw.size()));
        put16(zip, static_cast<uint16_t>(name.size()));
        put16(zip, 0);
        zip.append(name);
        zip.append(*payload);
        recs.push_back({name, crc, method, static_cast<uint32_t>(payload->size()),
                        static_cast<uint32_t>(raw.size()), offset});
    }

    uint32_t cd_offset = static_cast<uint32_t>(zip.size());
    for (const auto &r : recs) {
        put32(zip, 0x02014b50u);
        put16(zip, 20);
        put16(zip, 20);
        put16(zip, 0x0800u);
        put16(zip, r.method);
        put16(zip, 0);
        put16(zip, 0x5421u);
        put32(zip, r.crc);
        put32(zip, r.comp_size);
        put32(zip, r.raw_size);
        put16(zip, static_cast<uint16_t>(r.name.size()));
        put16(zip, 0);
        put16(zip, 0);
        put16(zip, 0);
        put16(zip, 0);
        put32(zip, 0100644u << 16);
        put32(zip, r.offset);
        zip.append(r.name);
    }
    uint32_t cd_size = static_cast<uint32_t>(zip.size()) - cd_offset;
    put32(zip, 0x06054b50u);
    put16(zip, 0);
    put16(zip, 0);
    put16(zip, static_cast<uint16_t>(recs.size()));
    put16(zip, static_cast<uint16_t>(recs.size()));
    put32(zip, cd_size);
    put32(zip, cd_offset);
    put16(zip, 0);
    return zip;
}

bool collect_allowlisted(const std::string &sd_root,
                         std::vector<std::pair<std::string, std::string>> &contents,
                         std::vector<std::string> &missing, std::string *err) {
    contents.clear();
    missing.clear();
    std::vector<std::string> rels = {"manifest.json"};
    static const char *const kFixedLogs[] = {
        "switch-diagnostics.log", "vulkan-test.log", "vulkan-present.log",
        "minecraft-launcher.log", "java-test.log", "ffi-test.log",
        "snapshot-vulkan.json", "zero-services-test.log", "java25-test.log",
        "java25-vm-stdout.log", "java25-vm-stderr.log", "switchcraft-java25.log",
        "switchcraft-java25-vm-stdout.log", "switchcraft-java25-vm-stderr.log",
        "launcher-task-report.json", "vulkan-present-result.json",
        "autotest-state.json", "launch-plan.json"};
    for (const char *n : kFixedLogs)
        rels.push_back(std::string("switch/mc-runtime/logs/") + n);

    if (path_has_symlink_component(sd_root, "switch/mc-runtime/logs", err))
        return false;
    std::vector<std::string> attempts;
    std::string logs_dir = sd_root + "/switch/mc-runtime/logs";
    if (DIR *d = opendir(logs_dir.c_str())) {
        while (dirent *ent = readdir(d)) {
            std::string n = ent->d_name;
            if (is_attempt_log_name(n))
                attempts.push_back(n);
        }
        closedir(d);
    }
    std::sort(attempts.begin(), attempts.end());
    if (attempts.size() > kMaxAttempts) {
        if (err)
            *err = "More than 128 attempt captures; export separately";
        return false;
    }
    for (const auto &n : attempts)
        rels.push_back("switch/mc-runtime/logs/" + n);

    std::vector<std::string> crashes;
    for (const std::string &dir :
         {std::string("switch/java25-test"), std::string("switch/switchcraft-java25")}) {
        if (path_has_symlink_component(sd_root, dir, err))
            return false;
        std::string full = sd_root + "/" + dir;
        if (DIR *d = opendir(full.c_str())) {
            while (dirent *ent = readdir(d)) {
                std::string n = ent->d_name;
                if (is_crash_report_name(n))
                    crashes.push_back(dir + "/" + n);
            }
            closedir(d);
        }
    }
    std::sort(crashes.begin(), crashes.end());
    if (crashes.size() > kMaxCrashReports) {
        if (err)
            *err = "More than 32 crash reports";
        return false;
    }
    for (const auto &c : crashes)
        rels.push_back(c);

    size_t total = 0;
    for (const auto &rel : rels) {
        std::string data;
        bool found = false;
        if (!read_safe_file(sd_root, rel, data, &found, err))
            return false;
        if (!found)
            missing.push_back(rel);
        else {
            total += data.size();
            if (total > kMaxTotalZipBytes) {
                if (err)
                    *err = "Allowed files exceed 64 MiB total";
                return false;
            }
            contents.emplace_back(rel, std::move(data));
        }
    }
    return true;
}

std::string html_escape(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '&')
            out += "&amp;";
        else if (c == '<')
            out += "&lt;";
        else if (c == '>')
            out += "&gt;";
        else if (c == '"')
            out += "&quot;";
        else
            out += c;
    }
    return out;
}

std::string detect_lan_ip(const std::string &bind_ip) {
    if (bind_ip != "0.0.0.0" && !bind_ip.empty())
        return bind_ip;
#ifdef __SWITCH__
    if (R_SUCCEEDED(nifmInitialize(NifmServiceType_User))) {
        u32 addr = 0;
        Result rc = nifmGetCurrentIpAddress(&addr);
        nifmExit();
        if (R_SUCCEEDED(rc) && addr != 0) {
            const uint8_t *b = reinterpret_cast<const uint8_t *>(&addr);
            char buf[32]{};
            std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
            return buf;
        }
    }
#endif
    return "127.0.0.1";
}

bool send_all(int fd, const void *data, size_t size) {
    const char *p = static_cast<const char *>(data);
    size_t sent = 0;
    int flags = 0;
#ifdef MSG_NOSIGNAL
    flags |= MSG_NOSIGNAL;
#endif
    while (sent < size) {
        ssize_t n = send(fd, p + sent, size - sent, flags);
        if (n <= 0) {
            if (n < 0 && errno == EINTR)
                continue;
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

void send_response(int fd, int code, const char *status_text,
                   const char *content_type, const std::string &body,
                   const std::string &extra_headers = {}) {
    std::ostringstream hdr;
    hdr << "HTTP/1.1 " << code << " " << status_text << "\r\n"
        << "Content-Type: " << content_type << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Connection: close\r\n"
        << "Cache-Control: no-store\r\n"
        << extra_headers << "\r\n";
    std::string h = hdr.str();
    if (send_all(fd, h.data(), h.size()) && !body.empty())
        send_all(fd, body.data(), body.size());
}

} // namespace

LanServer::~LanServer() { stop(); }

#ifdef __SWITCH__
void LanServer::thread_entry(void *ctx) {
    static_cast<LanServer *>(ctx)->serve_loop();
}
#endif

bool LanServer::start(const std::string &sd_root, const std::string &runtime_root,
                      const std::string &bind_ip, uint16_t port, std::string *error) {
    stop();
    sd_root_ = sd_root;
    runtime_root_ = runtime_root;
    stop_requested_.store(false);
    last_error_.clear();

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        last_error_ = std::string("socket failed: ") + std::strerror(errno);
        if (error)
            *error = last_error_;
        return false;
    }
    int opt = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (bind_ip == "0.0.0.0" || bind_ip.empty()) {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    } else if (inet_pton(AF_INET, bind_ip.c_str(), &addr.sin_addr) != 1) {
        last_error_ = "Invalid bind address: " + bind_ip;
        close(fd);
        if (error)
            *error = last_error_;
        return false;
    }
    if (bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        last_error_ = std::string("bind failed: ") + std::strerror(errno);
        close(fd);
        if (error)
            *error = last_error_;
        return false;
    }
    if (listen(fd, 8) != 0) {
        last_error_ = std::string("listen failed: ") + std::strerror(errno);
        close(fd);
        if (error)
            *error = last_error_;
        return false;
    }
    sockaddr_in bound{};
    socklen_t len = sizeof(bound);
    if (getsockname(fd, reinterpret_cast<sockaddr *>(&bound), &len) == 0)
        port_.store(ntohs(bound.sin_port));
    else
        port_.store(port);

    advertised_ip_ = detect_lan_ip(bind_ip);
    listen_fd_ = fd;
    running_.store(true);

#ifdef __SWITCH__
    Result rc = threadCreate(&thread_, thread_entry, this, nullptr, 128 * 1024, 0x2c, -2);
    if (R_FAILED(rc)) {
        last_error_ = "threadCreate failed";
        close(listen_fd_);
        listen_fd_ = -1;
        running_.store(false);
        if (error)
            *error = last_error_;
        return false;
    }
    rc = threadStart(&thread_);
    if (R_FAILED(rc)) {
        threadClose(&thread_);
        close(listen_fd_);
        listen_fd_ = -1;
        running_.store(false);
        last_error_ = "threadStart failed";
        if (error)
            *error = last_error_;
        return false;
    }
    joinable_ = true;
#else
    thread_ = std::thread([this]() { serve_loop(); });
    joinable_ = true;
#endif
    return true;
}

void LanServer::stop() {
    stop_requested_.store(true);
    if (listen_fd_ >= 0) {
        shutdown(listen_fd_, SHUT_RDWR);
        close(listen_fd_);
        listen_fd_ = -1;
    }
    if (joinable_) {
#ifdef __SWITCH__
        threadWaitForExit(&thread_);
        threadClose(&thread_);
#else
        if (thread_.joinable())
            thread_.join();
#endif
        joinable_ = false;
    }
    running_.store(false);
    port_.store(0);
}

LanServerStatus LanServer::status() const {
    LanServerStatus s;
    s.running = running_.load();
    s.ip = advertised_ip_;
    s.port = port_.load();
    s.requests_served = requests_.load();
    s.last_error = last_error_;
    if (s.running && s.port != 0)
        s.url = "http://" + s.ip + ":" + std::to_string(s.port) + "/";
    return s;
}

void LanServer::serve_loop() {
    while (!stop_requested_.load()) {
        int lfd = listen_fd_;
        if (lfd < 0)
            break;
        pollfd pfd{lfd, POLLIN, 0};
        int prc = poll(&pfd, 1, 150);
        if (stop_requested_.load() || listen_fd_ < 0)
            break;
        if (prc <= 0 || !(pfd.revents & POLLIN))
            continue;
        sockaddr_in peer{};
        socklen_t plen = sizeof(peer);
        int cfd = accept(lfd, reinterpret_cast<sockaddr *>(&peer), &plen);
        if (cfd < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
                continue;
            break;
        }
        handle_client(cfd);
        close(cfd);
    }
    running_.store(false);
}

void LanServer::handle_client(int fd) {
    char req_buf[4096]{};
    ssize_t n = recv(fd, req_buf, sizeof(req_buf) - 1, 0);
    if (n <= 0)
        return;
    requests_.fetch_add(1);

    std::string req(req_buf, static_cast<size_t>(n));
    size_t sp1 = req.find(' ');
    size_t sp2 = sp1 == std::string::npos ? std::string::npos : req.find(' ', sp1 + 1);
    if (sp1 == std::string::npos || sp2 == std::string::npos) {
        send_response(fd, 400, "Bad Request", "text/plain", "Bad Request\n");
        return;
    }
    std::string method = req.substr(0, sp1);
    std::string path = req.substr(sp1 + 1, sp2 - sp1 - 1);
    size_t qpos = path.find('?');
    if (qpos != std::string::npos)
        path.resize(qpos);
    if (method != "GET" && method != "HEAD") {
        send_response(fd, 405, "Method Not Allowed", "text/plain", "Only GET/HEAD allowed\n");
        return;
    }

    if (path == "/feedback.zip") {
        std::vector<std::pair<std::string, std::string>> contents;
        std::vector<std::string> missing;
        std::string err;
        if (!collect_allowlisted(sd_root_, contents, missing, &err)) {
            send_response(fd, 403, "Forbidden", "text/plain; charset=utf-8", err + "\n");
            return;
        }
        if (contents.empty()) {
            send_response(fd, 404, "Not Found", "text/plain; charset=utf-8",
                          "No diagnostic logs found on SD.\n");
            return;
        }
        Json files_json = Json::array();
        for (const auto &kv : contents) {
            files_json.push_back(Json{{"path", kv.first},
                                      {"bytes", kv.second.size()},
                                      {"sha256", sha256_hex(kv.second)}});
        }
        Json summary = {
            {"hardware_status", "NOT VERIFIED by collection"},
            {"missing", missing},
            {"files", files_json},
            {"crash_reports",
             "allowlisted Java hs_err reports included when present; Atmosphere/system crash dumps are not collected"},
        };
        contents.emplace_back("collection.json", summary.dump(2) + "\n");
        std::string zip = build_zip_archive(contents);
        send_response(
            fd, 200, "OK", "application/zip", method == "HEAD" ? std::string{} : zip,
            "Content-Disposition: attachment; filename=\"switchcraft-feedback.zip\"\r\n");
        return;
    }

    if (path == "/api/status") {
        std::vector<std::pair<std::string, std::string>> contents;
        std::vector<std::string> missing;
        std::string err;
        bool ok = collect_allowlisted(sd_root_, contents, missing, &err);
        Json files = Json::array();
        for (const auto &kv : contents)
            files.push_back(Json{{"path", kv.first}, {"bytes", kv.second.size()}});
        auto suite = autotest_load(runtime_root_);
        Json steps = Json::array();
        for (const auto &st : suite.steps) {
            steps.push_back(Json{{"id", st.id},
                                 {"target_nro", st.target_nro},
                                 {"status", st.status},
                                 {"elapsed_ms", st.elapsed_ms},
                                 {"detail", st.detail}});
        }
        Json out = {
            {"running", true},
            {"ip", advertised_ip_},
            {"port", port_.load()},
            {"requests_served", requests_.load()},
            {"allowlist_ok", ok},
            {"files", files},
            {"autotest", {
                {"run_id", suite.run_id},
                {"passed", suite.passed_count},
                {"failed", suite.failed_count},
                {"crashed", suite.crashed_count},
                {"pending", suite.pending_count},
                {"steps", steps},
            }},
        };
        send_response(fd, 200, "OK", "application/json; charset=utf-8",
                      method == "HEAD" ? std::string{} : (out.dump(2) + "\n"));
        return;
    }

    if (starts_with(path, "/logs/")) {
        std::string name = path.substr(6);
        if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos ||
            name.find("..") != std::string::npos ||
            (!is_static_allowed_log_name(name) && !is_attempt_log_name(name))) {
            send_response(fd, 403, "Forbidden", "text/plain; charset=utf-8",
                          "File is not in the read-only diagnostic allowlist.\n");
            return;
        }
        std::string data, err;
        bool found = false;
        if (!read_safe_file(sd_root_, "switch/mc-runtime/logs/" + name, data, &found, &err)) {
            send_response(fd, 403, "Forbidden", "text/plain; charset=utf-8", err + "\n");
            return;
        }
        if (!found) {
            send_response(fd, 404, "Not Found", "text/plain; charset=utf-8",
                          "Log file not present yet.\n");
            return;
        }
        send_response(fd, 200, "OK", "text/plain; charset=utf-8",
                      method == "HEAD" ? std::string{} : data);
        return;
    }

    if (path == "/" || path == "/index.html") {
        std::vector<std::pair<std::string, std::string>> contents;
        std::vector<std::string> missing;
        std::string err;
        collect_allowlisted(sd_root_, contents, missing, &err);
        auto suite = autotest_load(runtime_root_);

        std::ostringstream html;
        html << "<!DOCTYPE html><html lang='en'><head><meta charset='utf-8'>"
             << "<meta name='viewport' content='width=device-width,initial-scale=1'>"
             << "<title>Switchcraft Diagnostics &amp; Logs</title>"
             << "<style>"
             << "body{font-family:system-ui,-apple-system,sans-serif;background:#111418;color:#ecf0f4;margin:0;padding:24px;}"
             << ".wrap{max-width:960px;margin:0 auto;}"
             << ".hero{background:#1b2028;border:1px solid #2c3440;border-radius:14px;padding:22px;display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:16px;}"
             << "h1{margin:0 0 6px;font-size:24px;}p.sub{margin:0;color:#9aa7b8;font-size:14px;}"
             << ".btn{background:#23d1c5;color:#081617;text-decoration:none;font-weight:700;padding:12px 20px;border-radius:10px;display:inline-block;}"
             << ".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(160px,1fr));gap:12px;margin:18px 0;}"
             << ".stat{background:#1b2028;border:1px solid #2c3440;border-radius:12px;padding:14px;}"
             << ".num{font-size:24px;font-weight:700;margin-top:4px;}"
             << "table{width:100%;border-collapse:collapse;background:#1b2028;border-radius:12px;overflow:hidden;border:1px solid #2c3440;margin-bottom:20px;}"
             << "th,td{padding:10px 14px;border-bottom:1px solid #262e39;text-align:left;font-size:14px;}"
             << "th{color:#9aa7b8;font-weight:600;background:#161b22;}"
             << ".pill{padding:3px 9px;border-radius:999px;font-size:12px;font-weight:700;}"
             << ".pass{background:#134e3a;color:#4ade80;}.fail,.crashed{background:#522026;color:#f87171;}.pending,.running,.untested{background:#262e39;color:#cbd5e1;}"
             << "ul.logs{list-style:none;padding:0;margin:0;background:#1b2028;border:1px solid #2c3440;border-radius:12px;}"
             << "ul.logs li{padding:10px 14px;border-bottom:1px solid #262e39;display:flex;justify-content:space-between;}"
             << "a.log{color:#36ded3;text-decoration:none;font-family:monospace;}"
             << "</style></head><body><div class='wrap'>"
             << "<div class='hero'><div><h1>Switchcraft LAN Log Server</h1>"
             << "<p class='sub'>Read-only diagnostic logs &amp; AutoTest report (No SD card removal needed)</p></div>"
             << "<a class='btn' href='/feedback.zip'>Download feedback.zip</a></div>"
             << "<div class='grid'>"
             << "<div class='stat'><div class='sub'>Passed</div><div class='num' style='color:#4ade80'>" << suite.passed_count << "</div></div>"
             << "<div class='stat'><div class='sub'>Failed / Crashed</div><div class='num' style='color:#f87171'>" << (suite.failed_count + suite.crashed_count) << "</div></div>"
             << "<div class='stat'><div class='sub'>Remaining / Pending</div><div class='num'>" << suite.pending_count << "</div></div>"
             << "<div class='stat'><div class='sub'>Exportable Files</div><div class='num'>" << contents.size() << "</div></div>"
             << "</div>"
             << "<table><thead><tr><th>Step</th><th>Target NRO</th><th>Status</th><th>Time</th><th>Detail</th></tr></thead><tbody>";
        for (const auto &st : suite.steps) {
            html << "<tr><td><b>" << html_escape(st.title_en) << "</b><br><span style='color:#9aa7b8;font-size:12px'>"
                 << html_escape(st.id) << "</span></td><td><code>" << html_escape(st.target_nro)
                 << "</code></td><td><span class='pill " << html_escape(st.status) << "'>"
                 << html_escape(st.status) << "</span></td><td>" << st.elapsed_ms << " ms</td><td>"
                 << html_escape(st.detail) << "</td></tr>";
        }
        html << "</tbody></table><h2>Allowlisted Diagnostic Logs</h2><ul class='logs'>";
        for (const auto &kv : contents) {
            std::string rel = kv.first;
            std::string link = rel;
            if (starts_with(rel, "switch/mc-runtime/logs/")) {
                std::string base = rel.substr(23);
                link = "<a class='log' href='/logs/" + html_escape(base) + "'>" + html_escape(rel) + "</a>";
            } else {
                link = "<span>" + html_escape(rel) + "</span>";
            }
            html << "<li>" << link << "<span style='color:#9aa7b8'>" << kv.second.size() << " bytes</span></li>";
        }
        html << "</ul></div></body></html>";
        send_response(fd, 200, "OK", "text/html; charset=utf-8",
                      method == "HEAD" ? std::string{} : html.str());
        return;
    }

    send_response(fd, 404, "Not Found", "text/plain; charset=utf-8", "Not Found\n");
}

} // namespace sc
