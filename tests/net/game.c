// SPDX-License-Identifier: GPL-3.0-or-later
// The stand-in game of game.py as a Windows program, to run under Wine:
//   x86_64-w64-mingw32-gcc game.c -o arena.exe -lws2_32
// Loads for two seconds, then plays; writes "<answered from> <count>" to the file given.
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char** argv) {
  WSADATA w;
  if (argc < 2 || WSAStartup(MAKEWORD(2, 2), &w)) return 1;
  Sleep(2000);
  SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
  DWORD wait = 20;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&wait, sizeof wait);
  struct sockaddr_in to = {0};
  to.sin_family = AF_INET; to.sin_port = htons(27015); to.sin_addr.s_addr = inet_addr("203.0.113.10");
  char pack[80] = "x", from[64] = "", last[64] = "silence";
  int n = 0;
  for (DWORD t = GetTickCount();;) {
    sendto(s, pack, sizeof pack, 0, (struct sockaddr*)&to, sizeof to);
    int got = recv(s, from, sizeof from - 1, 0);
    if (got > 0) { from[got] = 0; strcpy(last, from); ++n; }
    Sleep(15);
    if (GetTickCount() - t < 500) continue;
    FILE* f = fopen(argv[1], "w");
    if (f) { if (n) fprintf(f, "%s=%d\n", last, n); else fprintf(f, "silence\n"); fclose(f); }
    n = 0; t = GetTickCount();
  }
}
