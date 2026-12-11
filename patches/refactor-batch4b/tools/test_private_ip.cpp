// Standalone test harness for Batch 4b G2 (Unified isPrivateOrLocalIp).
// Links War3Bot's new include/netaddress.h + src/netaddress.cpp, asserts all
// user-selected semantic rules (>= 2 inputs per row), and prints a 4-column
// comparison table (Old Client / Old main / New Unified / War3Launcher) for PRIVATE-IP.md.
#include "netaddress.h"

#include <QHostAddress>
#include <QString>
#include <cstdio>

// Exact copy of legacy War3Bot/src/client.cpp Client::isPrivateOrLocalIp (06b133e)
static bool oldClientIsPrivateOrLocalIp(const QString &ipString)
{
    QHostAddress hostAddress(ipString);
    if (hostAddress.isNull()) {
        return false;
    }
    if (hostAddress.isLoopback()) {
        return true;
    }
    if (hostAddress.protocol() == QAbstractSocket::IPv4Protocol) {
        quint32 ip = hostAddress.toIPv4Address();
        if ((ip & 0xFF000000) == 0x0A000000) return true;
        if ((ip & 0xFFF00000) == 0xAC100000) return true;
        if ((ip & 0xFFFF0000) == 0xC0A80000) return true;
        if ((ip & 0xFFFF0000) == 0xA9FE0000) return true;
    } else if (hostAddress.protocol() == QAbstractSocket::IPv6Protocol) {
        QString addrStr = hostAddress.toString().toLower();
        if (addrStr.startsWith("fc") || addrStr.startsWith("fd") ||
            addrStr.startsWith("fe8") || addrStr.startsWith("fe9") ||
            addrStr.startsWith("fea") || addrStr.startsWith("feb")) {
            return true;
        }
    }
    return false;
}

// Exact copy of legacy War3Bot/src/main.cpp isPrivateOrLocalIpAddress (06b133e)
static bool oldMainIsPrivateOrLocalIp(const QString &ip)
{
    QHostAddress addr(ip);
    if (addr.isNull() || addr.isLoopback()) return true;
    if (addr.protocol() == QAbstractSocket::IPv4Protocol) {
        quint32 v = addr.toIPv4Address();
        if ((v & 0xFF000000) == 0x0A000000) return true;
        if ((v & 0xFFF00000) == 0xAC100000) return true;
        if ((v & 0xFFFF0000) == 0xC0A80000) return true;
        if ((v & 0xFFFF0000) == 0xA9FE0000) return true;
    }
    return false;
}

// Exact copy of War3Launcher/managers/NetworkManager.cpp NetworkManager::isPrivateOrLocalIp (f54fa5d)
static bool launcherIsPrivateOrLocalIp(const QString &ipString)
{
    QHostAddress hostAddress(ipString);
    if (hostAddress.isNull()) {
        return true;
    }
    if (hostAddress.isLoopback()) {
        return true;
    }
    if (hostAddress.protocol() == QAbstractSocket::IPv4Protocol) {
        quint32 ip = hostAddress.toIPv4Address();
        if ((ip & 0xFF000000) == 0x0A000000) return true;
        if ((ip & 0xFFF00000) == 0xAC100000) return true;
        if ((ip & 0xFFFF0000) == 0xC0A80000) return true;
        if ((ip & 0xFFFF0000) == 0xA9FE0000) return true;
    } else if (hostAddress.protocol() == QAbstractSocket::IPv6Protocol) {
        QString addrStr = hostAddress.toString().toLower();
        if (addrStr.startsWith("fc") || addrStr.startsWith("fd") ||
            addrStr.startsWith("fe8") || addrStr.startsWith("fe9") ||
            addrStr.startsWith("fea") || addrStr.startsWith("feb")) {
            return true;
        }
    }
    return false;
}

static const char *bstr(bool v) { return v ? "true" : "false"; }

struct TestCase {
    const char *category;
    const char *input;
    bool expected;
};

