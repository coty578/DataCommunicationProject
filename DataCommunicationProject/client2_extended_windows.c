/* client2_extended_windows_persistent.c
   Persistent Client2: receives multiple packets and shows history
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

/* ------------------- Utility: hex to bytes ------------------- */
int hex_to_bytes(const char *hex, unsigned char *out) {
    int len = strlen(hex);
    if (len % 2) return -1;

    int num = len / 2;
    for (int i = 0; i < num; i++) {
        char a = toupper(hex[2*i]);
        char b = toupper(hex[2*i+1]);

        int va = (a <= '9') ? a - '0' : a - 'A' + 10;
        int vb = (b <= '9') ? b - '0' : b - 'A' + 10;

        out[i] = (va << 4) | vb;
    }
    return num;
}

/* ---------------- Parity ---------------- */
int calc_parity_bits(unsigned char *data, int len) {
    int ones = 0;
    for (int i = 0; i < len; i++) {
        unsigned char c = data[i];
        while (c) {
            ones += c & 1;
            c >>= 1;
        }
    }
    return ones % 2;
}

/* ---------------- CRC16 ---------------- */
unsigned short crc16_ccitt(unsigned char *data, int len) {
    unsigned short crc = 0xFFFF;
    for (int i = 0; i < len; i++) {
        crc ^= (unsigned short)data[i] << 8;
        for (int j = 0; j < 8; j++)
            crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : (crc << 1);
    }
    return crc;
}

/* ---------------- Internet checksum ---------------- */
unsigned short internet_checksum(unsigned char *data, int len) {
    unsigned long sum = 0;
    for (int i = 0; i < len; i++)
        sum += data[i];

    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);

    return ~sum;
}

/* ---------------- Hamming (7,4) decode ---------------- */
unsigned char decode_hamming_byte(unsigned char code, int *corrected) {
    int p1 = (code >> 6) & 1;
    int p2 = (code >> 5) & 1;
    int d3 = (code >> 4) & 1;
    int p3 = (code >> 3) & 1;
    int d2 = (code >> 2) & 1;
    int d1 = (code >> 1) & 1;
    int d0 = (code >> 0) & 1;

    int s1 = p1 ^ d3 ^ d2 ^ d0;
    int s2 = p2 ^ d3 ^ d1 ^ d0;
    int s3 = p3 ^ d2 ^ d1 ^ d0;
    int syndrome = (s3 << 2) | (s2 << 1) | s1;

    int bits[8];
    bits[1] = p1; bits[2] = p2; bits[3] = d3;
    bits[4] = p3; bits[5] = d2; bits[6] = d1; bits[7] = d0;

    if (syndrome != 0) {
        *corrected = 1;
        bits[syndrome] ^= 1;
    } else *corrected = 0;

    return (bits[3] << 3) | (bits[5] << 2) | (bits[6] << 1) | bits[7];
}

int hamming_decode_buffer(unsigned char *enc, int len, unsigned char *out) {
    if (len % 2) return -1;
    int out_len = 0;
    for (int i = 0; i < len; i += 2) {
        int c1 = 0, c2 = 0;
        unsigned char hi = decode_hamming_byte(enc[i], &c1);
        unsigned char lo = decode_hamming_byte(enc[i+1], &c2);
        out[out_len++] = (hi << 4) | lo;
    }
    return out_len;
}

/* ---------------- Main ---------------- */
int main() {
    WSADATA wsa;
    WSAStartup(MAKEWORD(2,2), &wsa);

    SOCKET sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in serv;
    serv.sin_family = AF_INET;
    serv.sin_port = htons(8081);
    serv.sin_addr.s_addr = INADDR_ANY;

    bind(sock, (struct sockaddr*)&serv, sizeof(serv));
    listen(sock, 5);

    printf("Client2 (persistent) waiting on port 8081...\n");

    while (1) {
        SOCKET client = accept(sock, NULL, NULL);
        if (client == INVALID_SOCKET) continue;

        char packet[8192];
        int n = recv(client, packet, sizeof(packet)-1, 0);
        if (n <= 0) {
            closesocket(client);
            continue;
        }
        packet[n] = 0;

        printf("\n--- Packet Received ---\n%s\n", packet);

        char data_hex[4096], method[64], control[4096];
        sscanf(packet, "%[^|]|%[^|]|%s", data_hex, method, control);

        printf("Method = %s\n", method);

        if (_stricmp(method, "HAMMING") == 0) {
            unsigned char enc[4096], out[2048];
            int enc_len = hex_to_bytes(data_hex, enc);
            int out_len = hamming_decode_buffer(enc, enc_len, out);
            printf("Decoded data: ");
            for (int i=0;i<out_len;i++) putchar(out[i]);
            printf("\nStatus: Hamming decoding done\n");
        } else {
            unsigned char raw[4096];
            int rawlen = hex_to_bytes(data_hex, raw);
            printf("Received Data: ");
            for(int i=0;i<rawlen;i++) putchar(raw[i]);
            printf("\n");

            if (_stricmp(method,"PARITY")==0) {
                int recv_p = atoi(control);
                int myp = calc_parity_bits(raw, rawlen);
                printf("Status: %s\n", recv_p==myp?"DATA CORRECT":"DATA CORRUPTED");
            } else if (_stricmp(method,"CRC16")==0) {
                unsigned short recv_crc = strtol(control,NULL,16);
                unsigned short my_crc = crc16_ccitt(raw,rawlen);
                printf("Status: %s\n", recv_crc==my_crc?"DATA CORRECT":"DATA CORRUPTED");
            } else if (_stricmp(method,"CHECKSUM")==0) {
                unsigned short recv_ck = strtol(control,NULL,16);
                unsigned short my_ck = internet_checksum(raw,rawlen);
                printf("Status: %s\n", recv_ck==my_ck?"DATA CORRECT":"DATA CORRUPTED");
            }
        }

        closesocket(client);
    }

    closesocket(sock);
    WSACleanup();
    return 0;
}
