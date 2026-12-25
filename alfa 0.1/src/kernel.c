/* Grafite OS alfa 0.1
 * Kernel x86 32-bit da zero: desktop stile macOS, window manager e app interne.
 * Le app esterne (Linux/Windows/macOS) arriveranno con processi, filesystem
 * e caricatori ELF/PE/Mach-O: vedi ROADMAP.md nella radice della repo. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "gdt.h"
#include "idt.h"
#include "pic.h"
#include "keyboard.h"
#include "multiboot.h"
#include "kmalloc.h"
#include "mouse.h"
#include "font.h"
#include "io.h"
#include "serial.h"
#include "timer.h"

#define OS_NAME "Grafite OS"
#define OS_VERSION "alfa 0.1"

/* Il compilatore puo' emettere chiamate a queste funzioni anche freestanding. */
void *memcpy(void *d,const void *s,size_t n){uint8_t*dd=d;const uint8_t*ss=s;while(n--)*dd++=*ss++;return d;}
void *memset(void *d,int v,size_t n){uint8_t*dd=d;while(n--)*dd++=(uint8_t)v;return d;}
size_t strlen(const char*s){size_t n=0;while(s[n])n++;return n;}

/* ---------- stringhe ---------- */
static int s_len(const char*s){int n=0;while(s[n])n++;return n;}
static void s_copy(char*d,const char*s,int max){int i=0;for(;i<max-1&&s[i];i++)d[i]=s[i];d[i]=0;}
static int s_eq(const char*a,const char*b){while(*a&&*b){if(*a!=*b)return 0;a++;b++;}return *a==*b;}
static int s_starts(const char*s,const char*p){while(*p){if(*s!=*p)return 0;s++;p++;}return 1;}
static void s_cat(char*d,const char*s,int max){int n=s_len(d);int i=0;while(s[i]&&n<max-1)d[n++]=s[i++];d[n]=0;}
static void fmt_int(char*out,int v){char tmp[16];int i=0,n=0;if(v<0){out[n++]='-';v=-v;}if(!v)tmp[i++]='0';while(v){tmp[i++]='0'+v%10;v/=10;}while(i)out[n++]=tmp[--i];out[n]=0;}
static void fmt_uint(char*out,uint32_t v){char tmp[16];int i=0,n=0;if(!v)tmp[i++]='0';while(v){tmp[i++]='0'+v%10;v/=10;}while(i)out[n++]=tmp[--i];out[n]=0;}
static void fmt_2(char*out,int v){out[0]='0'+(v/10)%10;out[1]='0'+v%10;out[2]=0;}

/* ---------- framebuffer ---------- */
static uint32_t *front=0,*back=0,*bg=0;
static int W=1024,H=768,pitch_px=1024;
static uint32_t ram_kb=0;

#define C_WHITE 0xFFFFFF
#define C_BLACK 0x000000
#define C_TEXT 0xE8EDF2
#define C_MUTED 0x9AA7B4
#define C_PANEL 0x1B2027
#define C_PANEL2 0x232A33
#define C_BORDER 0x39434F
#define C_WIN 0x20262F
#define C_TITLE 0x171C23
#define C_RED 0xFF5F57
#define C_YELLOW 0xFFBD2E
#define C_GREEN 0x28CA41

typedef struct{uint32_t top,bottom,blob1,blob2,accent;} Theme;
static const Theme themes[4]={
 {0x1B2A4A,0x0B0F1A,0x2E5AAC,0x7A3FF2,0x388BFD}, /* Grafite */
 {0x0B3B4F,0x06131C,0x0E7C86,0x1B9AAA,0x22B8CF}, /* Oceano */
 {0x4A1E3C,0x160A18,0xC94F6D,0xF2994A,0xF2784B}, /* Tramonto */
 {0x123524,0x07130D,0x1E7A4C,0x7FB069,0x3FA46A}, /* Foresta */
};
static const char *theme_names[4]={"Grafite","Oceano","Tramonto","Foresta"};
static int theme_idx=0;
static int accent_idx=-1; /* -1 = colore del tema */
static const uint32_t accent_colors[5]={0x2E9BE6,0x34C759,0xFF9F0A,0xFF6482,0x5E5CE6};
static uint32_t accent(void){return accent_idx>=0?accent_colors[accent_idx]:themes[theme_idx].accent;}

static void px(uint32_t*fb,int x,int y,uint32_t c){if(x>=0&&x<W&&y>=0&&y<H)fb[y*W+x]=c;}
static uint32_t blend(uint32_t dst,uint32_t src,int a){
 int r=((int)(dst>>16&255)*(255-a)+(int)(src>>16&255)*a)/255;
 int g=((int)(dst>>8&255)*(255-a)+(int)(src>>8&255)*a)/255;
 int b=((int)(dst&255)*(255-a)+(int)(src&255)*a)/255;
 return (r<<16)|(g<<8)|b;
}
static void rect(uint32_t*fb,int x,int y,int w,int h,uint32_t c){
 for(int j=0;j<h;j++)for(int i=0;i<w;i++)px(fb,x+i,y+j,c);
}
static void rect_alpha(uint32_t*fb,int x,int y,int w,int h,uint32_t c,int a){
 for(int j=0;j<h;j++)for(int i=0;i<w;i++){int X=x+i,Y=y+j;if(X>=0&&X<W&&Y>=0&&Y<H)fb[Y*W+X]=blend(fb[Y*W+X],c,a);}
}
static void rrect(uint32_t*fb,int x,int y,int w,int h,int r,uint32_t c){
 for(int j=0;j<h;j++)for(int i=0;i<w;i++){
  int dx=0,dy=0,corner=0;
  if(i<r&&j<r){dx=r-i-1;dy=r-j-1;corner=1;}
  else if(i>=w-r&&j<r){dx=i-(w-r);dy=r-j-1;corner=1;}
  else if(i<r&&j>=h-r){dx=r-i-1;dy=j-(h-r);corner=1;}
  else if(i>=w-r&&j>=h-r){dx=i-(w-r);dy=j-(h-r);corner=1;}
  if(!corner||dx*dx+dy*dy<=r*r)px(fb,x+i,y+j,c);
 }
}
static void circle(uint32_t*fb,int cx,int cy,int r,uint32_t c){
 for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++)if(i*i+j*j<=r*r)px(fb,cx+i,cy+j,c);
}
static void circle_alpha(uint32_t*fb,int cx,int cy,int r,uint32_t c,int a){
 for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++)if(i*i+j*j<=r*r){int X=cx+i,Y=cy+j;if(X>=0&&X<W&&Y>=0&&Y<H)fb[Y*W+X]=blend(fb[Y*W+X],c,a);}
}
static void hline(uint32_t*fb,int x,int y,int w,uint32_t c){rect(fb,x,y,w,1,c);}
static void vline(uint32_t*fb,int x,int y,int h,uint32_t c){rect(fb,x,y,1,h,c);}

static void draw_char(uint32_t*fb,char ch,int x,int y,uint32_t fg,int scale){
 unsigned char c=(unsigned char)ch; if(c>=128)c='?';
 char*g=font8x8_basic[c];
 for(int j=0;j<8;j++)for(int i=0;i<8;i++)if((g[j]>>i)&1) /* font8x8: bit 0 = pixel piu' a sinistra */
  rect(fb,x+i*scale,y+j*scale,scale,scale,fg);
}
static void text(uint32_t*fb,const char*s,int x,int y,uint32_t fg){
 int ox=x;while(*s){if(*s=='\n'){x=ox;y+=11;}else{draw_char(fb,*s,x,y,fg,1);x+=8;}s++;}
}
static void text_big(uint32_t*fb,const char*s,int x,int y,uint32_t fg){
 while(*s){draw_char(fb,*s,x,y,fg,2);x+=16;s++;}
}
static void text_center(uint32_t*fb,const char*s,int cx,int y,uint32_t fg){
 text(fb,s,cx-s_len(s)*4,y,fg);
}
static void text_big_center(uint32_t*fb,const char*s,int cx,int y,uint32_t fg){
 text_big(fb,s,cx-s_len(s)*8,y,fg);
}
static void text_bold(uint32_t*fb,const char*s,int x,int y,uint32_t fg){
 text(fb,s,x,y,fg);text(fb,s,x+1,y,fg);
}

static void render_wallpaper(void){
 const Theme*t=&themes[theme_idx];
 for(int y=0;y<H;y++){
  uint32_t c=blend(t->top,t->bottom,H>1?(y*255)/(H-1):0);
  for(int x=0;x<W;x++)bg[y*W+x]=c;
 }
 circle_alpha(bg,W*3/4,H/4,H/2,t->blob1,90);
 circle_alpha(bg,W/5,H*3/4,H/2,t->blob2,80);
 circle_alpha(bg,W/2,H/2,H/3,t->blob1,45);
}
static void flip(void){
 for(int y=0;y<H;y++)for(int x=0;x<W;x++)front[y*pitch_px+x]=back[y*W+x];
}
static void draw_cursor(int x,int y){
 static const char*cur[16]={
 "X...............","XX..............","XWX.............","XWWX............",
 "XWWWX...........","XWWWWX..........","XWWWWWX.........","XWWWWWWX........",
 "XWWWWWWWX.......","XWWWWXXXXX......","XWWXWWX.........","XWX.XWWX........",
 "XX..XWWX........","X....XWWX.......",".....XWWX.......","......XXX......."};
 for(int j=0;j<16;j++)for(int i=0;i<16;i++){
  if(cur[j][i]=='X')px(back,x+i,y+j,C_BLACK);
  else if(cur[j][i]=='W')px(back,x+i,y+j,C_WHITE);
 }
}

