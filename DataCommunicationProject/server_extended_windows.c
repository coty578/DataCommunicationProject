/* server_extended_windows_loop.c
   Persistent server: receives from Client1, injects errors, forwards to Client2
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

void random_char_substitution(char *s) {
    int len = strlen(s);
    if (len == 0) return;
    int pos = rand() % len;
    const char *hex = "0123456789ABCDEF";
    s[pos] = hex[rand() % 16];
}

void random_bit_flip_hex_char(char *s) {
    int len = strlen(s);
    if (len == 0) return;
    int pos = rand() % len;
    char c = toupper(s[pos]);
    if (!isxdigit(c)) return;
    int val = (c <= '9') ? c - '0' : 10 + c - 'A';
    val ^= 1 << (rand() % 4);
    val &= 0xF;
    const char *hex = "0123456789ABCDEF";
    s[pos] = hex[val];
}

void random_hex_nibble_deletion(char *s) {
    int len = strlen(s);
    if (len <= 1) return;
    int pos = rand() % len;
    memmove(s + pos, s + pos + 1, len - pos);
    s[len-1] = 0;
}

int main() {
    WSADATA wsa;
    WSAStartup(MAKEWORD(2,2), &wsa);
    srand((unsigned)time(NULL));

    SOCKET listen_sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in serv;
    serv.sin_family = AF_INET;
    serv.sin_port   = htons(8080);
    serv.sin_addr.s_addr = INADDR_ANY;

    bind(listen_sock, (struct sockaddr*)&serv, sizeof(serv));
    listen(listen_sock, 5);

    printf("Server (WinSock): listening on port 8080...\n");

    while(1) {
        SOCKET client1 = accept(listen_sock, NULL, NULL);
        if (client1 == INVALID_SOCKET) continue;

        char buf[8192];
        int n = recv(client1, buf, sizeof(buf)-1, 0);
        if(n <= 0) { closesocket(client1); continue; }
        buf[n] = 0;

        printf("\nReceived packet from Client1:\n%s\n", buf);

        char data_hex[4096], method[128], control[4096];
        sscanf(buf, "%[^|]|%[^|]|%[^\n]", data_hex, method, control);

        int choice = rand() % 3;
        if(choice == 0) random_char_substitution(data_hex);
        else if(choice == 1) random_bit_flip_hex_char(data_hex);
        else random_hex_nibble_deletion(data_hex);

        char newpacket[8192];
        sprintf(newpacket, "%s|%s|%s", data_hex, method, control);
        printf("Forwarding to Client2: %s\n", newpacket);

        // Connect to Client2
        SOCKET forward_sock = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in c2;
        c2.sin_family = AF_INET;
        c2.sin_port = htons(8081);
        c2.sin_addr.s_addr = inet_addr("127.0.0.1");

        if (connect(forward_sock, (struct sockaddr*)&c2, sizeof(c2)) != SOCKET_ERROR) {
            send(forward_sock, newpacket, strlen(newpacket), 0);
            closesocket(forward_sock);
        } else {
            printf("Failed to connect to Client2.\n");
        }

        closesocket(client1);
    }

    closesocket(listen_sock);
    WSACleanup();
    return 0;
}

