#ifndef DRIVERS_H
#define DRIVERS_H
#include <stdint.h>
void init_pci_drivers(void);      /* rete e1000 + DHCP, disco AHCI */
int net_ready(void);
void net_ip_string(char* out);    /* "10.0.2.15" oppure "0.0.0.0" */
void net_mac_string(char* out);
int disk_ready(void);
uint32_t disk_sectors_lo(void);
int disk_read_sector(uint32_t lba,uint8_t* buf);
int disk_write_sector(uint32_t lba,const uint8_t* buf);
int net_raw_send(const uint8_t* frame,int len);
int net_raw_recv(uint8_t* buf,int max);
void net_get_ip(uint8_t ip[4]);
void net_get_mac(uint8_t mac_out[6]);
#endif