void kernel_panic(uint32_t int_no,uint32_t err,uint32_t eip){
 if(!front||!back)return;
 rect(back,0,0,W,H,0x1A0D12);
 text_big(back,"Grafite OS si e' fermato",60,70,C_WHITE);
 char line[96];char num[16];
 s_copy(line,"Eccezione CPU ",96);fmt_uint(num,int_no);s_cat(line,num,96);
 s_cat(line,"  errore ",96);fmt_uint(num,err);s_cat(line,num,96);
 s_cat(line,"  EIP ",96);fmt_uint(num,eip);s_cat(line,num,96);
 text(back,line,60,120,C_MUTED);
 text(back,"Dettagli inviati sulla porta seriale. Riavvia la macchina virtuale.",60,145,C_MUTED);
 flip();
}

/* ---------- orologio RTC ---------- */
static uint8_t rtc_reg(int r){outb(0x70,r);return inb(0x71);}
static int bcd(uint8_t v){return ((v>>4)*10)+(v&15);}
static void rtc_now(int*h,int*m,int*s,int*day,int*mon,int*year){
 while(rtc_reg(0x0A)&0x80){}
 uint8_t regB=rtc_reg(0x0B);
 int binary=(regB&0x04)!=0; int h24=(regB&0x02)!=0;
 uint8_t rh=rtc_reg(0x04),rm=rtc_reg(0x02),rs=rtc_reg(0x00);
 uint8_t rd=rtc_reg(0x07),rmon=rtc_reg(0x08),ry=rtc_reg(0x09);
 if(binary){*h=rh;*m=rm;*s=rs;*day=rd;*mon=rmon;*year=2000+ry;}
 else{*h=bcd(rh&0x7F);*m=bcd(rm);*s=bcd(rs);*day=bcd(rd);*mon=bcd(rmon);*year=2000+bcd(ry);}
 if(!h24){int pm=(rh&0x80)!=0;if(pm&&*h<12)*h+=12;if(!pm&&*h==12)*h=0;}
}
static void clock_string(char*out,int with_seconds){
 int h,m,s,d,mo,y;rtc_now(&h,&m,&s,&d,&mo,&y);
 char a[4],b[4],c[4];fmt_2(a,h);fmt_2(b,m);fmt_2(c,s);
 s_copy(out,a,16);s_cat(out,":",16);s_cat(out,b,16);
 if(with_seconds){s_cat(out,":",16);s_cat(out,c,16);}
}
static void date_string(char*out){
 int h,m,s,d,mo,y;rtc_now(&h,&m,&s,&d,&mo,&y);
 char a[4],b[4],c[8];fmt_2(a,d);fmt_2(b,mo);fmt_int(c,y);
 s_copy(out,a,16);s_cat(out,"/",16);s_cat(out,b,16);s_cat(out,"/",16);s_cat(out,c,16);
}

/* ---------- app e finestre ---------- */
enum{APP_FINDER=0,APP_TERMINAL,APP_NOTES,APP_CALC,APP_MONITOR,APP_SECURITY,APP_EMU,APP_SETTINGS,APP_INFO,APP_COUNT};
static const char*app_names[APP_COUNT]={"Finder","Terminale","Note","Calcolatrice","Monitor","Sicurezza","Emulatore","Impostazioni","Info"};
static const uint32_t app_colors[APP_COUNT]={0x2E9BE6,0x22272E,0xF5C542,0xFF9F0A,0x34C759,0xFF453A,0xBF5AF2,0x8E8E93,0x5E5CE6};

typedef struct{int x,y,w,h,open,minimized,maximized,px,py,pw,ph;} Window;
static Window wins[APP_COUNT];
static int zorder[APP_COUNT]; /* dal basso verso l'alto */
static int focused_app=-1;
static int menu_open=0;
static char username[32]=""; static char password[32]="";
static int os_state=0; /* 0 setup, 1 desktop, 2 blocco */
static int setup_step=0;
static char edit_buf[64]=""; static int edit_len=0;
static char auth_msg[64]="";

static void bring_front(int app){
 int pos=-1;for(int i=0;i<APP_COUNT;i++)if(zorder[i]==app)pos=i;
 if(pos<0)return;
 for(int i=pos;i<APP_COUNT-1;i++)zorder[i]=zorder[i+1];
 zorder[APP_COUNT-1]=app; focused_app=app;
}
static void open_app(int app){
 if(!wins[app].open||wins[app].minimized)
  serial_write("[app] apro "),serial_write(app_names[app]),serial_write("\n");
 wins[app].open=1;wins[app].minimized=0;bring_front(app);
}
static void refocus(void){
 focused_app=-1;
 for(int i=APP_COUNT-1;i>=0;i--){int a=zorder[i];if(wins[a].open&&!wins[a].minimized){focused_app=a;break;}}
}
static void init_windows(void){
 for(int i=0;i<APP_COUNT;i++){zorder[i]=i;wins[i].open=0;wins[i].minimized=0;wins[i].maximized=0;}
 wins[APP_FINDER]=(Window){56,58,580,384,1,0,0,0,0,0,0};
 wins[APP_TERMINAL]=(Window){462,356,504,302,1,0,0,0,0,0,0};
 wins[APP_NOTES]=(Window){150,110,480,340,0,0,0,0,0,0,0};
 wins[APP_CALC]=(Window){640,110,300,392,0,0,0,0,0,0,0};
 wins[APP_MONITOR]=(Window){560,84,400,330,0,0,0,0,0,0,0};
 wins[APP_SECURITY]=(Window){252,84,520,392,0,0,0,0,0,0,0};
 wins[APP_EMU]=(Window){240,70,544,430,0,0,0,0,0,0,0};
 wins[APP_SETTINGS]=(Window){300,120,440,360,0,0,0,0,0,0,0};
 wins[APP_INFO]=(Window){330,130,380,330,0,0,0,0,0,0,0};
 bring_front(APP_TERMINAL);
}

/* Finder: filesystem in memoria, primo passo verso un vero filesystem. */
static int finder_folder=0;
static const char*finder_side[5]={"Recenti","Applicazioni","Documenti","Download","Sistema"};
static const char*finder_files[5][9]={
 {"Leggimi.txt","Roadmap.txt","Grafite OS alfa 0.1","Terminale",0,0,0,0,0},
 {"Finder","Terminale","Note","Calcolatrice","Monitor","Sicurezza","Emulatore","Impostazioni","Info"},
 {"Leggimi.txt","Roadmap.txt","Idee.txt",0,0,0,0,0,0},
 {"Grafite.ch8","Gioco.nds","Gioco.3ds","Gioco.gba","Gioco.gb","Gioco.nes","AppEsterna.app","Programma.exe","AppLinux.elf"},
 {"kernel.bin","driver: tastiera PS/2","driver: mouse PS/2","driver: framebuffer","firewall: attivo","privacy: no tracciamento","emulatore: CHIP-8 attivo","core DS/3DS: in arrivo",0},
};

/* Terminale */
#define TERM_LINES 16
static char term_lines[TERM_LINES][76]; static int term_count=0;
static char term_input[64]=""; static int term_len=0;
static void term_print(const char*s){
 if(term_count<TERM_LINES){s_copy(term_lines[term_count++],s,76);}
 else{for(int i=1;i<TERM_LINES;i++)s_copy(term_lines[i-1],term_lines[i],76);
      s_copy(term_lines[TERM_LINES-1],s,76);}
}
static void term_init(void){
 term_count=0;term_len=0;term_input[0]=0;
 term_print("Grafite OS alfa 0.1 - Terminale");
 term_print("Scrivi 'aiuto' per i comandi disponibili.");
 term_print("");
}
/* Note */
static char note_text[1024]="Idee per Grafite OS\n\n- desktop stile macOS\n- app Linux, Windows e Mac\n  passo passo, senza scorciatoie\n";
static int note_len=0;

/* ---------- disegno app ---------- */

