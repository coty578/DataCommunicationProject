/* client1_extended_windows_menu_loop.c
   Persistent Client1: multiple sends in one run
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

void bytes_to_hex(const unsigned char *bytes,int len,char *out_hex){
    const char *hex="0123456789ABCDEF";
    for(int i=0;i<len;i++){
        out_hex[2*i]=hex[(bytes[i]>>4)&0xF];
        out_hex[2*i+1]=hex[bytes[i]&0xF];
    }
    out_hex[2*len]=0;
}

/* ---------- Parity (even parity) ---------- */
int calc_parity_bits(const unsigned char *data,int len){
    int ones=0;
    for(int i=0;i<len;i++){
        unsigned char c=data[i];
        while(c){ ones+=c&1; c>>=1; }
    }
    return ones%2;
}

/* ---------- Hamming (7,4) ---------- */
unsigned char encode_hamming_7_4(unsigned char nibble){
    int d0=(nibble>>0)&1;
    int d1=(nibble>>1)&1;
    int d2=(nibble>>2)&1;
    int d3=(nibble>>3)&1;
    int p1=d3^d2^d0;
    int p2=d3^d1^d0;
    int p3=d2^d1^d0;
    unsigned char code=0;
    code |= (p1<<6)|(p2<<5)|(d3<<4)|(p3<<3)|(d2<<2)|(d1<<1)|d0;
    return code;
}

int hamming_encode_buffer(const unsigned char *data,int len,unsigned char *out){
    int k=0;
    for(int i=0;i<len;i++){
        unsigned char b=data[i];
        out[k++]=encode_hamming_7_4((b>>4)&0xF);
        out[k++]=encode_hamming_7_4(b&0xF);
    }
    return k;
}

unsigned short crc16_ccitt(const unsigned char *data,int len){
    unsigned short crc=0xFFFF;
    for(int i=0;i<len;i++){
        crc ^= (unsigned short)data[i]<<8;
        for(int j=0;j<8;j++)
            crc=(crc&0x8000)?(crc<<1)^0x1021:(crc<<1);
    }
    return crc;
}

unsigned short internet_checksum(const unsigned char *data,int len){
    unsigned long sum=0;
    for(int i=0;i<len;i++) sum+=data[i];
    while(sum>>16) sum=(sum&0xFFFF)+(sum>>16);
    return ~sum;
}

int main(){
    WSADATA wsa;
    WSAStartup(MAKEWORD(2,2),&wsa);

    while(1){
        char text[512];
        printf("\nEnter text to send (or 'exit' to quit): ");
        fgets(text,sizeof(text),stdin);
        text[strcspn(text,"\n")]=0;
        if(strcmp(text,"exit")==0) break;

        /* ---- MENU ---- */
        printf("\nSelect method:\n1. PARITY\n2. 2DPARITY\n3. CRC16\n4. HAMMING\n5. CHECKSUM\nChoose option: ");
        int choice;
        scanf("%d",&choice);
        getchar(); // consume newline

        const char *method;
        switch(choice){
            case 1: method="PARITY"; break;
            case 2: method="2DPARITY"; break;
            case 3: method="CRC16"; break;
            case 4: method="HAMMING"; break;
            case 5: method="CHECKSUM"; break;
            default: printf("Invalid choice.\n"); continue;
        }

        unsigned char raw[512];
        int rawlen=strlen(text);
        memcpy(raw,text,rawlen);

        char data_hex[4096], control[4096];

        if(_stricmp(method,"HAMMING")==0){
            unsigned char encoded[2048];
            int enclen=hamming_encode_buffer(raw,rawlen,encoded);
            bytes_to_hex(encoded,enclen,data_hex);
            sprintf(control,"HAMMING7");
        } else {
            bytes_to_hex(raw,rawlen,data_hex);
            if(_stricmp(method,"PARITY")==0)
                sprintf(control,"%d",calc_parity_bits(raw,rawlen));
            else if(_stricmp(method,"CRC16")==0)
                sprintf(control,"%04X",crc16_ccitt(raw,rawlen));
            else if(_stricmp(method,"CHECKSUM")==0)
                sprintf(control,"%04X",internet_checksum(raw,rawlen));
            else if(_stricmp(method,"2DPARITY")==0){
                unsigned char rows[512], col;
                col=0;
                for(int i=0;i<rawlen;i++){
                    int ones=0;
                    unsigned char b=raw[i];
                    for(int bit=0;bit<8;bit++) if(b&(1<<bit)) ones++;
                    rows[i]=ones%2;
                }
                unsigned char colbits=0;
                for(int bit=0;bit<8;bit++){
                    int cnt=0;
                    for(int i=0;i<rawlen;i++) if(raw[i]&(1<<bit)) cnt++;
                    if(cnt%2) colbits|=(1<<bit);
                }
                col=colbits;
                char rowhex[2048]="";
                for(int i=0;i<rawlen;i++){
                    char tmp[4]; sprintf(tmp,"%02X",rows[i]); strcat(rowhex,tmp);
                }
                sprintf(control,"%s|%02X",rowhex,col);
            }
        }

        char packet[4096];
        sprintf(packet,"%s|%s|%s",data_hex,method,control);

        SOCKET sock=socket(AF_INET,SOCK_STREAM,0);
        struct sockaddr_in server;
        server.sin_family=AF_INET;
        server.sin_port=htons(8080);
        server.sin_addr.s_addr=inet_addr("127.0.0.1");

        if(connect(sock,(struct sockaddr*)&server,sizeof(server))==SOCKET_ERROR){
            printf("Connection failed.\n");
            closesocket(sock);
            continue;
        }

        send(sock,packet,strlen(packet),0);
        printf("Sent packet:\n%s\n",packet);
        closesocket(sock);
    }

    WSACleanup();
    return 0;
}
