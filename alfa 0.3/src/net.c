#include "net.h"
#include "drivers.h"
#include "serial.h"
/* Stack di rete alfa 0.3: ARP, IPv4, ICMP, UDP/DNS, TCP client, HTTP/1.0.
   Polling con contatori (niente timer). Limiti: niente HTTPS, niente
   frammentazione IP, niente riassemblaggio TCP fuori ordine, una
   connessione alla volta. */
static uint8_t rxbuf[2048];
static uint16_t ip_id=1;
static uint16_t src_port_counter=49152;
static uint8_t arp_cache_ip[4]={0,0,0,0};
static uint8_t arp_cache_mac[6]={0,0,0,0,0,0};
static void spin(void){for(volatile int i=0;i<300;i++);}
static uint16_t csum(const uint8_t*p,int len){
    uint32_t sum=0;
    for(int i=0;i+1<len;i+=2)sum+=(p[i]<<8)|p[i+1];
    if(len&1)sum+=p[len-1]<<8;
    while(sum>>16)sum=(sum&0xFFFF)+(sum>>16);
    return (uint16_t)~sum;
}
static uint16_t csum_pseudo(const uint8_t src[4],const uint8_t dst[4],
                            uint8_t proto,const uint8_t*p,int len){
    uint8_t pseudo[12];
    for(int i=0;i<4;i++){pseudo[i]=src[i];pseudo[4+i]=dst[i];}
    pseudo[8]=0;pseudo[9]=proto;pseudo[10]=len>>8;pseudo[11]=len&0xFF;
    uint32_t sum=0;
    for(int i=0;i<12;i+=2)sum+=(pseudo[i]<<8)|pseudo[i+1];
    for(int i=0;i+1<len;i+=2)sum+=(p[i]<<8)|p[i+1];
    if(len&1)sum+=p[len-1]<<8;
    while(sum>>16)sum=(sum&0xFFFF)+(sum>>16);
    return (uint16_t)~sum;
}
static void log_ip(const char*what,const uint8_t ip[4]){
    serial_write("[net] ");serial_write(what);
    for(int i=0;i<4;i++){
        serial_write_dec(ip[i]);if(i<3)serial_write(".");
    }
    serial_write("\n");
}
static int ip_eq(const uint8_t a[4],const uint8_t b[4]){
    return a[0]==b[0]&&a[1]==b[1]&&a[2]==b[2]&&a[3]==b[3];
}
/* ARP: risolve next-hop (gateway .2 se fuori rete /24) */
static int arp_resolve(const uint8_t target[4],uint8_t mac_out[6]){
    uint8_t local[4],mymac[6];
    net_get_ip(local);net_get_mac(mymac);
    uint8_t hop[4];
    if(target[0]==local[0]&&target[1]==local[1]&&target[2]==local[2]){
        for(int i=0;i<4;i++)hop[i]=target[i];
    }else{
        hop[0]=local[0];hop[1]=local[1];hop[2]=local[2];hop[3]=2;
    }
    if(ip_eq(hop,arp_cache_ip)){
        for(int i=0;i<6;i++)mac_out[i]=arp_cache_mac[i];
        return 1;
    }
    uint8_t frame[42];
    for(int i=0;i<42;i++)frame[i]=0;
    for(int i=0;i<6;i++)frame[i]=0xFF;
    for(int i=0;i<6;i++)frame[6+i]=mymac[i];
    frame[12]=0x08;frame[13]=0x06;
    uint8_t*a=frame+14;
    a[1]=1;a[2]=0x08;a[3]=0;a[4]=6;a[5]=4;a[7]=1; /* request */
    for(int i=0;i<6;i++)a[8+i]=mymac[i];
    for(int i=0;i<4;i++)a[14+i]=local[i];
    for(int i=0;i<4;i++)a[24+i]=hop[i];
    for(int attempt=0;attempt<3;attempt++){
        net_raw_send(frame,42);
        for(int tries=0;tries<400000;tries++){
            spin();
            int len=net_raw_recv(rxbuf,2048);
            if(len>=42&&rxbuf[12]==0x08&&rxbuf[13]==0x06){
                uint8_t*r=rxbuf+14;
                if(r[7]==2&&ip_eq(r+14,hop)){
                    for(int i=0;i<6;i++){mac_out[i]=r[8+i];arp_cache_mac[i]=r[8+i];}
                    for(int i=0;i<4;i++)arp_cache_ip[i]=hop[i];
                    log_ip("ARP ok per ",hop);
                    return 1;
                }
            }
        }
    }
    serial_write("[net] ARP fallito\n");
    return 0;
}
static int send_ip(const uint8_t dst[4],uint8_t proto,
                   const uint8_t*payload,int plen){
    uint8_t dstmac[6],mymac[6],local[4];
    if(!arp_resolve(dst,dstmac))return -1;
    net_get_mac(mymac);net_get_ip(local);
    static uint8_t frame[2048];
    int total=20+plen;
    if(14+total>2048)return -1;
    for(int i=0;i<6;i++){frame[i]=dstmac[i];frame[6+i]=mymac[i];}
    frame[12]=0x08;frame[13]=0x00;
    uint8_t*ip=frame+14;
    for(int i=0;i<20;i++)ip[i]=0;
    ip[0]=0x45;ip[2]=total>>8;ip[3]=total&0xFF;
    ip[4]=ip_id>>8;ip[5]=ip_id&0xFF;ip_id++;
    ip[6]=0x40;ip[8]=64;ip[9]=proto;
    for(int i=0;i<4;i++){ip[12+i]=local[i];ip[16+i]=dst[i];}
    uint16_t c=csum(ip,20);ip[10]=c>>8;ip[11]=c&0xFF;
    for(int i=0;i<plen;i++)ip[20+i]=payload[i];
    return net_raw_send(frame,14+total);
}
/* riceve un pacchetto IP per noi con protocollo dato; ritorna offset payload */
static int recv_ip(uint8_t proto,int tries_max,int*plen_out){
    uint8_t local[4];net_get_ip(local);
    for(int tries=0;tries<tries_max;tries++){
        spin();
        int len=net_raw_recv(rxbuf,2048);
        if(len<14+20)continue;
        if(rxbuf[12]!=0x08||rxbuf[13]!=0x00)continue;
        uint8_t*ip=rxbuf+14;
        if((ip[0]>>4)!=4)continue;
        int ihl=(ip[0]&0xF)*4;
        if(ip[9]!=proto)continue;
        if(!ip_eq(ip+16,local))continue;
        int total=(ip[2]<<8)|ip[3];
        if(total>len-14)total=len-14;
        *plen_out=total-ihl;
        return 14+ihl;
    }
    return -1;
}
int net_ping(const uint8_t ip[4]){
    if(!net_ready())return -1;
    uint8_t local[4];net_get_ip(local);
    uint8_t icmp[40];
    for(int i=0;i<40;i++)icmp[i]=0;
    icmp[0]=8;icmp[1]=0; /* echo request */
    icmp[4]=0x47;icmp[5]=0x52;icmp[7]=1; /* id "GR", seq 1 */
    const char*msg="grafite-ping-0123456789";
    for(int i=0;i<23;i++)icmp[8+i]=msg[i];
    uint16_t c=csum(icmp,40);icmp[2]=c>>8;icmp[3]=c&0xFF;
    if(send_ip(ip,1,icmp,40)<0)return -1;
    log_ip("ping -> ",ip);
    for(int attempt=0;attempt<3;attempt++){
        int plen=0;
        int off=recv_ip(1,400000,&plen);
        if(off<0)continue;
        uint8_t*r=rxbuf+off;
        if(plen>=8&&r[0]==0&&r[4]==0x47&&r[5]==0x52){
            serial_write("[net] ping risposta ok\n");
            return 1;
        }
    }
    serial_write("[net] ping nessuna risposta\n");
    return 0;
}
/* DNS su UDP verso gateway .3 (10.0.2.3 in QEMU) */
int net_dns(const char*host,uint8_t ip_out[4]){
    if(!net_ready())return -1;
    /* hostname gia' numerico? */
    {
        int parts=0,val=0,digits=0,ok=1;
        uint8_t tmp[4]={0,0,0,0};
        for(const char*p=host;;p++){
            if(*p>='0'&&*p<='9'){val=val*10+(*p-'0');digits++;if(val>255)ok=0;}
            else if(*p=='.'||*p==0){
                if(!digits||parts>3){ok=0;break;}
                tmp[parts++]=val;val=0;digits=0;
                if(*p==0)break;
            }else{ok=0;break;}
        }
        if(ok&&parts==4){
            for(int i=0;i<4;i++)ip_out[i]=tmp[i];
            log_ip("DNS numerico ",ip_out);
            return 1;
        }
    }
    uint8_t local[4];net_get_ip(local);
    uint8_t dns[4]={local[0],local[1],local[2],3};
    uint16_t sport=src_port_counter++;
    uint8_t query[512];
    int qlen=0;
    query[qlen++]=0x47;query[qlen++]=0x52; /* id */
    query[qlen++]=0x01;query[qlen++]=0x00; /* RD */
    query[qlen++]=0;query[qlen++]=1;       /* qdcount */
    query[qlen++]=0;query[qlen++]=0;
    query[qlen++]=0;query[qlen++]=0;
    query[qlen++]=0;query[qlen++]=0;
    const char*p=host;
    while(*p){
        const char*dot=p;
        while(*dot&&*dot!='.')dot++;
        int lab=dot-p;
        if(lab<=0||lab>63)return -1;
        query[qlen++]=lab;
        for(int i=0;i<lab;i++)query[qlen++]=p[i];
        p=(*dot=='.')?dot+1:dot;
    }
    query[qlen++]=0;
    query[qlen++]=0;query[qlen++]=1; /* A */
    query[qlen++]=0;query[qlen++]=1; /* IN */
    uint8_t udp[8+512];
    int ulen=8+qlen;
    udp[0]=sport>>8;udp[1]=sport&0xFF;
    udp[2]=0;udp[3]=53;
    udp[4]=ulen>>8;udp[5]=ulen&0xFF;
    udp[6]=0;udp[7]=0;
    for(int i=0;i<qlen;i++)udp[8+i]=query[i];
    uint16_t c=csum_pseudo(local,dns,17,udp,ulen);
    udp[6]=c>>8;udp[7]=c&0xFF;
    serial_write("[net] DNS query ");serial_write(host);serial_write("\n");
    for(int attempt=0;attempt<3;attempt++){
        if(send_ip(dns,17,udp,ulen)<0)return -1;
        for(int round=0;round<3;round++){
            int plen=0;
            int off=recv_ip(17,4000000,&plen);
            if(off<0)break;
            uint8_t*r=rxbuf+off;
            if(plen<8+12)continue;
            if(((r[0]<<8)|r[1])!=53)continue;
            if(((r[2]<<8)|r[3])!=sport)continue;
            uint8_t*d=r+8;
            int dlen=plen-8;
            if(d[0]!=0x47||d[1]!=0x52)continue;
            int qd=(d[4]<<8)|d[5];
            int an=(d[6]<<8)|d[7];
            int pos=12;
            for(int i=0;i<qd;i++){
                while(pos<dlen&&d[pos]){
                    if((d[pos]&0xC0)==0xC0){pos+=2;goto qdone;}
                    pos+=d[pos]+1;
                }
                pos++;
                qdone:
                pos+=4;
            }
            for(int i=0;i<an;i++){
                if(pos>=dlen)break;
                if((d[pos]&0xC0)==0xC0)pos+=2;
                else{while(pos<dlen&&d[pos])pos+=d[pos]+1;pos++;}
                if(pos+10>dlen)break;
                int type=(d[pos]<<8)|d[pos+1];
                int rdlen=(d[pos+8]<<8)|d[pos+9];
                pos+=10;
                if(type==1&&rdlen==4&&pos+4<=dlen){
                    for(int k=0;k<4;k++)ip_out[k]=d[pos+k];
                    serial_write("[net] DNS ");serial_write(host);
                    serial_write(" -> ");
                    for(int k=0;k<4;k++){
                        serial_write_dec(ip_out[k]);
                        if(k<3)serial_write(".");
                    }
                    serial_write("\n");
                    return 1;
                }
                pos+=rdlen;
            }
        }
    }
    serial_write("[net] DNS fallito\n");
    return -1;
}
/* TCP client minimale */
typedef struct{
    uint8_t dst[4];
    uint16_t sport;
    uint32_t seq,ack;
    int connected; uint16_t dport;
} tcp_t;
static int tcp_send(tcp_t*t,uint8_t flags,const uint8_t*data,int dlen){
    uint8_t local[4];net_get_ip(local);
    static uint8_t seg[1500];
    int hlen=20;
    if(flags&0x02)hlen=24; /* MSS option sul SYN */
    if(hlen+dlen>1500)return -1;
    for(int i=0;i<hlen;i++)seg[i]=0;
    seg[0]=t->sport>>8;seg[1]=t->sport&0xFF;
    seg[2]=t->dport>>8;seg[3]=t->dport&0xFF;
    seg[4]=t->seq>>24;seg[5]=t->seq>>16;seg[6]=t->seq>>8;seg[7]=t->seq;
    seg[8]=t->ack>>24;seg[9]=t->ack>>16;seg[10]=t->ack>>8;seg[11]=t->ack;
    seg[12]=(hlen/4)<<4;
    seg[13]=flags;
    seg[14]=0xFF;seg[15]=0xFF; /* window */
    if(flags&0x02){
        seg[20]=2;seg[21]=4;seg[22]=0x05;seg[23]=0xB4; /* MSS 1460 */
    }
    for(int i=0;i<dlen;i++)seg[hlen+i]=data[i];
    uint16_t c=csum_pseudo(local,t->dst,6,seg,hlen+dlen);
    seg[16]=c>>8;seg[17]=c&0xFF;
    return send_ip(t->dst,6,seg,hlen+dlen);
}
static int tcp_connect(tcp_t*t,const uint8_t ip[4],uint16_t dport){
    t->dport=dport;
    for(int i=0;i<4;i++)t->dst[i]=ip[i];
    t->sport=src_port_counter++;
    t->seq=0x47520000+(uint32_t)t->sport;
    t->ack=0;t->connected=0;
    for(int attempt=0;attempt<3;attempt++){
        if(tcp_send(t,0x02,0,0)<0)return -1; /* SYN */
        for(int round=0;round<3;round++){
            int plen=0;
            int off=recv_ip(6,400000,&plen);
            if(off<0)break;
            uint8_t*r=rxbuf+off;
            if(plen<20)continue;
            if(((r[2]<<8)|r[3])!=t->sport)continue;
            uint8_t flags=r[13];
            if(flags&0x04){serial_write("[net] TCP RST\n");return -1;}
            if((flags&0x12)==0x12){ /* SYN+ACK */
                uint32_t rseq=((uint32_t)r[4]<<24)|((uint32_t)r[5]<<16)|
                              ((uint32_t)r[6]<<8)|r[7];
                t->seq+=1;
                t->ack=rseq+1;
                tcp_send(t,0x10,0,0); /* ACK */
                t->connected=1;
                log_ip("TCP connesso a ",ip);
                return 1;
            }
        }
    }
    serial_write("[net] TCP connect fallita\n");
    return -1;
}
int net_http_get(const char*host,const char*path,char*buf,int max){
    if(!net_ready()||max<2)return -1;
    char hostname[64];int hi=0;uint16_t port=80;
    while(host[hi]&&host[hi]!=':'&&hi<63){hostname[hi]=host[hi];hi++;}
    hostname[hi]=0;
    if(host[hi]==':'){port=0;for(int i=hi+1;host[i]>='0'&&host[i]<='9';i++)port=port*10+(host[i]-'0');}
    uint8_t ip[4];
    if(net_dns(hostname,ip)<0)return -1;
    tcp_t t;
    if(tcp_connect(&t,ip,port)<0)return -1;
    /* richiesta HTTP/1.0 */
    char req[512];int rlen=0;
    const char*parts[8];
    parts[0]="GET ";parts[1]=path[0]?path:"/";
    parts[2]=" HTTP/1.0\r\nHost: ";parts[3]=host;
    parts[4]="\r\nUser-Agent: GrafiteOS/0.3\r\nAccept: text/html,*/*\r\nConnection: close\r\n\r\n";
    parts[5]=0;
    for(int i=0;parts[i];i++)
        for(const char*p=parts[i];*p&&rlen<500;p++)req[rlen++]=*p;
    if(tcp_send(&t,0x18,(const uint8_t*)req,rlen)<0)return -1;
    t.seq+=rlen;
    serial_write("[net] HTTP GET ");serial_write(host);
    serial_write(path);serial_write("\n");
    int got=0,idle_rounds=0,fin=0;
    buf[0]=0;
    while(!fin&&idle_rounds<6){
        int plen=0;
        int off=recv_ip(6,400000,&plen);
        if(off<0){idle_rounds++;continue;}
        uint8_t*r=rxbuf+off;
        if(plen<20)continue;
        if(((r[2]<<8)|r[3])!=t.sport)continue;
        uint8_t flags=r[13];
        int hlen=(r[12]>>4)*4;
        if(hlen<20||hlen>plen)continue;
        uint32_t rseq=((uint32_t)r[4]<<24)|((uint32_t)r[5]<<16)|
                      ((uint32_t)r[6]<<8)|r[7];
        int dlen=plen-hlen;
        if(flags&0x04)break; /* RST */
        if(dlen>0&&rseq==t.ack){
            int copy=dlen;
            if(got+copy>max-1)copy=max-1-got;
            if(copy>0){
                for(int i=0;i<copy;i++)buf[got+i]=r[hlen+i];
                got+=copy;buf[got]=0;
            }
            t.ack+=dlen;
            idle_rounds=0;
            tcp_send(&t,0x10,0,0);
            if(got>=max-1)break;
        }else if(dlen>0&&rseq<t.ack){
            tcp_send(&t,0x10,0,0); /* duplicato: ri-ACK */
        }
        if(flags&0x01){ /* FIN */
            if(rseq+dlen==t.ack)t.ack+=1;
            tcp_send(&t,0x11,0,0); /* FIN+ACK */
            t.seq+=1;
            fin=1;
        }
    }
    if(!fin){
        tcp_send(&t,0x11,0,0);
    }
    serial_write("[net] HTTP ricevuti byte=");serial_write_dec(got);
    serial_write("\n");
    return got>0?got:-1;
}