/* Icone disegnate per ogni app (niente lettere): coordinate in % del lato. */
static void icon_rect(int ix,int iy,int sz,int a,int b,int w,int h,uint32_t c){
 rect(back,ix+sz*a/100,iy+sz*b/100,sz*w/100>0?sz*w/100:1,sz*h/100>0?sz*h/100:1,c);
}
static void icon_dot(int ix,int iy,int sz,int a,int b,int r,uint32_t c){
 circle(back,ix+sz*a/100,iy+sz*b/100,sz*r/100>0?sz*r/100:1,c);
}
static void draw_app_icon(int app,int ix,int iy,int sz){
 uint32_t wht=C_WHITE,dark=0x1B2027;
 switch(app){
  case APP_FINDER: /* faccina stile Finder */
   icon_dot(ix,iy,sz,35,38,6,dark);icon_dot(ix,iy,sz,65,38,6,dark);
   icon_rect(ix,iy,sz,48,42,4,22,dark);
   for(int i=0;i<5;i++)icon_rect(ix,iy,sz,30+i*9,68+(i==0||i==4?-6:0),7,6,dark);
   break;
  case APP_TERMINAL: /* >_ */
   for(int i=0;i<5;i++){icon_rect(ix,iy,sz,22+i*6,26+i*5,8,7,0x7EE787);
                        icon_rect(ix,iy,sz,22+i*6,66-i*5,8,7,0x7EE787);}
   icon_rect(ix,iy,sz,56,68,22,7,wht);
   break;
  case APP_NOTES: /* foglio con righe */
   icon_rect(ix,iy,sz,28,16,44,68,wht);
   icon_rect(ix,iy,sz,58,16,14,14,0xF5C542);
   for(int i=0;i<4;i++)icon_rect(ix,iy,sz,36,38+i*12,28-(i==3?10:0),5,0x8E8E93);
   break;
  case APP_CALC: /* display e tastierino */
   icon_rect(ix,iy,sz,22,14,56,20,dark);
   icon_rect(ix,iy,sz,58,19,14,10,0x7EE787);
   for(int r=0;r<3;r++)for(int c=0;c<3;c++)
    icon_dot(ix,iy,sz,32+c*18,50+r*16,6,wht);
   break;
  case APP_MONITOR: /* battito */
   icon_rect(ix,iy,sz,14,52,16,6,wht);
   for(int i=0;i<4;i++)icon_rect(ix,iy,sz,30+i*5,48-i*9,7,8,wht);
   for(int i=0;i<4;i++)icon_rect(ix,iy,sz,50+i*5,22+i*11,7,8,wht);
   icon_rect(ix,iy,sz,70,52,16,6,wht);
   break;
  case APP_SECURITY: /* scudo con spunta */
   {const int sw[6]={52,52,50,44,32,16};
    for(int i=0;i<6;i++)icon_rect(ix,iy,sz,50-sw[i]/2,12+i*12,sw[i],12,wht);}
   for(int i=0;i<3;i++)icon_rect(ix,iy,sz,34+i*7,44+i*7,9,8,0xFF453A);
   for(int i=0;i<4;i++)icon_rect(ix,iy,sz,52+i*6,58-i*9,9,8,0xFF453A);
   break;
  case APP_EMU: /* gamepad */
   rrect(back,ix+sz*14/100,iy+sz*30/100,sz*72/100,sz*42/100,sz*18/100,wht);
   icon_rect(ix,iy,sz,28,44,16,7,dark);icon_rect(ix,iy,sz,32,38,7,20,dark);
   icon_dot(ix,iy,sz,66,42,6,0xFF453A);icon_dot(ix,iy,sz,78,54,6,0x2E9BE6);
   icon_dot(ix,iy,sz,54,54,6,0x34C759);icon_dot(ix,iy,sz,66,64,6,0xF5C542);
   break;
  case APP_SETTINGS: /* ingranaggio */
   for(int i=0;i<8;i++){
    int a=i*45;int dx=0,dy=0;
    if(a==0){dx=30;}else if(a==45){dx=21;dy=21;}else if(a==90){dy=30;}
    else if(a==135){dx=-21;dy=21;}else if(a==180){dx=-30;}
    else if(a==225){dx=-21;dy=-21;}else if(a==270){dy=-30;}else{dx=21;dy=-21;}
    icon_rect(ix,iy,sz,44+dx,44+dy,12,12,wht);
   }
   icon_dot(ix,iy,sz,50,50,24,wht);
   icon_dot(ix,iy,sz,50,50,11,app_colors[APP_SETTINGS]);
   break;
  default: /* Info: cerchio con i */
   icon_dot(ix,iy,sz,50,50,34,wht);
   icon_dot(ix,iy,sz,50,50,27,app_colors[APP_INFO]);
   icon_dot(ix,iy,sz,50,34,6,wht);
   icon_rect(ix,iy,sz,46,46,8,26,wht);
   break;
 }
}

static int s_ends(const char*s,const char*suf);
/* App/giochi scaricati: l'icona viene trasformata nello stile Grafite
   (quadrato arrotondato, simbolo bianco, colore per tipo di file). */
static void draw_file_icon(const char*name,int ix,int iy,int sz){
 uint32_t bg=0x3A4656;int kind=0; /* 0 file 1 gioco 2 mac 3 win 4 linux 5 testo 6 bin */
 if(s_ends(name,".ch8")){bg=0xFF9F0A;kind=1;}
 else if(s_ends(name,".nds")){bg=0xFF453A;kind=1;}
 else if(s_ends(name,".3ds")||s_ends(name,".cia")){bg=0x00C7BE;kind=1;}
 else if(s_ends(name,".gba")){bg=0xBF5AF2;kind=1;}
 else if(s_ends(name,".gb")||s_ends(name,".gbc")){bg=0x34C759;kind=1;}
 else if(s_ends(name,".nes")||s_ends(name,".sfc")||s_ends(name,".smc")){bg=0x8E8E93;kind=1;}
 else if(s_ends(name,".iso")||s_ends(name,".cue")){bg=0x5E5CE6;kind=1;}
 else if(s_ends(name,".app")||s_ends(name,".dmg")){bg=0x2E9BE6;kind=2;}
 else if(s_ends(name,".exe")||s_ends(name,".msi")){bg=0x0A84FF;kind=3;}
 else if(s_ends(name,".elf")||s_ends(name,".AppImage")){bg=0xFF9F0A;kind=4;}
 else if(s_ends(name,".txt")||s_ends(name,".md")){bg=0xF2F2F7;kind=5;}
 else if(s_ends(name,".bin")){bg=0x48484A;kind=6;}
 rrect(back,ix,iy,sz,sz,sz/4,bg);
 rect_alpha(back,ix+sz/8,iy+sz/10,sz*3/4,sz/5,C_WHITE,55);
 if(kind==1){ /* gamepad */
  rrect(back,ix+sz*14/100,iy+sz*30/100,sz*72/100,sz*42/100,sz*18/100,C_WHITE);
  icon_rect(ix,iy,sz,28,44,16,7,0x1B2027);icon_rect(ix,iy,sz,32,38,7,20,0x1B2027);
  icon_dot(ix,iy,sz,70,46,7,bg);icon_dot(ix,iy,sz,58,58,7,bg);
 }else if(kind==2){ /* finestra Mac */
  icon_rect(ix,iy,sz,22,24,56,52,C_WHITE);
  icon_dot(ix,iy,sz,32,34,5,0xFF453A);icon_dot(ix,iy,sz,46,34,5,0xF5C542);
  icon_rect(ix,iy,sz,30,50,40,6,0x2E9BE6);icon_rect(ix,iy,sz,30,62,28,6,0x8E8E93);
 }else if(kind==3){ /* quattro riquadri Windows */
  icon_rect(ix,iy,sz,24,24,24,24,C_WHITE);icon_rect(ix,iy,sz,52,24,24,24,C_WHITE);
  icon_rect(ix,iy,sz,24,52,24,24,C_WHITE);icon_rect(ix,iy,sz,52,52,24,24,C_WHITE);
 }else if(kind==4){ /* pinguino stilizzato */
  icon_dot(ix,iy,sz,50,52,30,0x1B2027);
  icon_dot(ix,iy,sz,50,60,18,C_WHITE);
  icon_dot(ix,iy,sz,42,40,5,C_WHITE);icon_dot(ix,iy,sz,58,40,5,C_WHITE);
  icon_rect(ix,iy,sz,44,48,12,6,0xFF9F0A);
 }else if(kind==5){
  for(int i=0;i<4;i++)icon_rect(ix,iy,sz,28,26+i*14,44-(i==3?14:0),6,0x8E8E93);
 }else if(kind==6){ /* chip */
  icon_rect(ix,iy,sz,30,30,40,40,C_WHITE);
  icon_rect(ix,iy,sz,42,42,16,16,0x48484A);
  for(int i=0;i<3;i++){icon_rect(ix,iy,sz,34+i*14,16,6,14,C_WHITE);
                       icon_rect(ix,iy,sz,34+i*14,70,6,14,C_WHITE);}
 }else{
  icon_rect(ix,iy,sz,28,20,44,60,C_WHITE);
  icon_rect(ix,iy,sz,28,20,44,10,0x8E8E93);
 }
}
static void app_finder(Window*w){
 int x=w->x,y=w->y+30;
 rect(back,x,y,150,w->h-30,0x1A2029); vline(back,x+150,y,w->h-30,C_BORDER);
 text(back,"Preferiti",x+14,y+14,C_MUTED);
 for(int i=0;i<5;i++){
  int iy=y+36+i*34;
  if(i==finder_folder)rrect(back,x+8,iy-5,134,26,6,accent());
  text(back,finder_side[i],x+16,iy,i==finder_folder?C_WHITE:C_TEXT);
 }
 text_bold(back,finder_side[finder_folder],x+170,y+14,C_TEXT);
 for(int i=0;i<9&&finder_files[finder_folder][i];i++){
  int iy=y+44+i*32;
  if(finder_folder==1){
   rrect(back,x+170,iy,34,26,6,app_colors[i]);
   draw_app_icon(i,x+174,iy,26);
  }else draw_file_icon(finder_files[finder_folder][i],x+174,iy,26);
  text(back,finder_files[finder_folder][i],x+216,iy+9,C_TEXT);
 }
 text(back,"Filesystem in memoria (alfa)",x+170,y+w->h-52,C_MUTED);
}
static void app_terminal(Window*w){
 int x=w->x+12,y=w->y+42;
 rect(back,w->x+6,w->y+36,w->w-12,w->h-42,0x0D1117);
 for(int i=0;i<term_count;i++)text(back,term_lines[i],x,y+i*13,0xC9D1D9);
 char prompt[96];s_copy(prompt,username[0]?username:"utente",96);s_cat(prompt,"@grafite ~ % ",96);
 s_cat(prompt,term_input,96);
 int py=y+term_count*13; if(py>w->y+w->h-24)py=w->y+w->h-24;
 text(back,prompt,x,py,0x7EE787);
 if((timer_ticks()/50)%2==0)rect(back,x+s_len(prompt)*8+2,py,7,9,0x7EE787);
}
static void app_notes(Window*w){
 int x=w->x+16,y=w->y+46,maxchars=(w->w-32)/8;
 rect(back,w->x+8,w->y+38,w->w-16,w->h-46,0xFFF8DC);
 int cx=x,cy=y;
 for(int i=0;i<note_len;i++){
  char c=note_text[i];
  if(c=='\n'||cx>x+(maxchars-1)*8){cx=x;cy+=13;if(c=='\n')continue;}
  if(cy>w->y+w->h-24)break;
  draw_char(back,c,cx,cy,0x222222,1);cx+=8;
 }
 if((timer_ticks()/50)%2==0)rect(back,cx,cy,2,10,accent());
}
static void bar(int x,int y,int w,int pct,uint32_t c){
 if(pct<0)pct=0;
 if(pct>100)pct=100;
 rrect(back,x,y,w,12,6,C_BORDER); if(pct>0)rrect(back,x,y,w*pct/100,12,6,c);
}

