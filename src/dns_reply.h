// The car's DNS answers, for the access point's DHCP clients (phones and laptops).
//
// The DHCP reply names the board as the DNS server (see AP_IP in web.cpp), because a phone then
// treats the car's Wi-Fi as a real connection and its internet check can open the welcome page.
// But a laptop joined to its home Wi-Fi and to the car on a second Wi-Fi card asks every DNS
// server it knows at once and takes the first answer. Up to 1.11.0 the car answered every name
// with its own address, so its fast answer won: Windows cached github.com and the rest as
// 192.168.4.1, and pages stopped loading while the laptop was on both networks.
//
// So the car now answers only:
//   - its own names: "pixeldrift" and its Wi-Fi name (e.g. "pixeldrift-1aa0"), and
//   - the internet-check hosts of Android, Apple and Windows, so a phone (or a laptop on the
//     car's Wi-Fi alone) still sees a sign-in network and offers the welcome page,
// with the board's address. Every other name gets no reply at all. A laptop takes the first
// answer it gets, and Windows counts "no such name" as an answer too, so even that could beat the
// home DNS; silence can't, so the home network's DNS answers. A phone on the car's Wi-Fi only
// has no internet anyway: a web address just times out instead of opening the welcome page.
// The check hosts are answered with a short TTL, as Windows checks its home network with the
// same host (www.msftconnecttest.com) and shouldn't keep the car's answer for long.
//
// This file has no Arduino code, so it can be tested on a PC (tools/dns_reply_test.cpp).

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace pixeldrift {

constexpr uint16_t DNS_PORT_NUMBER  = 53;
constexpr size_t   DNS_REPLY_MAX    = 512;   // a plain UDP DNS message; ours are far smaller
constexpr uint32_t DNS_ANSWER_TTL_S = 10;    // short, so a phone or laptop forgets it soon after leaving

// True if the car answers this name (case doesn't matter, no trailing dot). ownName is the
// car's Wi-Fi name, or nullptr.
bool dnsNameIsOurs(const char* name, const char* ownName);

// Builds the reply to one DNS query (query, len) into reply (cap bytes, DNS_REPLY_MAX is enough).
// ip is the board's address (4 bytes, most significant first). Returns the reply's length, or 0
// when the car stays silent: a name that isn't ours (see above), or a packet that isn't a query.
size_t dnsBuildReply(const uint8_t* query, size_t len, uint8_t* reply, size_t cap, const uint8_t ip[4],
                     const char* ownName);

}  // namespace pixeldrift