int main()
{
    const TestCase cases[] = {
        // 1. Empty / hostname / invalid
        {"Empty / Hostname / Invalid", "", false},
        {"Empty / Hostname / Invalid", "bot.example.com", false},
        {"Empty / Hostname / Invalid", "localhost", false},
        {"Empty / Hostname / Invalid", "not-an-ip", false},
        {"Empty / Hostname / Invalid", "999.1.2.3", false},
        // 2. Loopback
        {"Loopback", "127.0.0.1", true},
        {"Loopback", "127.255.255.254", true},
        {"Loopback", "::1", true},
        // 3. RFC1918 10/8
        {"RFC1918 10/8", "10.0.0.1", true},
        {"RFC1918 10/8", "10.255.255.254", true},
        // 4. RFC1918 172.16/12 + boundaries
        {"RFC1918 172.16/12", "172.16.0.1", true},
        {"RFC1918 172.16/12", "172.31.255.254", true},
        {"RFC1918 172.16/12 boundary", "172.15.255.255", false},
        {"RFC1918 172.16/12 boundary", "172.32.0.1", false},
        // 5. RFC1918 192.168/16
        {"RFC1918 192.168/16", "192.168.0.1", true},
        {"RFC1918 192.168/16", "192.168.255.254", true},
        // 6. Link-local IPv4 169.254/16
        {"IPv4 Link-local 169.254/16", "169.254.0.1", true},
        {"IPv4 Link-local 169.254/16", "169.254.255.254", true},
        // 7. CGNAT 100.64/10
        {"CGNAT 100.64/10", "100.64.0.1", false},
        {"CGNAT 100.64/10", "100.127.255.254", false},
        // 8. 0.0.0.0 & Public IPv4
        {"0.0.0.0 / Public IPv4", "0.0.0.0", false},
        {"0.0.0.0 / Public IPv4", "8.8.8.8", false},
        {"0.0.0.0 / Public IPv4", "1.1.1.1", false},
        // 9. IPv6 Link-local fe80::/10
        {"IPv6 Link-local fe80::/10", "fe80::1", true},
        {"IPv6 Link-local fe80::/10", "febf::1234", true},
        // 10. IPv6 ULA fc00::/7
        {"IPv6 ULA fc00::/7", "fc00::1", true},
        {"IPv6 ULA fc00::/7", "fd12:3456:789a::1", true},
        // 11. IPv4-mapped IPv6 ::ffff:a.b.c.d
        {"IPv4-mapped IPv6 (private)", "::ffff:192.168.1.1", true},
        {"IPv4-mapped IPv6 (loopback)", "::ffff:127.0.0.1", true},
        {"IPv4-mapped IPv6 (10/8)", "::ffff:10.0.0.1", true},
        {"IPv4-mapped IPv6 (public)", "::ffff:8.8.8.8", false},
        {"IPv4-mapped IPv6 (CGNAT)", "::ffff:100.64.0.1", false},
        // 12. Other Public IPv6
        {"Public IPv6", "2001:4860:4860::8888", false},
        {"Public IPv6", "2606:4700:4700::1111", false},
    };

    std::printf("# G2 `isPrivateOrLocalIp` Verification & 4-Way Comparison (`PRIVATE-IP.md`)\n\n");
    std::printf("Generated by compiling and running `tools/test_private_ip.cpp` against `War3Bot/include/netaddress.h` + `src/netaddress.cpp` (Qt 5.15.2 MSVC x86).\n\n");
    std::printf("| Category | Input | Old `Client` | Old `main.cpp` | **New (Unified)** | `War3Launcher` (ref only) | Assert |\n");
    std::printf("|---|---|---|---|---|---|---|\n");

    int total = 0;
    int pass = 0;
    for (const auto &tc : cases) {
        ++total;
        const QString s = QString::fromUtf8(tc.input);
        const bool oldC = oldClientIsPrivateOrLocalIp(s);
        const bool oldM = oldMainIsPrivateOrLocalIp(s);
        const bool newU = isPrivateOrLocalIp(s);
        const bool lnch = launcherIsPrivateOrLocalIp(s);
        const bool ok = (newU == tc.expected);
        if (ok) ++pass;
        std::printf("| %s | `%s` | %s | %s | **%s** | %s | %s |\n",
                    tc.category,
                    tc.input[0] ? tc.input : "(empty)",
                    bstr(oldC), bstr(oldM), bstr(newU), bstr(lnch),
                    ok ? "PASS" : "FAIL");
    }

    std::printf("\n**Summary**: %d / %d assertions passed.\n", pass, total);
    return (pass == total) ? 0 : 1;
}