/* Calcolatrice vera, interi */
static int calc_value=0,calc_acc=0,calc_fresh=1;
static char calc_op=0;
static void calc_apply(void){
 if(calc_op=='+')calc_acc+=calc_value;
 else if(calc_op=='-')calc_acc-=calc_value;
 else if(calc_op=='*')calc_acc*=calc_value;
 else if(calc_op=='/')calc_acc=calc_value?calc_acc/calc_value:0;
 else calc_acc=calc_value;
}
static void calc_key(char c){
 if(c>='0'&&c<='9'){
  if(calc_fresh){calc_value=0;calc_fresh=0;}
  if(calc_value<100000000)calc_value=calc_value*10+(c-'0');
 }else if(c=='+'||c=='-'||c=='*'||c=='/'){
  if(!calc_fresh)calc_apply();
  calc_value=calc_acc;calc_op=c;calc_fresh=1;
 }else if(c=='='){
  calc_apply();calc_value=calc_acc;calc_op=0;calc_fresh=1;
 }else if(c=='C'){
  calc_value=0;calc_acc=0;calc_op=0;calc_fresh=1;
 }
}
static const char*calc_rows[4]={"789/","456*","123-","0C+="};
static void app_calc(Window*w){
 int x=w->x+18,y=w->y+48;char num[16];
 rrect(back,x,y,w->w-36,52,10,0x0D1117);
 fmt_int(num,calc_value);
 text_big(back,num,x+w->w-36-s_len(num)*16-14,y+16,C_WHITE);
 if(calc_op){char o[2]={calc_op,0};text(back,o,x+12,y+20,C_MUTED);}
 for(int r=0;r<4;r++)for(int c=0;c<4;c++){
  int bx=x+c*68,by=y+66+r*56;
  char label[2]={calc_rows[r][c],0};
  int hov=(mouse_x>=bx&&mouse_x<bx+60&&mouse_y>=by&&mouse_y<by+48);
  rrect(back,bx,by,60,48,10,hov?blend(accent(),C_WHITE,40):0x2A323E);
  text_big_center(back,label,bx+30,by+16,C_WHITE);
 }
}
static void app_monitor(Window*w){
 int x=w->x+18,y=w->y+48;char line[96],num[16];
 text_bold(back,"Sistema",x,y,C_TEXT);y+=22;
 s_copy(line,"Grafite OS ",96);s_cat(line,OS_VERSION,96);s_cat(line," - x86 32 bit",96);
 text(back,line,x,y,C_MUTED);y+=18;
 fmt_int(num,W);s_copy(line,"Schermo ",96);s_cat(line,num,96);s_cat(line,"x",96);
 fmt_int(num,H);s_cat(line,num,96);text(back,line,x,y,C_MUTED);y+=18;
 fmt_uint(num,ram_kb/1024);s_copy(line,"RAM rilevata: ",96);s_cat(line,num,96);s_cat(line," MB",96);
 text(back,line,x,y,C_MUTED);y+=26;
 text_bold(back,"Memoria kernel",x,y,C_TEXT);y+=20;
 uint32_t used=kmalloc_used(),total=kmalloc_total();
 bar(x,y,w->w-36,total?(int)(used*100/total):0,accent());y+=20;
 fmt_uint(num,used/1024);s_copy(line,num,96);s_cat(line," KB usati su ",96);
 fmt_uint(num,total/1024);s_cat(line,num,96);s_cat(line," KB",96);
 text(back,line,x,y,C_MUTED);y+=26;
 text_bold(back,"Attivita'",x,y,C_TEXT);y+=20;
 fmt_uint(num,timer_seconds());s_copy(line,"Tempo di accensione: ",96);s_cat(line,num,96);s_cat(line," s",96);
 text(back,line,x,y,C_MUTED);y+=18;
 int open=0;for(int i=0;i<APP_COUNT;i++)if(wins[i].open)open++;
 fmt_int(num,open);s_copy(line,"App aperte: ",96);s_cat(line,num,96);
 text(back,line,x,y,C_MUTED);y+=26;
 text_bold(back,"Compatibilita' app",x,y,C_TEXT);y+=20;
 text(back,"Linux ELF: in arrivo (processi)",x,y,C_MUTED);y+=16;
 text(back,"Windows PE: in arrivo",x,y,C_MUTED);y+=16;
 text(back,"macOS Mach-O: in arrivo",x,y,C_MUTED);
}
static void button(int x,int y,int w,int h,const char*label,int hover){
 rrect(back,x,y,w,h,8,hover?blend(accent(),C_WHITE,40):accent());
 text_center(back,label,x+w/2,y+(h-8)/2,C_WHITE);
}

/* Centro Sicurezza difensivo: firewall, password, scansione file in
   memoria con esempi didattici di file travestiti (icona JPG, nome di
   sistema) messi in quarantena. Nessuna funzione offensiva. */
static int firewall_on=1;
static int scan_done=0;
static int password_score(void){
 int len=s_len(password),score=len*8,digit=0,upper=0,lower=0,sym=0;
 for(int i=0;i<len;i++){char c=password[i];
  if(c>='0'&&c<='9')digit=1;
  else if(c>='A'&&c<='Z')upper=1;
  else if(c>='a'&&c<='z')lower=1;
  else sym=1;}
 score+=(digit+upper+lower+sym)*12;
 if(len>=12)score+=16;
 return score>100?100:score;
}
static void run_scan(void){
 scan_done=1;
 serial_write("[sicurezza] scansione completata: 2 file sospetti in quarantena (esempi)\n");
}
static void app_security(Window*w){
 int x=w->x+18,y=w->y+48;char line[96],num[16];
 circle(back,x+16,y+14,16,firewall_on?0x34C759:0xFF453A);
 text_bold(back,"!",x+13,y+10,C_WHITE);
 text_bold(back,firewall_on?"Protezione attiva":"Attenzione: firewall spento",x+44,y+2,C_TEXT);
 text(back,"Centro Sicurezza difensivo di Grafite OS",x+44,y+20,C_MUTED);
 y+=48;
 text_bold(back,"Firewall",x,y,C_TEXT);
 text(back,firewall_on?"Attivo: connessioni in entrata bloccate":"Disattivo",x,y+18,firewall_on?C_MUTED:0xFF9F0A);
 int hov=(mouse_x>w->x+w->w-148&&mouse_x<w->x+w->w-18&&mouse_y>y&&mouse_y<y+34);
 button(w->x+w->w-148,y,130,34,firewall_on?"Disattiva":"Attiva",hov);
 y+=52;
 text_bold(back,"Password",x,y,C_TEXT);
 int sc=password_score();
 bar(x,y+20,220,sc,sc>=70?0x34C759:(sc>=40?0xF5C542:0xFF453A));
 fmt_int(num,sc);s_copy(line,sc>=70?"Forte (":(sc>=40?"Media (":"Debole ("),96);s_cat(line,num,96);s_cat(line,"/100)",96);
 text(back,line,x+232,y+22,C_MUTED);
 y+=52;
 text_bold(back,"Rete e porte",x,y,C_TEXT);
 text(back,"Nessun driver di rete, nessuna porta in ascolto",x,y+18,C_MUTED);
 y+=48;
 text_bold(back,"Scansione file",x,y,C_TEXT);
 int hov2=(mouse_x>w->x+w->w-168&&mouse_x<w->x+w->w-18&&mouse_y>y-6&&mouse_y<y+28);
 button(w->x+w->w-168,y-6,150,34,"Avvia scansione",hov2);
 y+=24;
 if(!scan_done){
  text(back,"Controlla nomi di sistema finti e icone travestite.",x,y,C_MUTED);
 }else{
  text(back,"Leggimi.txt, Roadmap.txt, kernel.bin: puliti",x,y,0x7EE787);y+=17;
  text(back,"Server.exe (icona JPG): SOSPETTO, in quarantena",x,y,0xFF9F0A);y+=17;
  text(back,"svchost.exe (nome di sistema): SOSPETTO, quarantena",x,y,0xFF9F0A);y+=17;
  text(back,"Esempi didattici: nessun file vero e' stato eseguito.",x,y,C_MUTED);
 }
}

/* Emulatore nativo: associazione per estensione e doppio click nel Finder.
   Core giocabile oggi: CHIP-8. Gli altri formati vengono riconosciuti e
   il core arriva passo passo (GB, NES, GBA, DS, 3DS): niente giochi finti. */
