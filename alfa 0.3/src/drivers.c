#include "drivers.h"
#include "io.h"
#include "serial.h"
/* Driver alfa 0.2: PCI, rete Intel e1000 con DHCP, disco AHCI in lettura. */
static uint32_t pci_read(uint8_t bus,uint8_t slot,uint8_t func,uint8_t off){
    uint32_t addr=0x80000000|(bus<<16)|(slot<<11)|(func<<8)|(off&0xFC);
    outb(0xCF8,0); /* dummy per ordine */
    asm volatile("outl %0,%1"::"a"(addr),"Nd"((uint16_t)0xCF8));
    uint32_t v; asm volatile("inl %1,%0":"=a"(v):"Nd"((uint16_t)0xCFC));
    return v;
}
static void pci_write(uint8_t bus,uint8_t slot,uint8_t func,uint8_t off,uint32_t v){
    uint32_t addr=0x80000000|(bus<<16)|(slot<<11)|(func<<8)|(off&0xFC);
    asm volatile("outl %0,%1"::"a"(addr),"Nd"((uint16_t)0xCF8));
    asm volatile("outl %0,%1"::"a"(v),"Nd"((uint16_t)0xCFC));
}
static int pci_find(uint8_t class_code,uint8_t subclass,uint16_t vendor,
                    uint8_t*bus,uint8_t*slot,uint8_t*func){
    for(int b=0;b<8;b++)for(int s=0;s<32;s++)for(int f=0;f<8;f++){
        uint32_t id=pci_read(b,s,f,0);
        if((id&0xFFFF)==0xFFFF)continue;
        uint32_t cls=pci_read(b,s,f,8);
        if(((cls>>24)&0xFF)==class_code&&((cls>>16)&0xFF)==subclass&&
           (!vendor||(id&0xFFFF)==vendor)){
            *bus=b;*slot=s;*func=f;return 1;
        }
    }
    return 0;
}
/* ---------- e1000 ---------- */
static volatile uint32_t* e1000=0;
static uint8_t mac[6]; static uint8_t ip_addr[4]={0,0,0,0};
static int net_ok=0;
#define E1000_CTRL 0x00
#define E1000_STATUS 0x08
#define E1000_RAL 0x5400
#define E1000_RAH 0x5404
#define E1000_RCTL 0x100
#define E1000_TCTL 0x400
#define E1000_RDBAL 0x2800
#define E1000_RDBAH 0x2804
#define E1000_RDLEN 0x2808
#define E1000_RDH 0x2810
#define E1000_RDT 0x2818
#define E1000_TDBAL 0x3800
#define E1000_TDBAH 0x3804
#define E1000_TDLEN 0x3808
#define E1000_TDH 0x3810
#define E1000_TDT 0x3818
#define E1000_IMC 0xD8
typedef struct { uint64_t addr; uint16_t len; uint16_t csum; uint8_t status; uint8_t errors; uint16_t special; } __attribute__((packed)) rx_desc_t;
typedef struct { uint64_t addr; uint16_t len; uint8_t cso; uint8_t cmd; uint8_t status; uint8_t css; uint16_t special; } __attribute__((packed)) tx_desc_t;
#define RX_N 16
#define TX_N 8
static rx_desc_t rx_ring[RX_N] __attribute__((aligned(16)));
static tx_desc_t tx_ring[TX_N] __attribute__((aligned(16)));
static uint8_t rx_buf[RX_N][2048] __attribute__((aligned(16)));
static uint8_t tx_buf[2048] __attribute__((aligned(16)));
static int rx_cur=0, tx_cur=0;
static uint16_t csum16(const uint8_t*p,int len){
    uint32_t sum=0;
    for(int i=0;i+1<len;i+=2)sum+=(p[i]<<8)|p[i+1];
    if(len&1)sum+=p[len-1]<<8;
    while(sum>>16)sum=(sum&0xFFFF)+(sum>>16);
    return (uint16_t)~sum;
}
static void e1000_send(const uint8_t*data,int len){
    for(int i=0;i<len;i++)tx_buf[i]=data[i];
    tx_desc_t*d=&tx_ring[tx_cur];
    d->addr=(uint64_t)tx_buf; d->len=len; d->cso=0;
    d->cmd=0x0B; /* EOP|IFCS|RS */ d->status=0; d->css=0; d->special=0;
    tx_cur=(tx_cur+1)%TX_N;
    e1000[E1000_TDT/4]=tx_cur;
}
static int e1000_recv(uint8_t*out){
    rx_desc_t*d=&rx_ring[rx_cur];
    if(!(d->status&1))return 0;
    int len=d->len;
    for(int i=0;i<len&&i<2048;i++)out[i]=rx_buf[rx_cur][i];
    d->status=0;
    e1000[E1000_RDT/4]=rx_cur;
    rx_cur=(rx_cur+1)%RX_N;
    return len;
}
static void dhcp_discover(void){
    static uint8_t pkt[600];
    for(int i=0;i<600;i++)pkt[i]=0;
    uint8_t*eth=pkt;
    for(int i=0;i<6;i++)eth[i]=0xFF;
    for(int i=0;i<6;i++)eth[6+i]=mac[i];
    eth[12]=0x08;eth[13]=0x00;
    uint8_t*ip=pkt+14;
    int udp_len=8+300, ip_len=20+udp_len;
    ip[0]=0x45;ip[2]=ip_len>>8;ip[3]=ip_len&0xFF;
    ip[6]=0x40;ip[8]=64;ip[9]=17;
    ip[16]=ip[17]=ip[18]=ip[19]=0xFF;
    uint16_t c=csum16(ip,20);ip[10]=c>>8;ip[11]=c&0xFF;
    uint8_t*udp=ip+20;
    udp[0]=0;udp[1]=68;udp[2]=0;udp[3]=67;
    udp[4]=udp_len>>8;udp[5]=udp_len&0xFF;
    uint8_t*dh=udp+8;
    dh[0]=1;dh[1]=1;dh[2]=6;
    dh[4]=0x39;dh[5]=0x03;dh[6]=0xF3;dh[7]=0x26; /* xid */
    dh[10]=0x80; /* broadcast */
    for(int i=0;i<6;i++)dh[28+i]=mac[i];
    dh[236]=99;dh[237]=130;dh[238]=83;dh[239]=99;
    dh[240]=53;dh[241]=1;dh[242]=1; /* discover */
    dh[243]=55;dh[244]=3;dh[245]=1;dh[246]=3;dh[247]=6;
    dh[248]=255;
    e1000_send(pkt,14+ip_len);
}
static void init_e1000(void){
    uint8_t bus,slot,func;
    if(!pci_find(0x02,0x00,0x8086,&bus,&slot,&func)){
        serial_write("[rete] nessuna scheda e1000\n");return;
    }
    uint32_t bar=pci_read(bus,slot,func,0x10)&~0xFULL;
    uint32_t cmd=pci_read(bus,slot,func,0x04);
    pci_write(bus,slot,func,0x04,cmd|0x06); /* memory + bus master */
    e1000=(volatile uint32_t*)(uint64_t)bar;
    e1000[E1000_CTRL/4]|=1<<26; /* reset */
    for(volatile int i=0;i<100000;i++);
    e1000[E1000_IMC/4]=0xFFFFFFFF;
    uint32_t ral=e1000[E1000_RAL/4], rah=e1000[E1000_RAH/4];
    mac[0]=ral;mac[1]=ral>>8;mac[2]=ral>>16;mac[3]=ral>>24;
    mac[4]=rah;mac[5]=rah>>8;
    for(int i=0;i<RX_N;i++){
        rx_ring[i].addr=(uint64_t)rx_buf[i];rx_ring[i].status=0;
    }
    e1000[E1000_RDBAL/4]=(uint32_t)(uint64_t)rx_ring;
    e1000[E1000_RDBAH/4]=(uint32_t)((uint64_t)rx_ring>>32);
    e1000[E1000_RDLEN/4]=RX_N*16;
    e1000[E1000_RDH/4]=0;e1000[E1000_RDT/4]=RX_N-1;
    e1000[E1000_RCTL/4]=(1<<1)|(1<<15)|(1<<3)|(1<<4); /* EN,BAM,UPE,MPE, buffer 2048 */
    e1000[E1000_TDBAL/4]=(uint32_t)(uint64_t)tx_ring;
    e1000[E1000_TDBAH/4]=(uint32_t)((uint64_t)tx_ring>>32);
    e1000[E1000_TDLEN/4]=TX_N*16;
    e1000[E1000_TDH/4]=0;e1000[E1000_TDT/4]=0;
    e1000[E1000_TCTL/4]=(1<<1)|(1<<3)|(0x10<<4)|(0x40<<12);
    e1000[E1000_CTRL/4]|=1<<6; /* link up */
    net_ok=1;
    serial_write("[rete] e1000 MAC ");
    for(int i=0;i<6;i++){serial_write_hex(mac[i]);if(i<5)serial_write(":");}
    serial_write("\n[rete] DHCP discover...\n");
    dhcp_discover();
    static uint8_t buf[2048];
    for(int tries=0;tries<300000;tries++){
        for(volatile int d=0;d<2000;d++);
        int len=e1000_recv(buf);
        if(len>14+20+8+240&&buf[12]==0x08&&buf[13]==0x00&&buf[14+9]==17){
            uint8_t*udp=buf+14+20;
            if(udp[2]==0&&udp[3]==68){
                uint8_t*dh=udp+8;
                if(dh[0]==2){
                    for(int i=0;i<4;i++)ip_addr[i]=dh[16+i];
                    serial_write("[rete] DHCP offer IP ");
                    char s[32];net_ip_string(s);serial_write(s);serial_write("\n");
                    return;
                }
            }
        }
    }
    serial_write("[rete] DHCP nessuna risposta\n");
}
int net_ready(void){return net_ok&&ip_addr[0]!=0;}
static void put_dec(char*out,int*pos,int v){
    char tmp[8];int n=0;
    if(!v)tmp[n++]='0';
    while(v){tmp[n++]='0'+v%10;v/=10;}
    while(n)out[(*pos)++]=tmp[--n];
}
void net_ip_string(char*out){
    int pos=0;
    for(int i=0;i<4;i++){put_dec(out,&pos,ip_addr[i]);if(i<3)out[pos++]='.';}
    out[pos]=0;
}
void net_mac_string(char*out){
    const char*hex="0123456789abcdef";int pos=0;
    for(int i=0;i<6;i++){
        out[pos++]=hex[mac[i]>>4];out[pos++]=hex[mac[i]&15];
        if(i<5)out[pos++]=':';
    }
    out[pos]=0;
}
/* ---------- AHCI ---------- */
static int disk_ok=0; static uint32_t disk_secs=0;
static volatile uint32_t* ahci_port=0;
typedef struct { uint8_t cfis[64]; uint8_t acmd[16]; uint8_t rsv[48];
    struct { uint64_t dba; uint32_t rsv; uint32_t dbc; } prdt[1]; } __attribute__((packed)) ahci_cmd_table_t;
