/* localport.c (2026-12-25): a connected TCP socket's own port, for patches/0046. For IPv4 (127.0.0.1) and IPv6 (::1),
 * 20 times: a nonblocking client connects to a listener on the same address, the listener accepts, and the port the
 * listener sees for the client must equal the client's getsockname() port and the local port of the client's row in
 * GetExtendedTcpTable (found by this process, the listener's address and port, ESTABLISHED). Steam finds its
 * steamwebhelper connection in that table this way. With a network content filter on macOS (LuLu, Microsoft Defender,
 * WineHQ bug 60704) wineserver without 0046 cached port 0 and both checks fail. Without a filter every check passes
 * with or without 0046, so on such a Mac this is a regression test only.
 * Prints a FAIL line per failed check and "N of 80 checks failed", exits 1 on any. */

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;

static void check(int ok, const char *family, int round, const char *what, unsigned want, int got)
{
    checks++;
    if (ok) return;
    failures++;
    printf("FAIL: %s round %d %s: listener saw port %u, got %d\n", family, round, what, want, got);
}

/* The local port of this process's ESTABLISHED row whose remote end is the listener, or -1. */
static int table_port(int family, const struct sockaddr_storage *listener)
{
    DWORD size = 0;
    int port = -1;
    void *table;

    if (GetExtendedTcpTable(NULL, &size, FALSE, family, TCP_TABLE_OWNER_PID_ALL, 0) != ERROR_INSUFFICIENT_BUFFER)
        return -1;
    size += 4096;
    if (!(table = malloc(size))) return -1;
    if (GetExtendedTcpTable(table, &size, FALSE, family, TCP_TABLE_OWNER_PID_ALL, 0) == NO_ERROR)
    {
        if (family == AF_INET)
        {
            const MIB_TCPTABLE_OWNER_PID *t = table;
            const struct sockaddr_in *l = (const struct sockaddr_in *)listener;
            for (DWORD i = 0; i < t->dwNumEntries && port == -1; i++)
            {
                const MIB_TCPROW_OWNER_PID *r = &t->table[i];
                if (r->dwOwningPid == GetCurrentProcessId() && r->dwState == MIB_TCP_STATE_ESTAB &&
                    r->dwRemoteAddr == l->sin_addr.s_addr && (u_short)r->dwRemotePort == l->sin_port)
                    port = ntohs((u_short)r->dwLocalPort);
            }
        }
        else
        {
            const MIB_TCP6TABLE_OWNER_PID *t = table;
            const struct sockaddr_in6 *l = (const struct sockaddr_in6 *)listener;
            for (DWORD i = 0; i < t->dwNumEntries && port == -1; i++)
            {
                const MIB_TCP6ROW_OWNER_PID *r = &t->table[i];
                if (r->dwOwningPid == GetCurrentProcessId() && r->dwState == MIB_TCP_STATE_ESTAB &&
                    !memcmp(r->ucRemoteAddr, &l->sin6_addr, 16) && (u_short)r->dwRemotePort == l->sin6_port)
                    port = ntohs((u_short)r->dwLocalPort);
            }
        }
    }
    free(table);
    return port;
}

static unsigned port_of(const struct sockaddr_storage *a)
{
    return ntohs(a->ss_family == AF_INET ? ((const struct sockaddr_in *)a)->sin_port
                                         : ((const struct sockaddr_in6 *)a)->sin6_port);
}

static int run(int family, const char *name)
{
    struct sockaddr_storage listener = {0}, peer, own;
    int size = family == AF_INET ? sizeof(struct sockaddr_in) : sizeof(struct sockaddr_in6);
    SOCKET server = socket(family, SOCK_STREAM, 0);

    listener.ss_family = family;
    if (family == AF_INET) ((struct sockaddr_in *)&listener)->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    else ((struct sockaddr_in6 *)&listener)->sin6_addr = in6addr_loopback;
    if (server == INVALID_SOCKET || bind(server, (struct sockaddr *)&listener, size) || listen(server, 4) ||
        getsockname(server, (struct sockaddr *)&listener, &size))
    {
        printf("%s: no listener (%d)\n", name, WSAGetLastError());
        return 1;
    }
    for (int i = 0; i < 20; i++)
    {
        SOCKET client = socket(family, SOCK_STREAM, 0), accepted;
        u_long nonblocking = 1;
        int len = sizeof(peer);

        if (client == INVALID_SOCKET || ioctlsocket(client, FIONBIO, &nonblocking) ||
            (connect(client, (struct sockaddr *)&listener, size) && WSAGetLastError() != WSAEWOULDBLOCK))
        {
            printf("%s round %d: connect failed (%d)\n", name, i, WSAGetLastError());
            return 1;
        }
        if ((accepted = accept(server, (struct sockaddr *)&peer, &len)) == INVALID_SOCKET || !port_of(&peer))
        {
            printf("%s round %d: accept failed (%d)\n", name, i, WSAGetLastError());
            return 1;
        }
        len = sizeof(own);
        own.ss_family = 0;
        check(!getsockname(client, (struct sockaddr *)&own, &len) && own.ss_family == family &&
              port_of(&own) == port_of(&peer), name, i, "getsockname", port_of(&peer),
              own.ss_family == family ? (int)port_of(&own) : -1);
        int t = table_port(family, &listener);
        check(t == (int)port_of(&peer), name, i, "TCP table", port_of(&peer), t);
        closesocket(accepted);
        closesocket(client);
    }
    closesocket(server);
    return 0;
}

int main(void)
{
    WSADATA data;
    int bad = 0;

    if (WSAStartup(MAKEWORD(2, 2), &data)) return 2;
    bad |= run(AF_INET, "IPv4");
    bad |= run(AF_INET6, "IPv6");
    printf("%d of %d checks failed\n", failures, checks);
    WSACleanup();
    return bad || failures || checks != 80 ? 1 : 0;
}