static char emu_rom[48]="Grafite.ch8";
static const char*emu_console="CHIP-8";
static int emu_supported=1;
static uint8_t chip_mem[4096],chip_v[16],chip_gfx[64*32],chip_keys[16];
static uint16_t chip_i=0,chip_pc=0x200,chip_stack[16];
static int chip_sp=0,chip_delay=0,chip_sound=0,emu_started=0;
static const uint8_t chip_rom[]={
 0x00,0xE0,0x60,0x05,0x61,0x05,0xA2,0x30,0xD0,0x15,0x64,0xFF,
 0x74,0xFF,0x34,0x00,0x12,0x0C,0xD0,0x15,0x70,0x01,0x30,0x3C,
 0x12,0x1C,0x60,0x00,0x71,0x01,0x31,0x1B,0x12,0x08,0x61,0x00,
 0x12,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
 0xF0,0x90,0x90,0x90,0xF0};
static const uint8_t chip_font[80]={
 0xF0,0x90,0x90,0x90,0xF0,0x20,0x60,0x20,0x20,0x70,0xF0,0x10,0xF0,0x80,0xF0,
 0xF0,0x10,0xF0,0x10,0xF0,0x90,0x90,0xF0,0x10,0x10,0xF0,0x80,0xF0,0x10,0xF0,
 0xF0,0x80,0xF0,0x90,0xF0,0xF0,0x10,0x20,0x40,0x40,0xF0,0x90,0xF0,0x90,0xF0,
 0xF0,0x90,0xF0,0x10,0xF0,0xF0,0x90,0xF0,0x90,0x90,0xE0,0x90,0xE0,0x90,0xE0,
 0xF0,0x80,0x80,0x80,0xF0,0xE0,0x90,0x90,0x90,0xE0,0xF0,0x80,0xF0,0x80,0xF0,
 0xF0,0x80,0xF0,0x80,0x80};
int s_ends(const char*s,const char*suf){
 int a=s_len(s),b=s_len(suf);if(b>a)return 0;
 for(int i=0;i<b;i++){char ca=s[a-b+i],cb=suf[i];
  if(ca>='A'&&ca<='Z')ca+=32;
  if(cb>='A'&&cb<='Z')cb+=32;
  if(ca!=cb)return 0;}
 return 1;
}
static void chip_reset(void){
 for(int i=0;i<4096;i++)chip_mem[i]=0;
 for(int i=0;i<80;i++)chip_mem[i]=chip_font[i];
 for(unsigned i=0;i<sizeof(chip_rom);i++)chip_mem[0x200+i]=chip_rom[i];
 for(int i=0;i<16;i++){chip_v[i]=0;chip_keys[i]=0;}
 for(int i=0;i<64*32;i++)chip_gfx[i]=0;
 chip_i=0;chip_pc=0x200;chip_sp=0;chip_delay=0;chip_sound=0;emu_started=1;
}
static void emu_open_rom(const char*name){
 s_copy(emu_rom,name,48);emu_supported=0;
 if(s_ends(name,".ch8")){emu_console="CHIP-8";emu_supported=1;chip_reset();}
 else if(s_ends(name,".gb")||s_ends(name,".gbc"))emu_console="Game Boy / Color";
 else if(s_ends(name,".gba"))emu_console="Game Boy Advance";
 else if(s_ends(name,".nds"))emu_console="Nintendo DS";
 else if(s_ends(name,".3ds")||s_ends(name,".cia"))emu_console="Nintendo 3DS";
 else if(s_ends(name,".nes"))emu_console="NES";
 else if(s_ends(name,".sfc")||s_ends(name,".smc"))emu_console="Super Nintendo";
 else if(s_ends(name,".iso")||s_ends(name,".cue"))emu_console="Disco console";
 else emu_console="Formato sconosciuto";
 serial_write("[emulatore] ");serial_write(emu_rom);serial_write(" -> ");
 serial_write(emu_console);serial_write(emu_supported?" (core attivo)\n":" (core in arrivo)\n");
 open_app(APP_EMU);
}
static void chip_step(void){
 uint16_t op=(chip_mem[chip_pc]<<8)|chip_mem[chip_pc+1];
 int x=(op>>8)&15,y=(op>>4)&15,n=op&15,nn=op&255,nnn=op&4095;
 chip_pc+=2;
 switch(op&0xF000){
  case 0x0000:
   if(op==0x00E0)for(int i=0;i<64*32;i++)chip_gfx[i]=0;
   else if(op==0x00EE&&chip_sp>0)chip_pc=chip_stack[--chip_sp];
   break;
  case 0x1000:chip_pc=nnn;break;
  case 0x2000:if(chip_sp<16)chip_stack[chip_sp++]=chip_pc;chip_pc=nnn;break;
  case 0x3000:if(chip_v[x]==nn)chip_pc+=2;break;
  case 0x4000:if(chip_v[x]!=nn)chip_pc+=2;break;
  case 0x5000:if(chip_v[x]==chip_v[y])chip_pc+=2;break;
  case 0x6000:chip_v[x]=nn;break;
  case 0x7000:chip_v[x]+=nn;break;
  case 0x8000:
   if(n==0)chip_v[x]=chip_v[y];
   else if(n==1)chip_v[x]|=chip_v[y];
   else if(n==2)chip_v[x]&=chip_v[y];
   else if(n==3)chip_v[x]^=chip_v[y];
   else if(n==4){int r=chip_v[x]+chip_v[y];chip_v[15]=r>255;chip_v[x]=r;}
   else if(n==5){chip_v[15]=chip_v[x]>=chip_v[y];chip_v[x]-=chip_v[y];}
   else if(n==6){chip_v[15]=chip_v[x]&1;chip_v[x]>>=1;}
   else if(n==7){chip_v[15]=chip_v[y]>=chip_v[x];chip_v[x]=chip_v[y]-chip_v[x];}
   else if(n==0xE){chip_v[15]=(chip_v[x]>>7)&1;chip_v[x]<<=1;}
   break;
  case 0x9000:if(chip_v[x]!=chip_v[y])chip_pc+=2;break;
  case 0xA000:chip_i=nnn;break;
  case 0xB000:chip_pc=nnn+chip_v[0];break;
  case 0xC000:chip_v[x]=(uint8_t)(timer_ticks()&nn);break;
  case 0xD000:{
   chip_v[15]=0;
   for(int row=0;row<n;row++){
    uint8_t bits=chip_mem[chip_i+row];
    for(int col=0;col<8;col++)if(bits&(0x80>>col)){
     int px=(chip_v[x]+col)%64,py=(chip_v[y]+row)%32;
     if(chip_gfx[py*64+px])chip_v[15]=1;
     chip_gfx[py*64+px]^=1;
    }
   }
   break;}
  case 0xE000:
   if(nn==0x9E&&chip_keys[chip_v[x]&15])chip_pc+=2;
   else if(nn==0xA1&&!chip_keys[chip_v[x]&15])chip_pc+=2;
   break;
  case 0xF000:
   if(nn==0x07)chip_v[x]=chip_delay;
   else if(nn==0x15)chip_delay=chip_v[x];
   else if(nn==0x18)chip_sound=chip_v[x];
   else if(nn==0x1E)chip_i+=chip_v[x];
   else if(nn==0x29)chip_i=(chip_v[x]&15)*5;
   else if(nn==0x33){chip_mem[chip_i]=chip_v[x]/100;chip_mem[chip_i+1]=(chip_v[x]/10)%10;chip_mem[chip_i+2]=chip_v[x]%10;}
   else if(nn==0x55)for(int i=0;i<=x;i++)chip_mem[chip_i+i]=chip_v[i];
   else if(nn==0x65)for(int i=0;i<=x;i++)chip_v[i]=chip_mem[chip_i+i];
   break;
 }
}
static void app_emu(Window*w){
 int x=w->x+18,y=w->y+48;char line[96];
 s_copy(line,emu_rom,96);s_cat(line,"  -  ",96);s_cat(line,emu_console,96);
 draw_file_icon(emu_rom,x,y-8,32);
 text_bold(back,line,x+42,y,C_TEXT);y+=32;
 if(emu_supported){
  if(!emu_started)chip_reset();
  for(int i=0;i<12;i++)chip_step();
  if(chip_delay>0)chip_delay--;
  if(chip_sound>0)chip_sound--;
  int sx=x+12,sy=y,scale=7;
  rrect(back,sx-8,sy-8,64*scale+16,32*scale+16,10,0x0D1117);
  for(int py=0;py<32;py++)for(int px=0;px<64;px++)
   if(chip_gfx[py*64+px])rect(back,sx+px*scale,sy+py*scale,scale-1,scale-1,0x7EE787);
  y+=32*scale+24;
  text(back,"Core CHIP-8 attivo. Tasti: 1234 QWER ASDF ZXCV",x,y,C_MUTED);
 }else{
  text(back,"Formato riconosciuto dal sistema.",x,y,C_TEXT);y+=22;
  text(back,"Il core di questa console non e' ancora pronto:",x,y,C_MUTED);y+=18;
  text(back,"arriva passo passo, senza giochi finti.",x,y,C_MUTED);y+=30;
  text_bold(back,"Ordine dei core",x,y,C_TEXT);y+=22;
  text(back,"CHIP-8 attivo  ->  Game Boy  ->  NES  ->  GBA",x,y,C_MUTED);y+=18;
  text(back,"->  Nintendo DS  ->  Nintendo 3DS",x,y,C_MUTED);y+=30;
  text(back,"Prova ora Grafite.ch8 in Download con doppio click.",x,y,0x7EE787);
 }
}
static void app_settings(Window*w){
 int x=w->x+18,y=w->y+48;
 text_bold(back,"Sfondo",x,y,C_TEXT);y+=22;
 for(int i=0;i<4;i++){
  int sx=x+i*96;
  rrect(back,sx,y,84,54,8,themes[i].top);
  circle_alpha(back,sx+62,y+16,22,themes[i].blob1,140);
  circle_alpha(back,sx+20,y+42,18,themes[i].blob2,140);
  if(i==theme_idx){hline(back,sx,y+58,84,accent());hline(back,sx,y+59,84,accent());}
  text_center(back,theme_names[i],sx+42,y+64,i==theme_idx?C_TEXT:C_MUTED);
 }
 y+=96;
 text_bold(back,"Utente",x,y,C_TEXT);y+=22;
 char line[96];s_copy(line,"Nome: ",96);s_cat(line,username,96);text(back,line,x,y,C_MUTED);y+=18;
 text(back,"Password: impostata nel setup",x,y,C_MUTED);y+=30;
 int hov=(mouse_x>x&&mouse_x<x+150&&mouse_y>y&&mouse_y<y+34);
 button(x,y,150,34,"Blocca schermo",hov);
 int hov2=(mouse_x>x+166&&mouse_x<x+316&&mouse_y>y&&mouse_y<y+34);
 button(x+166,y,150,34,"Info su Grafite",hov2);
 y+=50;
 text_bold(back,"Colore accento",x,y,C_TEXT);
 for(int i=0;i<5;i++){
  circle(back,x+12+i*44,y+32,12,accent_colors[i]);
  if(i==accent_idx)circle(back,x+12+i*44,y+32,4,C_WHITE);
 }
 text(back,"Tema",x+236,y+28,accent_idx<0?C_TEXT:C_MUTED);
}
static void app_info(Window*w){
 int cx=w->x+w->w/2,y=w->y+52;
 circle(back,cx,y+34,36,accent());
 text_big_center(back,"G",cx,y+26,C_WHITE);
 text_big_center(back,OS_NAME,cx,y+88,C_TEXT);
 text_center(back,OS_VERSION,cx,y+116,C_MUTED);
 char line[96],num[16];
 fmt_int(num,W);s_copy(line,"Schermo ",96);s_cat(line,num,96);s_cat(line,"x",96);
 fmt_int(num,H);s_cat(line,num,96);s_cat(line," - kernel x86 32 bit",96);
 text_center(back,line,cx,y+146,C_MUTED);
 text_center(back,"Niente pubblicita', account o tracciamento.",cx,y+168,C_MUTED);
 text_center(back,"App Linux / Windows / Mac:",cx,y+196,C_TEXT);
 text_center(back,"processi e caricatori in arrivo,",cx,y+212,C_MUTED);
 text_center(back,"un passo alla volta (ROADMAP.md).",cx,y+228,C_MUTED);
}
static void draw_app_content(int app,Window*w){
 switch(app){
  case APP_FINDER:app_finder(w);break;
  case APP_TERMINAL:app_terminal(w);break;
  case APP_NOTES:app_notes(w);break;
  case APP_CALC:app_calc(w);break;
  case APP_MONITOR:app_monitor(w);break;
  case APP_SECURITY:app_security(w);break;
  case APP_EMU:app_emu(w);break;
  case APP_SETTINGS:app_settings(w);break;
  case APP_INFO:app_info(w);break;
 }
}
static void draw_window(int app){
 Window*w=&wins[app]; if(!w->open||w->minimized)return;
 rect_alpha(back,w->x+7,w->y+9,w->w,w->h,C_BLACK,110);
 rrect(back,w->x,w->y,w->w,w->h,12,C_WIN);
 rrect(back,w->x,w->y,w->w,30,12,app==focused_app?C_TITLE:0x14181F);
 rect(back,w->x,w->y+18,w->w,12,app==focused_app?C_TITLE:0x14181F);
 hline(back,w->x,w->y+30,w->w,C_BORDER);
 circle(back,w->x+16,w->y+15,6,C_RED);
 circle(back,w->x+36,w->y+15,6,C_YELLOW);
 circle(back,w->x+56,w->y+15,6,C_GREEN);
 if(mouse_x>w->x+8&&mouse_x<w->x+64&&mouse_y>w->y+6&&mouse_y<w->y+24){
  text_center(back,"x",w->x+16,w->y+11,0x7A1F1A);
  text_center(back,"-",w->x+36,w->y+11,0x7A5A00);
  text_center(back,"+",w->x+56,w->y+11,0x14532D);
 }
 text_center(back,app_names[app],w->x+w->w/2,w->y+11,app==focused_app?C_TEXT:C_MUTED);
 draw_app_content(app,w);
}