static uint8_t ahci_clb[1024] __attribute__((aligned(1024)));
static uint8_t ahci_fb[256] __attribute__((aligned(256)));
static ahci_cmd_table_t ahci_table __attribute__((aligned(128)));
static uint8_t disk_buf[512] __attribute__((aligned(16)));
static void init_ahci(void){
    uint8_t bus,slot,func;
    if(!pci_find(0x01,0x06,0,&bus,&slot,&func)){
        serial_write("[disco] nessun controller AHCI\n");return;
    }
    uint32_t abar=pci_read(bus,slot,func,0x24)&~0xFULL;
    uint32_t cmd=pci_read(bus,slot,func,0x04);
    pci_write(bus,slot,func,0x04,cmd|0x06);
    volatile uint32_t*hba=(volatile uint32_t*)(uint64_t)abar;
    hba[0x04/4]|=1<<31; /* AHCI enable */
    uint32_t pi=hba[0x0C/4];
    for(int port=0;port<32;port++){
        if(!(pi&(1u<<port)))continue;
        volatile uint32_t*px=hba+(0x100+port*0x80)/4;
        uint32_t ssts=px[0x28/4];
        if((ssts&0xF)!=3)continue;
        uint32_t sig=px[0x24/4];
        serial_write("[disco] AHCI porta ");serial_write_dec(port);
        serial_write(" sig=");serial_write_hex(sig);serial_write("\n");
        /* ferma, imposta liste, riavvia */
        px[0x18/4]&=~1u;
        for(volatile int i=0;i<100000&&(px[0x18/4]&(1<<15));i++);
        px[0x00/4]=(uint32_t)(uint64_t)ahci_clb;
        px[0x04/4]=(uint32_t)((uint64_t)ahci_clb>>32);
        px[0x08/4]=(uint32_t)(uint64_t)ahci_fb;
        px[0x0C/4]=(uint32_t)((uint64_t)ahci_fb>>32);
        px[0x30/4]=0xFFFFFFFF; /* SERR */
        px[0x18/4]|=(1<<4)|(1<<0); /* FRE + ST */
        /* comando READ DMA EXT LBA 0, 1 settore */
        for(int i=0;i<1024;i++)ahci_clb[i]=0;
        uint32_t*cl=(uint32_t*)ahci_clb;
        cl[0]=(5)|(1<<16); /* CFL=5, PRDTL=1 */
        cl[2]=(uint32_t)(uint64_t)&ahci_table;
        cl[3]=(uint32_t)((uint64_t)&ahci_table>>32);
        uint8_t*fis=ahci_table.cfis;
        for(int i=0;i<64;i++)fis[i]=0;
        fis[0]=0x27;fis[1]=0x80;fis[2]=0x25; /* READ DMA EXT */
        fis[7]=1<<6; /* LBA mode */
        fis[12]=1; /* count */
        ahci_table.prdt[0].dba=(uint64_t)disk_buf;
        ahci_table.prdt[0].dbc=511|(1u<<31);
        px[0x38/4]=1; /* CI slot 0 */
        int done=0;
        for(int t=0;t<2000000;t++){
            if(!(px[0x38/4]&1)){done=1;break;}
            if(px[0x20/4]&(1<<30))break; /* TFES */
        }
        if(done){
            disk_ok=1;ahci_port=px;
            serial_write("[disco] letto settore 0, primi byte: ");
            for(int i=0;i<8;i++){serial_write_hex(disk_buf[i]);serial_write(" ");}
            serial_write("\n");
            return;
        }
        serial_write("[disco] lettura AHCI fallita\n");
        return;
    }
    serial_write("[disco] AHCI senza dischi collegati\n");
}
int disk_ready(void){return disk_ok;}
uint32_t disk_sectors_lo(void){return disk_secs;}
void init_pci_drivers(void){
    init_e1000();
    init_ahci();
}

