// PC test for src/dns_reply.cpp (the car's DNS answers). Not part of the firmware build.
//   g++ -std=c++17 -Wall -Wextra -Isrc tools/dns_reply_test.cpp src/dns_reply.cpp -o dns_reply_test
//   ./dns_reply_test            checks the answers, prints "all passed"
//   ./dns_reply_test serve 5353 answers real queries on 127.0.0.1:5353 (try: dig @127.0.0.1 -p 5353 captive.apple.com)

#include "dns_reply.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

#include <string>
#include <vector>

using namespace pixeldrift;

namespace {

int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #cond);                \
            failures++;                                                   \
        }                                                                 \
    } while (0)

const uint8_t IP[4] = {192, 168, 4, 1};
const char* const SSID = "PixelDrift-1AA0";

std::vector<uint8_t> query(const std::string& name, uint16_t type, uint16_t id = 0x1234, uint8_t flags = 0x01,
                           bool edns = false) {
    std::vector<uint8_t> q = {uint8_t(id >> 8), uint8_t(id), flags, 0, 0, 1, 0, 0, 0, 0, 0, uint8_t(edns ? 1 : 0)};
    size_t start = 0;
    while (start <= name.size() && !name.empty()) {
        size_t dot = name.find('.', start);
        if (dot == std::string::npos) dot = name.size();
        q.push_back(uint8_t(dot - start));
        for (size_t i = start; i < dot; i++) q.push_back(uint8_t(name[i]));
        start = dot + 1;
    }
    q.push_back(0);
    q.push_back(uint8_t(type >> 8));
    q.push_back(uint8_t(type));
    q.push_back(0);
    q.push_back(1);
    if (edns) {   // an OPT record, as Windows and Android add
        const uint8_t opt[] = {0, 0, 41, 0x10, 0, 0, 0, 0, 0, 0, 0};
        q.insert(q.end(), opt, opt + sizeof opt);
    }
    return q;
}

std::vector<uint8_t> reply(const std::vector<uint8_t>& q) {
    uint8_t buf[DNS_REPLY_MAX];
    const size_t len = dnsBuildReply(q.data(), q.size(), buf, sizeof buf, IP, SSID);
    return std::vector<uint8_t>(buf, buf + len);
}

uint16_t at16(const std::vector<uint8_t>& r, size_t i) { return uint16_t(r[i] << 8 | r[i + 1]); }

// Checks a reply with one A answer of 192.168.4.1, TTL 10, for a query of qlen bytes (no EDNS)
void checkAnswered(const std::vector<uint8_t>& q, const std::vector<uint8_t>& r, size_t questionEnd) {
    CHECK(r.size() == questionEnd + 16);
    if (r.size() != questionEnd + 16) return;
    CHECK(r[0] == q[0] && r[1] == q[1]);        // same ID
    CHECK(r[2] == (0x80 | 0x04 | 0x01));         // reply, authoritative, RD copied
    CHECK(r[3] == 0x80);                         // RA, no error
    CHECK(at16(r, 4) == 1 && at16(r, 6) == 1 && at16(r, 8) == 0 && at16(r, 10) == 0);
    CHECK(memcmp(r.data() + 12, q.data() + 12, questionEnd - 12) == 0);   // question echoed
    const size_t a = questionEnd;
    CHECK(at16(r, a) == 0xC00C);
    CHECK(at16(r, a + 2) == 1 && at16(r, a + 4) == 1);
    CHECK(at16(r, a + 6) == 0 && at16(r, a + 8) == DNS_ANSWER_TTL_S);
    CHECK(at16(r, a + 10) == 4);
    CHECK(memcmp(r.data() + a + 12, IP, 4) == 0);
}