/* ---------- desktop, barra menu, dock ---------- */
#define MENUBAR_H 28
#define DOCK_H 68
static int dock_geom(int*dx,int*dy,int*dw){
 int item=56;int dwv=APP_COUNT*item+16;
 *dx=W/2-dwv/2;*dy=H-DOCK_H-8;*dw=dwv;return item;
}
static int dock_icon_at(int mx,int my){
 int dx,dy,dw;int item=dock_geom(&dx,&dy,&dw);
 if(my<dy||my>dy+DOCK_H)return -1;
 for(int i=0;i<APP_COUNT;i++){int ix=dx+8+i*item;if(mx>=ix&&mx<ix+48)return i;}
 return -1;
}
static void draw_dock(void){
 int dx,dy,dw;int item=dock_geom(&dx,&dy,&dw);
 rect_alpha(back,dx,dy,dw,DOCK_H,0x11161D,205);
 rrect(back,dx,dy,dw,DOCK_H,16,blend(0x1B2027,C_WHITE,10));
 hline(back,dx+14,dy,dw-28,0x4A5564);
 int hov=dock_icon_at(mouse_x,mouse_y);
 for(int i=0;i<APP_COUNT;i++){
  int sz=(i==hov)?54:46;
  int ix=dx+8+i*item+(48-sz)/2;
  int iy=dy+8+(46-sz);
  rect_alpha(back,ix+3,iy+4,sz,sz,C_BLACK,90);
  rrect(back,ix,iy,sz,sz,12,app_colors[i]);
  rect_alpha(back,ix+5,iy+4,sz-10,10,C_WHITE,55);
  draw_app_icon(i,ix,iy,sz);
  if(wins[i].open)circle(back,dx+8+i*item+24,dy+DOCK_H-6,2,C_WHITE);
  if(i==hov){
   int tw=s_len(app_names[i])*8+16;
   rrect(back,dx+8+i*item+24-tw/2,dy-30,tw,22,6,0x11161D);
   text_center(back,app_names[i],dx+8+i*item+24,dy-23,C_WHITE);
  }
 }
}
static void draw_menubar(void){
 rect_alpha(back,0,0,W,MENUBAR_H,0x11161D,215);
 hline(back,0,MENUBAR_H,W,0x39434F);
 circle(back,18,14,8,accent());text_center(back,"G",18,10,C_WHITE);
 text_bold(back,OS_NAME,34,10,C_WHITE);
 const char*app=focused_app>=0?app_names[focused_app]:"Finder";
 text_bold(back,app,118,10,C_TEXT);
 text(back,"File    Modifica    Vista    Aiuto",118+s_len(app)*8+26,10,C_MUTED);
 char clk[16],dat[16];clock_string(clk,0);date_string(dat);
 char right[64];s_copy(right,username,64);s_cat(right,"   ",64);s_cat(right,dat,64);
 s_cat(right,"  ",64);s_cat(right,clk,64);
 text(back,right,W-s_len(right)*8-14,10,C_TEXT);
 if(menu_open){
  rrect(back,8,MENUBAR_H+4,220,104,10,0x1B2027);
  hline(back,8,MENUBAR_H+4,220,C_BORDER);
  text(back,"Info su Grafite OS",24,MENUBAR_H+18,C_TEXT);
  text(back,"Blocca schermo",24,MENUBAR_H+48,C_TEXT);
  text(back,"Riavvia...",24,MENUBAR_H+78,C_TEXT);
 }
}
static int dice_value=6;
static void roll_dice(void){
 dice_value=(int)(timer_ticks()%6)+1;
 serial_write("[widget] dado: ");char n[4];fmt_int(n,dice_value);serial_write(n);serial_write("\n");
}
static void draw_widget(void){
 int x=24,y=H-196;
 rect_alpha(back,x,y,154,96,C_BLACK,90);
 rrect(back,x,y,154,96,14,0x1B2027);
 text(back,"Widget dado",x+14,y+12,C_MUTED);
 char num[4];fmt_int(num,dice_value);
 rrect(back,x+14,y+32,44,44,10,accent());
 text_big_center(back,num,x+36,y+46,C_WHITE);
 text(back,"Clicca per",x+70,y+40,C_TEXT);
 text(back,"tirare",x+70,y+56,C_TEXT);
}
static void draw_desktop_icons(void){
 const char*names[2]={"Grafite HD","Documenti"};
 for(int i=0;i<2;i++){
  int x=W-96,y=48+i*92;
  rrect(back,x+14,y,44,36,8,i==0?0x9AA7B4:0x2E9BE6);
  rect_alpha(back,x+18,y+4,36,8,C_WHITE,60);
  text_center(back,names[i],x+36,y+44,C_WHITE);
 }
}
static void draw_desktop(void){
 memcpy(back,bg,W*H*4);
 draw_desktop_icons();
 draw_widget();
 for(int i=0;i<APP_COUNT;i++)draw_window(zorder[i]);
 draw_menubar();
 draw_dock();
 draw_cursor(mouse_x,mouse_y);
 flip();
}