int net_raw_send(const uint8_t* frame,int len){
    if(!net_ok||len<14||len>2048)return -1;
    e1000_send(frame,len);
    return len;
}
int net_raw_recv(uint8_t* buf,int max){
    if(!net_ok||max<=0)return 0;
    static uint8_t tmp[2048];
    int len=e1000_recv(tmp);
    if(len<=0)return 0;
    if(len>max)len=max;
    for(int i=0;i<len;i++)buf[i]=tmp[i];
    return len;
}
void net_get_ip(uint8_t ip[4]){for(int i=0;i<4;i++)ip[i]=ip_addr[i];}
void net_get_mac(uint8_t mac_out[6]){for(int i=0;i<6;i++)mac_out[i]=mac[i];}

static int ahci_rw(uint32_t lba,uint8_t* buf,int write){
    if(!ahci_port)return 0;
    volatile uint32_t*px=ahci_port;
    for(int i=0;i<1024;i++)ahci_clb[i]=0;
    uint32_t*cl=(uint32_t*)ahci_clb;
    cl[0]=(5)|(write?1<<6:0)|(1<<16);
    cl[2]=(uint32_t)(uint64_t)&ahci_table;
    cl[3]=(uint32_t)((uint64_t)&ahci_table>>32);
    uint8_t*fis=ahci_table.cfis;
    for(int i=0;i<64;i++)fis[i]=0;
    fis[0]=0x27;fis[1]=0x80;fis[2]=write?0x35:0x25;
    fis[4]=lba;fis[5]=lba>>8;fis[6]=lba>>16;fis[7]=1<<6;
    fis[8]=lba>>24;
    fis[12]=1;
    if(write)for(int i=0;i<512;i++)disk_buf[i]=buf[i];
    ahci_table.prdt[0].dba=(uint64_t)disk_buf;
    ahci_table.prdt[0].dbc=511|(1u<<31);
    px[0x30/4]=0xFFFFFFFF;
    px[0x38/4]=1;
    for(int t=0;t<2000000;t++){
        if(!(px[0x38/4]&1)){
            if(!write)for(int i=0;i<512;i++)buf[i]=disk_buf[i];
            return 1;
        }
        if(px[0x20/4]&(1<<30))break;
    }
    return 0;
}
int disk_read_sector(uint32_t lba,uint8_t* buf){return ahci_rw(lba,buf,0);}
int disk_write_sector(uint32_t lba,const uint8_t* buf){return ahci_rw(lba,(uint8_t*)buf,1);}
