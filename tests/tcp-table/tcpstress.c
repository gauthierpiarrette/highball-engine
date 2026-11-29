/* TCP sockets that keep changing state while the connection table is read with a state filter (patch 0067).
 * x86_64-w64-mingw32-clang -O2 -o tcpstress.exe tcpstress.c -lws2_32 -liphlpapi
 * tcpstress.exe [seconds] */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <stdlib.h>
static volatile LONG stop, made, tables, failures;
static DWORD WINAPI churn(void *p) {
  SOCKET l = *(SOCKET *)p; struct sockaddr_in a; int n = sizeof a; getsockname(l, (struct sockaddr *)&a, &n);
  while (!stop) { SOCKET c[32];
    for (int i = 0; i < 32; i++) { c[i] = socket(AF_INET, SOCK_STREAM, 0); u_long nb = 1; ioctlsocket(c[i], FIONBIO, &nb); connect(c[i], (struct sockaddr *)&a, sizeof a); }
    for (int i = 0; i < 32; i++) { SOCKET s = accept(l, 0, 0); if (s != INVALID_SOCKET) closesocket(s); }
    for (int i = 0; i < 32; i++) closesocket(c[i]);
    InterlockedAdd(&made, 32); }
  return 0;
}
static DWORD WINAPI query(void *p) {
  static __thread char buf[1 << 20];
  while (!stop) { DWORD size = sizeof buf; DWORD r = GetExtendedTcpTable(buf, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_CONNECTIONS, 0);
    if (r != NO_ERROR && r != ERROR_INSUFFICIENT_BUFFER) InterlockedIncrement(&failures); InterlockedIncrement(&tables); }
  return 0;
}
int main(int argc, char **argv) {
  int seconds = argc > 1 ? atoi(argv[1]) : 30; WSADATA d; WSAStartup(MAKEWORD(2, 2), &d);
  SOCKET l[4]; HANDLE t[8];
  for (int i = 0; i < 4; i++) { l[i] = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in a = {0}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(l[i], (struct sockaddr *)&a, sizeof a); listen(l[i], 64); u_long nb = 1; ioctlsocket(l[i], FIONBIO, &nb); t[i] = CreateThread(0, 0, churn, &l[i], 0, 0); }
  for (int i = 4; i < 8; i++) t[i] = CreateThread(0, 0, query, 0, 0, 0);
  for (int s = 0; s < seconds; s++) { Sleep(1000); if (s % 5 == 4) { printf("%ds: %ld connections, %ld tables, %ld failures\n", s + 1, made, tables, failures); fflush(stdout); } }
  stop = 1; WaitForMultipleObjects(8, t, TRUE, 5000);
  printf("done: %ld connections, %ld tables, %ld failures\n", made, tables, failures); return failures != 0;
}
