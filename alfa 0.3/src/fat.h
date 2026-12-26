#ifndef FAT_H
#define FAT_H
#include <stdint.h>
/* Filesystem FAT16/32 su disco AHCI: lista, leggi, scrivi file root */
int fat_init(void);
int fat_list(char names[][16],int max);
int fat_read(const char* name,uint8_t* buf,int max);
int fat_write(const char* name,const uint8_t* buf,int len);
#endif
