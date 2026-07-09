/* nettest.c - tiny native-Win32 TCP throughput tester (a mini-iperf).
 * Winsock 1.1 + static CRT so it runs on Windows 98 through Windows 11.
 *   Server:  nettest -s [-p port]
 *   Client:  nettest -c HOST [-p port] [-t secs] [-r]
 *              default = UPLOAD  (client sends, measures TX)
 *              -r      = DOWNLOAD (client receives, measures RX)
 * Reports MB, seconds, MB/s and Mbit/s.
 */
#include <winsock.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma comment(lib, "wsock32.lib")

#define BUFSZ   65536
#define DEFPORT 5301

static char buf[BUFSZ];

static void die(const char *m) { printf("%s (WSA err %d)\n", m, WSAGetLastError()); exit(1); }
static double now_s(void) { return (double)GetTickCount() / 1000.0; }

static void tune(SOCKET s, int bufkb)
{
    int v = bufkb * 1024, one = 1;
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, (char *)&v, sizeof(v));
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, (char *)&v, sizeof(v));
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char *)&one, sizeof(one));
}

static void report(const char *tag, double total, double sec)
{
    if (sec <= 0.0) sec = 0.001;
    printf("%s: %.1f MB in %.2f s = %.1f MB/s = %.0f Mbit/s\n",
           tag, total / 1048576.0, sec, total / 1048576.0 / sec, total * 8.0 / 1000000.0 / sec);
}

int main(int argc, char **argv)
{
    WSADATA wsa;
    int isServer = 0, isRecv = 0, port = DEFPORT, secs = 10, bufkb = 64, i;
    char *host = NULL;

    for (i = 1; i < argc; i++) {
        if      (!strcmp(argv[i], "-s")) isServer = 1;
        else if (!strcmp(argv[i], "-r")) isRecv = 1;
        else if (!strcmp(argv[i], "-c") && i + 1 < argc) host = argv[++i];
        else if (!strcmp(argv[i], "-p") && i + 1 < argc) port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-t") && i + 1 < argc) secs = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-w") && i + 1 < argc) bufkb = atoi(argv[++i]);
        else {
            printf("usage:\n  nettest -s [-p port] [-w bufKB]\n"
                   "  nettest -c HOST [-p port] [-t secs] [-r] [-w bufKB]\n"
                   "    (default = upload/TX; -r = download/RX; -w default 64)\n");
            return 1;
        }
    }
    if (bufkb < 1) bufkb = 1;
    if (!isServer && !host) { printf("need -s (server) or -c HOST (client)\n"); return 1; }

    if (WSAStartup(MAKEWORD(1, 1), &wsa) != 0) die("WSAStartup failed");
    memset(buf, 0xA5, sizeof(buf));

    if (isServer) {
        SOCKET ls = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in sa;
        if (ls == INVALID_SOCKET) die("socket");
        tune(ls, bufkb);
        memset(&sa, 0, sizeof(sa));
        sa.sin_family = AF_INET;
        sa.sin_addr.s_addr = INADDR_ANY;
        sa.sin_port = htons((u_short)port);
        if (bind(ls, (struct sockaddr *)&sa, sizeof(sa)) != 0) die("bind");
        if (listen(ls, 1) != 0) die("listen");
        printf("nettest server on port %d - Ctrl+C to quit\n", port);
        for (;;) {
            struct sockaddr_in ca;
            int cl = sizeof(ca), n;
            char mode = 0;
            double t0, total = 0;
            SOCKET cs = accept(ls, (struct sockaddr *)&ca, &cl);
            if (cs == INVALID_SOCKET) continue;
            tune(cs, bufkb);
            if (recv(cs, &mode, 1, 0) != 1) { closesocket(cs); continue; }
            printf("client %s: %s\n", inet_ntoa(ca.sin_addr),
                   mode == 'R' ? "download (server sends)" : "upload (server receives)");
            t0 = now_s();
            if (mode == 'R') { while ((n = send(cs, buf, BUFSZ, 0)) > 0) total += n; }
            else             { while ((n = recv(cs, buf, BUFSZ, 0)) > 0) total += n; }
            report("  server", total, now_s() - t0);
            closesocket(cs);
        }
    } else {
        SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in sa;
        unsigned long ip;
        double t0, deadline, total = 0;
        char mode;
        int n;
        if (s == INVALID_SOCKET) die("socket");
        tune(s, bufkb);
        memset(&sa, 0, sizeof(sa));
        sa.sin_family = AF_INET;
        sa.sin_port = htons((u_short)port);
        ip = inet_addr(host);
        if (ip == INADDR_NONE) {
            struct hostent *he = gethostbyname(host);
            if (!he) die("gethostbyname");
            memcpy(&sa.sin_addr, he->h_addr, he->h_length);
        } else {
            sa.sin_addr.s_addr = ip;
        }
        if (connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0) die("connect");
        mode = (char)(isRecv ? 'R' : 'S');
        send(s, &mode, 1, 0);
        printf("nettest %s to %s:%d for %d s ...\n", isRecv ? "download" : "upload", host, port, secs);
        t0 = now_s();
        deadline = t0 + secs;
        if (isRecv) { while (now_s() < deadline) { n = recv(s, buf, BUFSZ, 0); if (n <= 0) break; total += n; } }
        else        { while (now_s() < deadline) { n = send(s, buf, BUFSZ, 0); if (n <= 0) break; total += n; } }
        report(isRecv ? "download (RX)" : "upload (TX)", total, now_s() - t0);
        closesocket(s);
    }
    WSACleanup();
    return 0;
}
