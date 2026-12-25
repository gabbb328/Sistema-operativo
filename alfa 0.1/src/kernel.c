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
static uint32_t accent(void){return themes[theme_idx].accent;}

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
enum{APP_FINDER=0,APP_TERMINAL,APP_NOTES,APP_MONITOR,APP_SECURITY,APP_SETTINGS,APP_INFO,APP_COUNT};
static const char*app_names[APP_COUNT]={"Finder","Terminale","Note","Monitor","Sicurezza","Impostazioni","Info"};
static const char*app_glyph[APP_COUNT]={"F",">_","N","M","!","S","i"};
static const uint32_t app_colors[APP_COUNT]={0x2E9BE6,0x22272E,0xF5C542,0x34C759,0xFF453A,0x8E8E93,0x5E5CE6};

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
 wins[APP_MONITOR]=(Window){560,84,400,330,0,0,0,0,0,0,0};
 wins[APP_SECURITY]=(Window){252,84,520,392,0,0,0,0,0,0,0};
 wins[APP_SETTINGS]=(Window){300,120,440,360,0,0,0,0,0,0,0};
 wins[APP_INFO]=(Window){330,130,380,330,0,0,0,0,0,0,0};
 bring_front(APP_TERMINAL);
}

/* Finder: filesystem in memoria, primo passo verso un vero filesystem. */
static int finder_folder=0;
static const char*finder_side[5]={"Recenti","Applicazioni","Documenti","Download","Sistema"};
static const char*finder_files[5][7]={
 {"Leggimi.txt","Roadmap.txt","Grafite OS alfa 0.1","Terminale",0,0,0},
 {"Finder","Terminale","Note","Monitor","Sicurezza","Impostazioni","Info"},
 {"Leggimi.txt","Roadmap.txt","Idee.txt",0,0,0,0},
 {"(vuoto)",0,0,0,0,0,0},
 {"kernel.bin","driver: tastiera PS/2","driver: mouse PS/2","driver: framebuffer","firewall: attivo","compatibilita': in arrivo",0},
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
 for(int i=0;i<7&&finder_files[finder_folder][i];i++){
  int iy=y+44+i*38;
  rrect(back,x+170,iy,34,28,6,finder_folder==1?app_colors[i]:0x3A4656);
  text_center(back,finder_folder==1?app_glyph[i]:"",x+187,iy+10,C_WHITE);
  text(back,finder_files[finder_folder][i],x+216,iy+10,C_TEXT);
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
 text_center(back,"Desktop stile macOS, OS da zero.",cx,y+168,C_MUTED);
 text_center(back,"App Linux / Windows / Mac:",cx,y+196,C_TEXT);
 text_center(back,"processi e caricatori in arrivo,",cx,y+212,C_MUTED);
 text_center(back,"un passo alla volta (ROADMAP.md).",cx,y+228,C_MUTED);
}
static void draw_app_content(int app,Window*w){
 switch(app){
  case APP_FINDER:app_finder(w);break;
  case APP_TERMINAL:app_terminal(w);break;
  case APP_NOTES:app_notes(w);break;
  case APP_MONITOR:app_monitor(w);break;
  case APP_SECURITY:app_security(w);break;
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
  if(s_len(app_glyph[i])>1)text_center(back,app_glyph[i],ix+sz/2,iy+sz/2-4,C_WHITE);
  else text_big_center(back,app_glyph[i],ix+sz/2,iy+sz/2-8,C_WHITE);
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
  term_print("Finder Terminale Note Monitor Sicurezza Impostazioni Info");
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
   int i=(ry-30-44)/38;
   if(ry>=30+44&&i>=0&&i<7&&finder_files[finder_folder][i]){
    if(finder_folder==1)open_app(i);
    else if(s_starts(finder_files[finder_folder][i],"Leggimi")||
            s_starts(finder_files[finder_folder][i],"Roadmap")||
            s_starts(finder_files[finder_folder][i],"Idee"))open_app(APP_NOTES);
    else if(s_starts(finder_files[finder_folder][i],"Terminale"))open_app(APP_TERMINAL);
   }
  }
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
