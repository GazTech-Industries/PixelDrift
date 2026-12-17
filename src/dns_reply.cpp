// The car's DNS answers. See dns_reply.h for which names it answers and why.

#include "dns_reply.h"

#include <string.h>
#include <strings.h>   // strcasecmp

namespace pixeldrift {

namespace {

// The internet checks (plain http). A phone fetches one of these over the car's Wi-Fi, gets the
// redirect to http://192.168.4.1/ (see captiveRedirect in web.cpp) and offers the welcome page as
// a sign-in page. Only hosts that nothing else on a laptop uses: not www.google.com (Android's
// https check), not Firefox's check, and not dns.msftncsi.com (Windows expects its own address
// for that one).
const char* const CHECK_HOSTS[] = {
    // Android (Samsung included) and ChromeOS
    "connectivitycheck.gstatic.com",
    "connectivitycheck.android.com",
    "clients3.google.com",
    // Apple (iPhone, iPad, Mac): captive.apple.com, and the older list it picks from
    "captive.apple.com",
    "www.appleiphonecell.com",
    "www.itools.info",
    "www.ibook.info",
    "www.airport.us",
    "www.thinkdifferent.us",
    // Windows (Garf's choice, 30 Nov 2026): a laptop on the car's Wi-Fi alone gets the sign-in
    // pop-up. Windows checks the home network with the same host, so a laptop on both may cache
    // it as 192.168.4.1 for DNS_ANSWER_TTL_S; if Windows then says the home network has no
    // internet, take these two out.
    "www.msftconnecttest.com",
    "www.msftncsi.com",
};

const char* const OWN_NAME = "pixeldrift";   // http://pixeldrift/ opens the car's page too

constexpr size_t   HEADER_LEN   = 12;
constexpr size_t   NAME_MAX     = 255;      // a name in wire form, as in RFC 1035
constexpr size_t   LABEL_MAX    = 63;
constexpr uint16_t TYPE_A       = 1;
constexpr uint16_t TYPE_ANY     = 255;
constexpr uint16_t CLASS_IN     = 1;
constexpr uint8_t  OPCODE_QUERY = 0;
constexpr uint8_t  RCODE_OK     = 0;
constexpr uint8_t  FLAG_QR      = 0x80;     // in byte 2: this is a reply
constexpr uint8_t  FLAG_AA      = 0x04;     // byte 2: authoritative
constexpr uint8_t  FLAG_RD      = 0x01;     // byte 2: recursion desired (copied from the query)
constexpr uint8_t  FLAG_RA      = 0x80;     // byte 3: recursion available

uint16_t get16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
void put16(uint8_t* p, uint16_t v) {
    p[0] = uint8_t(v >> 8);
    p[1] = uint8_t(v);
}
void put32(uint8_t* p, uint32_t v) {
    put16(p, uint16_t(v >> 16));
    put16(p + 2, uint16_t(v));
}

}  // namespace

bool dnsNameIsOurs(const char* name, const char* ownName) {
    if (strcasecmp(name, OWN_NAME) == 0) return true;
    if (ownName != nullptr && *ownName != '\0' && strcasecmp(name, ownName) == 0) return true;
    for (const char* host : CHECK_HOSTS) {
        if (strcasecmp(name, host) == 0) return true;
    }
    return false;
}

size_t dnsBuildReply(const uint8_t* query, size_t len, uint8_t* reply, size_t cap, const uint8_t ip[4],
                     const char* ownName) {
    if (len < HEADER_LEN) return 0;
    if (query[2] & FLAG_QR) return 0;                                   // a reply, not a query
    if (((query[2] >> 3) & 0x0F) != OPCODE_QUERY) return 0;             // a status or update message
    if (get16(query + 4) != 1) return 0;                                // one question, as everyone sends

    // The question's name, as labels (3www6google3com0). Queries don't use compression.
    char name[NAME_MAX + 1];
    size_t nameLen = 0;
    size_t pos = HEADER_LEN;
    for (;;) {
        if (pos >= len) return 0;
        const uint8_t label = query[pos++];
        if (label == 0) break;
        if (label > LABEL_MAX || pos + label > len || nameLen + label + 1 > NAME_MAX) return 0;
        if (nameLen > 0) name[nameLen++] = '.';
        for (uint8_t i = 0; i < label; i++) {
            const char c = char(query[pos + i]);
            if (c == '\0' || c == '.') return 0;   // can't be one of our names
            name[nameLen++] = c;
        }
        pos += label;
    }
    name[nameLen] = '\0';
    if (pos + 4 > len) return 0;
    const uint16_t qtype = get16(query + pos);
    const uint16_t qclass = get16(query + pos + 2);
    pos += 4;
    const size_t questionEnd = pos;

    if (!dnsNameIsOurs(name, ownName)) return 0;   // stay silent: see dns_reply.h

    // Ours: an A record for an A (or ANY) question; for anything else (AAAA, HTTPS...) an
    // empty "no error" reply, meaning the name exists but has no such record.
    const bool answer = qclass == CLASS_IN && (qtype == TYPE_A || qtype == TYPE_ANY);
    const size_t answerLen = answer ? 16 : 0;
    if (questionEnd + answerLen > cap) return 0;

    memcpy(reply, query, questionEnd);   // the ID and the question
    reply[2] = uint8_t(FLAG_QR | FLAG_AA | (query[2] & FLAG_RD));
    reply[3] = uint8_t(FLAG_RA | RCODE_OK);
    put16(reply + 4, 1);                  // one question
    put16(reply + 6, answer ? 1 : 0);     // answers
    put16(reply + 8, 0);                  // no authority records
    put16(reply + 10, 0);                 // no additional records (any EDNS record is dropped)
    if (answer) {
        uint8_t* a = reply + questionEnd;
        put16(a, 0xC000 | HEADER_LEN);    // the name: a pointer to the question's name
        put16(a + 2, TYPE_A);
        put16(a + 4, CLASS_IN);
        put32(a + 6, DNS_ANSWER_TTL_S);
        put16(a + 10, 4);
        memcpy(a + 12, ip, 4);
    }
    return questionEnd + answerLen;
}

}  // namespace pixeldrift
