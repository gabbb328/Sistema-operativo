#ifndef DRIVERS_H
#define DRIVERS_H
#include <stdint.h>
void init_pci_drivers(void);      /* rete e1000 + DHCP, disco AHCI */
int net_ready(void);
void net_ip_string(char* out);    /* "10.0.2.15" oppure "0.0.0.0" */
void net_mac_string(char* out);
int disk_ready(void);
uint32_t disk_sectors_lo(void);
#endif