/* ---------- setup e blocco ---------- */
static void draw_auth(void){
 memcpy(back,bg,W*H*4);
 rect_alpha(back,0,0,W,H,C_BLACK,120);
 int bw=440,bh=340,bx=W/2-bw/2,by=H/2-bh/2;
 rect_alpha(back,bx+8,by+10,bw,bh,C_BLACK,120);
 rrect(back,bx,by,bw,bh,16,C_WIN);
 circle(back,W/2,by+58,34,accent());
 text_big_center(back,"G",W/2,by+50,C_WHITE);
 text_big_center(back,OS_NAME,W/2,by+108,C_TEXT);
 if(os_state==0)
  text_center(back,setup_step==0?"Benvenuto: scegli il nome utente":"Scegli una password",W/2,by+140,C_MUTED);
 else{
  char line[64];s_copy(line,"Ciao, ",64);s_cat(line,username,64);
  text_center(back,line,W/2,by+140,C_MUTED);
 }
 int ix=bx+50,iy=by+168,iw=bw-100;
 rrect(back,ix,iy,iw,38,9,0x0D1117);
 hline(back,ix,iy,iw,accent());hline(back,ix,iy+37,iw,C_BORDER);
 char shown[64]="";
 if(os_state==2||(os_state==0&&setup_step==1)){
  for(int i=0;i<edit_len&&i<40;i++){shown[i]='*';shown[i+1]=0;}
 }else s_copy(shown,edit_buf,64);
 text(back,shown,ix+12,iy+15,C_TEXT);
 if((timer_ticks()/50)%2==0)rect(back,ix+12+s_len(shown)*8+2,iy+9,2,20,accent());
 if(auth_msg[0])text_center(back,auth_msg,W/2,iy+50,C_RED);
 int btnx=W/2-70,btny=by+bh-64;
 int hov=(mouse_x>btnx&&mouse_x<btnx+140&&mouse_y>btny&&mouse_y<btny+38);
 button(btnx,btny,140,38,os_state==2?"Accedi":(setup_step==0?"Avanti":"Fine"),hov);
 char clk[16];clock_string(clk,1);
 text_center(back,clk,W/2,by-42,C_WHITE);
 draw_cursor(mouse_x,mouse_y);
 flip();
}
static void auth_submit(void){
 auth_msg[0]=0;
 if(os_state==0&&setup_step==0){
  if(edit_len==0){s_copy(auth_msg,"Scrivi un nome utente",64);return;}
  s_copy(username,edit_buf,32);edit_len=0;edit_buf[0]=0;setup_step=1;
 }else if(os_state==0&&setup_step==1){
  s_copy(password,edit_buf,32);edit_len=0;edit_buf[0]=0;
  os_state=1;serial_write("[desktop] setup completato, benvenuto ");
  serial_write(username);serial_write("\n");
 }else if(os_state==2){
  if(s_eq(edit_buf,password)){edit_len=0;edit_buf[0]=0;os_state=1;serial_write("[desktop] sbloccato\n");}
  else{s_copy(auth_msg,"Password sbagliata, riprova",64);edit_len=0;edit_buf[0]=0;}
 }
}
static void lock_screen(void){
 os_state=2;edit_len=0;edit_buf[0]=0;auth_msg[0]=0;menu_open=0;
 serial_write("[desktop] schermo bloccato\n");
}
static void reboot(void){
 serial_write("[sistema] riavvio\n");
 uint8_t good=0x02;int t=100000;
 while(good&0x02&&t--)good=inb(0x64);
 outb(0x64,0xFE);
 for(;;)asm volatile("cli; hlt");
}

/* ---------- comandi terminale ---------- */
static void term_command(char*cmd){
 char line[96],num[16];
 if(s_eq(cmd,""))return;
 if(s_eq(cmd,"aiuto")){
  term_print("aiuto  info  app  apri <app>  data  echo <testo>");
  term_print("compat  sicurezza  scansione  firewall on/off");
  term_print("pulisci  blocca  riavvia");
 }else if(s_eq(cmd,"info")){
  s_copy(line,OS_NAME,96);s_cat(line," ",96);s_cat(line,OS_VERSION,96);
  s_cat(line," - kernel x86 32 bit",96);term_print(line);
  fmt_uint(num,ram_kb/1024);s_copy(line,"RAM: ",96);s_cat(line,num,96);s_cat(line," MB",96);term_print(line);
 }else if(s_eq(cmd,"app")){
  term_print("Finder Terminale Note Calcolatrice Monitor");
  term_print("Sicurezza Emulatore Impostazioni Info");
 }else if(s_starts(cmd,"apri ")){
  const char*name=cmd+5;int found=-1;
  for(int i=0;i<APP_COUNT;i++){
   /* confronto senza distinzione maiuscole/minuscole, semplice */
   const char*a=app_names[i];const char*b=name;int ok=1;
   while(*a&&*b){char ca=*a,cb=*b;if(ca>='A'&&ca<='Z')ca+=32;if(cb>='A'&&cb<='Z')cb+=32;if(ca!=cb){ok=0;break;}a++;b++;}
   if(ok&&!*a&&!*b)found=i;
  }
  if(found>=0){open_app(found);s_copy(line,"Apro ",96);s_cat(line,app_names[found],96);term_print(line);}
  else term_print("App non trovata. Scrivi 'app'.");
 }else if(s_eq(cmd,"data")){
  char d[16],c[16];date_string(d);clock_string(c,1);
  s_copy(line,d,96);s_cat(line,"  ",96);s_cat(line,c,96);term_print(line);
 }else if(s_starts(cmd,"echo ")){
  term_print(cmd+5);
 }else if(s_eq(cmd,"compat")){
  term_print("Compatibilita' app esterne (ROADMAP.md):");
  term_print("  Linux ELF    : dopo processi e filesystem");
  term_print("  Windows PE   : dopo il livello Win32");
  term_print("  macOS Mach-O : dopo il livello Darwin");
  term_print("  ARM64        : porting + emulazione");
 }else if(s_eq(cmd,"sicurezza")){
  open_app(APP_SECURITY);
  term_print(firewall_on?"Firewall attivo, nessuna porta in ascolto.":"Firewall DISATTIVO.");
  fmt_int(num,password_score());s_copy(line,"Password: ",96);s_cat(line,num,96);s_cat(line,"/100",96);term_print(line);
 }else if(s_eq(cmd,"scansione")){
  run_scan();
  term_print("Scansione completata: 3 file puliti,");
  term_print("2 esempi sospetti in quarantena (Server.exe, svchost.exe).");
 }else if(s_eq(cmd,"firewall on")||s_eq(cmd,"firewall off")||s_eq(cmd,"firewall")){
  if(s_eq(cmd,"firewall on"))firewall_on=1;
  else if(s_eq(cmd,"firewall off"))firewall_on=0;
  serial_write(firewall_on?"[sicurezza] firewall attivo\n":"[sicurezza] firewall disattivo\n");
  term_print(firewall_on?"Firewall attivo.":"Firewall disattivo.");
 }else if(s_eq(cmd,"dado")){
  roll_dice();fmt_int(num,dice_value);
  s_copy(line,"Dado: ",96);s_cat(line,num,96);term_print(line);
 }else if(s_eq(cmd,"download")){
  finder_folder=3;open_app(APP_FINDER);term_print("Finder: Download");
 }else if(s_eq(cmd,"applicazioni")){
  finder_folder=1;open_app(APP_FINDER);term_print("Finder: Applicazioni");
 }else if(s_eq(cmd,"pulisci")){
  term_count=0;
 }else if(s_eq(cmd,"blocca")){
  lock_screen();
 }else if(s_eq(cmd,"riavvia")){
  reboot();
 }else{
  s_copy(line,"Comando sconosciuto: ",96);s_cat(line,cmd,96);term_print(line);
 }
}

/* ---------- input ---------- */
static int prev_click=0;
static int drag_app=-1,drag_dx=0,drag_dy=0;

