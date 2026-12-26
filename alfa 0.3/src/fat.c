#include "fat.h"
#include "drivers.h"
#include "serial.h"
static uint8_t sec[512];
static uint32_t part_lba=0,fat_lba=0,root_lba=0,data_lba=0;
static int spc=1,fat32=0,root_entries=0,ready=0;
static uint16_t rd16(const uint8_t*p){return p[0]|p[1]<<8;}
static uint32_t rd32(const uint8_t*p){return p[0]|p[1]<<8|p[2]<<16|(uint32_t)p[3]<<24;}
static int read_sec(uint32_t lba){return disk_read_sector(lba,sec);}
int fat_init(void){
    if(!disk_ready())return 0;
    if(!read_sec(0))return 0;
    part_lba=0;
    if(sec[510]==0x55&&sec[511]==0xAA&&sec[446+4]!=0){
        uint8_t type=sec[446+4];
        if(type==0x0B||type==0x0C||type==0x06||type==0x0E||type==0x04){
            part_lba=rd32(sec+446+8);
            if(!read_sec(part_lba))return 0;
        }
    }
    int bps=rd16(sec+11);
    if(bps!=512)return 0;
    spc=sec[13];int reserved=rd16(sec+14);int nfats=sec[16];
    root_entries=rd16(sec+17);
    uint32_t fat_secs=rd16(sec+22);
    if(!fat_secs){fat_secs=rd32(sec+36);fat32=1;}
    fat_lba=part_lba+reserved;
    root_lba=fat_lba+nfats*fat_secs;
    data_lba=root_lba+(root_entries*32+511)/512;
    ready=1;
    serial_write("[fat] FAT");serial_write_dec(fat32?32:16);
    serial_write(" montato, partizione LBA ");serial_write_dec(part_lba);
    serial_write("\n");
    return 1;
}
static void fmt_name(const uint8_t*e,char*out){
    int o=0;
    for(int i=0;i<8;i++)if(e[i]!=' ')out[o++]=e[i];
    if(e[8]!=' '){out[o++]='.';for(int i=8;i<11;i++)if(e[i]!=' ')out[o++]=e[i];}
    out[o]=0;
}
static int root_sector_count(void){
    return fat32?spc:(root_entries*32+511)/512;
}
int fat_list(char names[][16],int max){
    if(!ready&&!fat_init())return 0;
    int n=0;
    for(int s=0;s<root_sector_count()&&n<max;s++){
        if(!read_sec(root_lba+s))break;
        for(int i=0;i<16&&n<max;i++){
            uint8_t*e=sec+i*32;
            if(e[0]==0)return n;
            if(e[0]==0xE5||e[11]==0x0F||(e[11]&0x08))continue;
            fmt_name(e,names[n++]);
        }
    }
    return n;
}
static uint32_t fat_next(uint32_t cluster){
    uint32_t off=fat32?cluster*4:cluster*2;
    if(!read_sec(fat_lba+off/512))return 0xFFFFFFFF;
    return fat32?(rd32(sec+off%512)&0x0FFFFFFF):rd16(sec+off%512);
}
static int find_entry(const char*name,uint8_t*entry_out,int*sec_out,int*idx_out){
    char names[1][16];
    for(int s=0;s<root_sector_count();s++){
        if(!read_sec(root_lba+s))return 0;
        for(int i=0;i<16;i++){
            uint8_t*e=sec+i*32;
            if(e[0]==0)return 0;
            if(e[0]==0xE5||e[11]==0x0F)continue;
            fmt_name(e,names[0]);
            int eq=1;
            for(int k=0;;k++){
                char a=names[0][k],b=name[k];
                if(a>='a'&&a<='z')a-=32;
                if(b>='a'&&b<='z')b-=32;
                if(a!=b){eq=0;break;}
                if(!a)break;
            }
            if(eq){
                for(int k=0;k<32;k++)entry_out[k]=e[k];
                *sec_out=s;*idx_out=i;return 1;
            }
        }
    }
    return 0;
}
int fat_read(const char*name,uint8_t*buf,int max){
    if(!ready&&!fat_init())return -1;
    uint8_t e[32];int s,idx;
    if(!find_entry(name,e,&s,&idx))return -1;
    uint32_t cluster=rd16(e+26)|((uint32_t)rd16(e+20)<<16);
    uint32_t size=rd32(e+28);
    int total=0;
    while(cluster>=2&&cluster<(fat32?0x0FFFFFF8:0xFFF8)&&total<max&&(uint32_t)total<size){
        uint32_t lba=data_lba+(cluster-2)*spc;
        for(int i=0;i<spc&&total<max&&(uint32_t)total<size;i++){
            if(!read_sec(lba+i))return total;
            for(int k=0;k<512&&total<max&&(uint32_t)total<size;k++)
                buf[total++]=sec[k];
        }
        cluster=fat_next(cluster);
    }
    return total;
}
static void fat_set(uint32_t cluster,uint32_t value){
    uint32_t off=fat32?cluster*4:cluster*2;
    if(!read_sec(fat_lba+off/512))return;
    if(fat32){
        uint32_t v=rd32(sec+off%512);
        v=(v&0xF0000000)|(value&0x0FFFFFFF);
        sec[off%512]=v;sec[off%512+1]=v>>8;sec[off%512+2]=v>>16;sec[off%512+3]=v>>24;
    }else{
        sec[off%512]=value;sec[off%512+1]=value>>8;
    }
    disk_write_sector(fat_lba+off/512,sec);
}
static uint32_t fat_alloc(void){
    for(uint32_t c=2;c<100000;c++)
        if(fat_next(c)==0){fat_set(c,fat32?0x0FFFFFFF:0xFFFF);return c;}
    return 0;
}
int fat_write(const char*name,const uint8_t*buf,int len){
    if(!ready&&!fat_init())return 0;
    /* nome 8.3 maiuscolo */
    char raw[11];for(int i=0;i<11;i++)raw[i]=' ';
    int o=0;
    for(int i=0;name[i]&&name[i]!='.'&&o<8;i++){
        char c=name[i];if(c>='a'&&c<='z')c-=32;raw[o++]=c;
    }
    const char*dot=name;while(*dot&&*dot!='.')dot++;
    if(*dot=='.'){o=8;for(int i=1;dot[i]&&o<11;i++){
        char c=dot[i];if(c>='a'&&c<='z')c-=32;raw[o++]=c;}}
    uint32_t cluster=fat_alloc();
    if(!cluster)return 0;
    uint32_t cur=cluster;int done=0;
    while(done<len){
        uint32_t lba=data_lba+(cur-2)*spc;
        for(int i=0;i<spc&&done<len;i++){
            for(int k=0;k<512;k++)sec[k]=done<len?buf[done++]:0;
            disk_write_sector(lba+i,sec);
        }
        if(done<len){
            uint32_t next=fat_alloc();if(!next)break;
            fat_set(cur,next);cur=next;
        }
    }
    /* voce root: riusa esistente o prima libera */
    uint8_t e[32];int es,eidx;
    int exists=find_entry(name,e,&es,&eidx);
    for(int s=0;s<root_sector_count();s++){
        if(!read_sec(root_lba+s))return 0;
        for(int i=0;i<16;i++){
            uint8_t*en=sec+i*32;
            if(exists&&!(s==es&&i==eidx))continue;
            if(!exists&&en[0]!=0&&en[0]!=0xE5)continue;
            for(int k=0;k<32;k++)en[k]=0;
            for(int k=0;k<11;k++)en[k]=raw[k];
            en[11]=0x20;
            en[20]=cluster>>16;en[21]=cluster>>24;
            en[26]=cluster;en[27]=cluster>>8;
            en[28]=len;en[29]=len>>8;en[30]=len>>16;en[31]=len>>24;
            disk_write_sector(root_lba+s,sec);
            serial_write("[fat] scritto ");serial_write(name);serial_write("\n");
            return 1;
        }
    }
    return 0;
}
