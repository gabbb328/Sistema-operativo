#ifndef NET_H
#define NET_H
#include <stdint.h>
/* Stack di rete alfa 0.3 sopra e1000: ARP/IP/ICMP/UDP-DNS/TCP/HTTP */
int net_dns(const char* host,uint8_t ip_out[4]);
int net_ping(const uint8_t ip[4]);
int net_http_get(const char* host,const char* path,char* buf,int max);
#endif