static void app_click(int app,int rx,int ry){
 Window*w=&wins[app];
 if(app==APP_FINDER){
  if(rx<150){
   int i=(ry-30-36+5)/34;
   if(ry>=30+31&&i>=0&&i<5)finder_folder=i;
  }else{
   int i=(ry-30-44)/32;
   if(ry>=30+44&&i>=0&&i<9&&finder_files[finder_folder][i]){
    if(finder_folder==1)open_app(i);
    else if(finder_folder==3){
     static int last_file=-1;static uint32_t last_tick=0;
     uint32_t now=timer_ticks();
     if(last_file==i&&now-last_tick<60){emu_open_rom(finder_files[finder_folder][i]);last_file=-1;}
     else{last_file=i;last_tick=now;}
    }
    else if(s_starts(finder_files[finder_folder][i],"Leggimi")||
            s_starts(finder_files[finder_folder][i],"Roadmap")||
            s_starts(finder_files[finder_folder][i],"Idee"))open_app(APP_NOTES);
    else if(s_starts(finder_files[finder_folder][i],"Terminale"))open_app(APP_TERMINAL);
   }
  }
 }else if(app==APP_CALC){
  int col=(rx-18)/68,row=(ry-114)/56;
  if(rx>=18&&col>=0&&col<4&&(rx-18)%68<60&&ry>=114&&row>=0&&row<4&&(ry-114)%56<48)
   calc_key(calc_rows[row][col]);
 }else if(app==APP_SECURITY){
  /* pulsante firewall: y contenuto 48+48, x a destra */
  if(ry>=96&&ry<130&&rx>=w->w-148&&rx<w->w-18){
   firewall_on=!firewall_on;
   serial_write(firewall_on?"[sicurezza] firewall attivo\n":"[sicurezza] firewall disattivo\n");
  }
  /* pulsante scansione */
  if(ry>=242&&ry<276&&rx>=w->w-168&&rx<w->w-18)run_scan();
 }else if(app==APP_SETTINGS){
  int y=48+22;
  if(ry>=y&&ry<y+54){
   int i=(rx-18)/96;
   if(rx>=18&&i>=0&&i<4&&(rx-18)%96<84){
    theme_idx=i;render_wallpaper();
    serial_write("[impostazioni] sfondo ");serial_write(theme_names[i]);serial_write("\n");
   }
  }
  int by=48+22+96+22+18+30;
  if(ry>=by&&ry<by+34){
   if(rx>=18&&rx<168)lock_screen();
   else if(rx>=184&&rx<334)open_app(APP_INFO);
  }
  if(ry>=by+62&&ry<by+98){
   int i=(rx-18)/44;
   if(rx>=18&&i>=0&&i<5&&(rx-18)%44<24)accent_idx=i;
   else if(rx>=246&&rx<286)accent_idx=-1;
  }
 }
 (void)w;
}
static void handle_click(int mx,int my){
 /* menu Grafite OS */
 if(menu_open){
  if(mx>=8&&mx<228&&my>=MENUBAR_H+4&&my<MENUBAR_H+108){
   menu_open=0;
   if(my<MENUBAR_H+38)open_app(APP_INFO);
   else if(my<MENUBAR_H+68)lock_screen();
   else reboot();
   return;
  }
  menu_open=0;
 }
 if(my<MENUBAR_H){
  if(mx<112)menu_open=1;
  else if(mx>W-220){/* orologio: niente */}
  return;
 }
 int di=dock_icon_at(mx,my);
 if(di>=0){
  if(wins[di].open&&!wins[di].minimized&&focused_app==di){wins[di].minimized=1;refocus();}
  else open_app(di);
  return;
 }
 for(int zi=APP_COUNT-1;zi>=0;zi--){
  int app=zorder[zi];Window*w=&wins[app];
  if(!w->open||w->minimized)continue;
  if(mx>=w->x&&mx<w->x+w->w&&my>=w->y&&my<w->y+w->h){
   bring_front(app);
   if(my<w->y+30){
    if(mx>=w->x+8&&mx<w->x+26){w->open=0;w->maximized=0;refocus();return;}
    if(mx>=w->x+28&&mx<w->x+46){w->minimized=1;refocus();return;}
    if(mx>=w->x+48&&mx<w->x+66){
     if(w->maximized){w->x=w->px;w->y=w->py;w->w=w->pw;w->h=w->ph;w->maximized=0;}
     else{w->px=w->x;w->py=w->y;w->pw=w->w;w->ph=w->h;
          w->x=8;w->y=MENUBAR_H+6;w->w=W-16;w->h=H-MENUBAR_H-DOCK_H-22;w->maximized=1;}
     return;
    }
    if(!w->maximized){drag_app=app;drag_dx=mx-w->x;drag_dy=my-w->y;}
   }else{
    app_click(app,mx-w->x,my-w->y);
   }
   return;
  }
 }
 /* widget dado */
 if(mx>=24&&mx<178&&my>=H-196&&my<H-100){roll_dice();return;}
 /* icone desktop */
 if(mx>=W-96&&mx<W-24){
  if(my>=48&&my<132){finder_folder=4;open_app(APP_FINDER);}
  else if(my>=140&&my<224){finder_folder=2;open_app(APP_FINDER);}
 }
}
static void handle_key_desktop(int c){
 if(c==KEY_ESC){lock_screen();return;}
 if(c==KEY_TAB){
  for(int i=APP_COUNT-1;i>=0;i--){int a=zorder[i];
   if(a!=focused_app&&wins[a].open&&!wins[a].minimized){open_app(a);break;}}
  return;
 }
 if(focused_app==APP_TERMINAL){
  if(c==KEY_ENTER){
   char line[96];s_copy(line,username,96);s_cat(line,"@grafite ~ % ",96);s_cat(line,term_input,96);
   term_print(line);term_command(term_input);term_len=0;term_input[0]=0;
  }else if(c==KEY_BACK){if(term_len>0)term_input[--term_len]=0;}
  else if(c>=32&&c<127&&term_len<60){term_input[term_len++]=c;term_input[term_len]=0;}
 }else if(focused_app==APP_CALC){
  if(c==KEY_ENTER)calc_key('=');
  else if(c==KEY_BACK)calc_key('C');
  else if(c>=32&&c<127)calc_key((char)c);
 }else if(focused_app==APP_EMU){
  const char*keys="1234qwerasdfzxcv";
  for(int i=0;i<16;i++)if(c==keys[i])chip_keys[i]=1;
 }else if(focused_app==APP_NOTES){
  if(c==KEY_BACK){if(note_len>0)note_text[--note_len]=0;}
  else if((c==KEY_ENTER||(c>=32&&c<127))&&note_len<1000){
   note_text[note_len++]=(c==KEY_ENTER?'\n':c);note_text[note_len]=0;
  }
 }
}
static void handle_key_auth(int c){
 if(c==KEY_ENTER){auth_submit();return;}
 if(c==KEY_BACK){if(edit_len>0)edit_buf[--edit_len]=0;return;}
 if(c>=32&&c<127&&edit_len<40){edit_buf[edit_len++]=c;edit_buf[edit_len]=0;}
}

/* ---------- main ---------- */
void kernel_main(uint32_t magic,multiboot_info_t*mb){
 init_serial();
 serial_write("\n[boot] Grafite OS alfa 0.1\n");
 init_gdt();serial_write("[boot] GDT ok\n");
 init_idt();serial_write("[boot] IDT ok\n");
 PIC_remap(0x20,0x28);
 init_kmalloc();
 init_timer(100);
 init_keyboard();
 asm volatile("sti");
 init_mouse();
 serial_write("[boot] timer/tastiera/mouse ok\n");

 if(magic!=0x2BADB002){serial_write("[boot] magic multiboot sbagliato\n");for(;;)asm volatile("hlt");}
 if(!(mb->flags&(1<<12))){serial_write("[boot] niente framebuffer\n");for(;;)asm volatile("hlt");}
 if(mb->flags&1)ram_kb=mb->mem_lower+mb->mem_upper;
 front=(uint32_t*)mb->framebuffer_addr_low;
 pitch_px=mb->framebuffer_pitch/4;
 W=mb->framebuffer_width;H=mb->framebuffer_height;
 serial_write("[boot] framebuffer ");serial_write_dec(W);serial_write("x");
 serial_write_dec(H);serial_write(" bpp=");serial_write_dec(mb->framebuffer_bpp);
 serial_write(" pitch=");serial_write_dec(mb->framebuffer_pitch);serial_write("\n");
 if(mb->framebuffer_bpp!=32){serial_write("[boot] serve framebuffer 32bpp\n");for(;;)asm volatile("hlt");}

 back=(uint32_t*)kmalloc(W*H*4);
 bg=(uint32_t*)kmalloc(W*H*4);
 if(!back||!bg){serial_write("[boot] memoria insufficiente\n");for(;;)asm volatile("hlt");}

 mouse_max_x=W-1;mouse_max_y=H-1;mouse_x=W/2;mouse_y=H/2;
 note_len=s_len(note_text);
 render_wallpaper();
 init_windows();
 term_init();
 serial_write("[boot] desktop pronto, setup iniziale\n");

 uint32_t next_frame=timer_ticks();
 for(;;){
  int c;
  while((c=keyboard_getchar())>=0){
   if(os_state==1)handle_key_desktop(c);else handle_key_auth(c);
  }
  int click=mouse_click;
  if(click&&!prev_click){
   if(os_state==1)handle_click(mouse_x,mouse_y);
   else{
    int bh=340,by=H/2-bh/2;
    int btnx=W/2-70,btny=by+bh-64;
    if(mouse_x>btnx&&mouse_x<btnx+140&&mouse_y>btny&&mouse_y<btny+38)auth_submit();
   }
  }
  if(!click)drag_app=-1;
  if(drag_app>=0&&click){
   Window*w=&wins[drag_app];
   w->x=mouse_x-drag_dx;w->y=mouse_y-drag_dy;
   if(w->y<MENUBAR_H+2)w->y=MENUBAR_H+2;
   if(w->x<-(w->w-80))w->x=-(w->w-80);
   if(w->x>W-80)w->x=W-80;
   if(w->y>H-DOCK_H-40)w->y=H-DOCK_H-40;
  }
  prev_click=click;

  if(os_state==1)draw_desktop();else draw_auth();

  next_frame+=2; /* ~50 fps con timer a 100 Hz */
  if((int32_t)(timer_ticks()-next_frame)>10)next_frame=timer_ticks();
  while((int32_t)(timer_ticks()-next_frame)<0)asm volatile("hlt");
 }
}