void runChecks() {
    // Phones' internet checks and the car's own names: answered with the board's address
    for (const char* name : {"connectivitycheck.gstatic.com", "connectivitycheck.android.com", "clients3.google.com",
                             "captive.apple.com", "CAPTIVE.Apple.COM", "www.appleiphonecell.com", "www.msftconnecttest.com",
                             "www.msftncsi.com", "pixeldrift",
                             "PixelDrift", "pixeldrift-1aa0", "PIXELDRIFT-1AA0"}) {
        const auto q = query(name, 1);
        const auto r = reply(q);
        if (r.empty()) printf("FAIL: no answer for %s\n", name), failures++;
        else checkAnswered(q, r, q.size());
    }

    // ANY gets the A record too; an EDNS record in the query is dropped from the reply
    {
        const auto q = query("captive.apple.com", 255);
        checkAnswered(q, reply(q), q.size());
        const auto qe = query("captive.apple.com", 1, 0xBEEF, 0x01, true);
        checkAnswered(qe, reply(qe), qe.size() - 11);
    }

    // Our name, other record types (AAAA, HTTPS): "no error", no answers
    for (uint16_t type : {uint16_t(28), uint16_t(65), uint16_t(16)}) {
        const auto q = query("connectivitycheck.gstatic.com", type);
        const auto r = reply(q);
        CHECK(r.size() == q.size());
        if (r.size() == q.size()) {
            CHECK(r[3] == 0x80);
            CHECK(at16(r, 6) == 0);
        }
    }

    // Everything else: silence, so a laptop's home DNS answers (the bug: github.com = 192.168.4.1)
    for (const char* name : {"github.com", "api.github.com", "collector.github.com", "github.githubassets.com",
                             "www.google.com", "google.com", "dns.msftncsi.com", "ipv6.msftconnecttest.com",
                             "detectportal.firefox.com", "wpad", "wpad.lan", "pixeldrift.lan", "xpixeldrift",
                             "captive.apple.com.lan", "apple.com", "1.4.168.192.in-addr.arpa", ""}) {
        if (!reply(query(name, 1)).empty()) printf("FAIL: answered %s\n", name), failures++;
        if (!reply(query(name, 28)).empty()) printf("FAIL: answered %s AAAA\n", name), failures++;
    }

    // Not queries, or broken ones: silence
    {
        auto q = query("captive.apple.com", 1);
        q[2] |= 0x80;   // a reply
        CHECK(reply(q).empty());
        q = query("captive.apple.com", 1);
        q[2] |= 0x28;   // opcode 5 (update)
        CHECK(reply(q).empty());
        q = query("captive.apple.com", 1);
        q[5] = 2;       // two questions
        CHECK(reply(q).empty());
        q = query("captive.apple.com", 1);
        q.resize(q.size() - 2);   // cut off the class
        CHECK(reply(q).empty());
        q = query("captive.apple.com", 1);
        q[12] = 0xC0;   // a compression pointer in the question
        CHECK(reply(q).empty());
        q = query("captive.apple.com", 1);
        q[12] = 60;     // a label running past the end
        CHECK(reply(q).empty());
        const uint8_t tiny[5] = {1, 2, 3, 4, 5};
        uint8_t buf[DNS_REPLY_MAX];
        CHECK(dnsBuildReply(tiny, sizeof tiny, buf, sizeof buf, IP, SSID) == 0);
        q = query("pixeldrift", 1);
        q[12 + 1 + 4] = '.';   // "pixe.drift" as one label
        CHECK(reply(q).empty());
        // A reply buffer too small: nothing, rather than a cut reply
        q = query("captive.apple.com", 1);
        CHECK(dnsBuildReply(q.data(), q.size(), buf, q.size() + 15, IP, SSID) == 0);
    }

    // The longest legal name (253 characters) and one label too long: no crash, no answer
    {
        std::string longName;
        for (int i = 0; i < 4; i++) longName += std::string(i < 3 ? 63 : 61, 'a') + (i < 3 ? "." : "");
        CHECK(reply(query(longName, 1)).empty());
        CHECK(reply(query(std::string(64, 'a'), 1)).empty());
    }

    // No Wi-Fi name given: only the fixed names
    {
        const auto q = query("pixeldrift-1aa0", 1);
        uint8_t buf[DNS_REPLY_MAX];
        CHECK(dnsBuildReply(q.data(), q.size(), buf, sizeof buf, IP, nullptr) == 0);
        CHECK(dnsBuildReply(q.data(), q.size(), buf, sizeof buf, IP, "") == 0);
        const auto p = query("pixeldrift", 1);
        CHECK(dnsBuildReply(p.data(), p.size(), buf, sizeof buf, IP, nullptr) == p.size() + 16);
    }

    // Random bytes: never more than the buffer, never a crash
    srand(1);
    for (int n = 0; n < 200000; n++) {
        uint8_t junk[64];
        const size_t len = size_t(rand()) % sizeof junk;
        for (size_t i = 0; i < len; i++) junk[i] = uint8_t(rand());
        if (len > 5) junk[4] = 0, junk[5] = 1, junk[2] &= 0x01;
        uint8_t buf[DNS_REPLY_MAX];
        CHECK(dnsBuildReply(junk, len, buf, sizeof buf, IP, SSID) <= sizeof buf);
    }
}

int serve(int port) {
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(uint16_t(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) return perror("bind"), 1;
    printf("answering on 127.0.0.1:%d\n", port);
    fflush(stdout);
    for (;;) {
        uint8_t q[1500], r[DNS_REPLY_MAX];
        sockaddr_in from = {};
        socklen_t fromLen = sizeof from;
        const ssize_t n = recvfrom(s, q, sizeof q, 0, reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (n <= 0) continue;
        const size_t len = dnsBuildReply(q, size_t(n), r, sizeof r, IP, SSID);
        if (len > 0) sendto(s, r, len, 0, reinterpret_cast<sockaddr*>(&from), fromLen);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 3 && strcmp(argv[1], "serve") == 0) return serve(atoi(argv[2]));
    runChecks();
    if (failures == 0) printf("all passed\n");
    return failures == 0 ? 0 : 1;
}
