// SGCC SGR runtime adapted from SGCC 0.4
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#define sp_sleep(ms) usleep((ms)*1000)
static int sp_gw = 0, sp_gh = 0;
static unsigned char *sp_gpix = NULL;
static int sp_bits=32,sp_sx=1,sp_sy=1;
void sp_g_bits(int b){if(sp_gpix || (b!=8&&b!=16&&b!=32)){fputs("invalid pixel_bits (set before window)\n",stderr);exit(1);}sp_bits=b;}
void sp_g_scale(int x,int y){if(sp_gpix||x<1||y<1||x>8||y>8){fputs("invalid pixel_size (set before window)\n",stderr);exit(1);}sp_sx=x;sp_sy=y;}
static void sp_put(int i,unsigned c){if(sp_bits==8)sp_gpix[i]=((c>>16)&224)|((c>>11)&28)|((c>>6)&3);else if(sp_bits==16)((unsigned short*)sp_gpix)[i]=((c>>8)&63488)|((c>>5)&2016)|((c>>3)&31);else ((unsigned*)sp_gpix)[i]=c;}
static unsigned sp_get(int i){if(sp_bits==8){unsigned c=sp_gpix[i];return ((c>>5)*255/7<<16)|(((c>>2)&7)*255/7<<8)|((c&3)*85);}if(sp_bits==16){unsigned c=((unsigned short*)sp_gpix)[i];return ((c>>11)*255/31<<16)|(((c>>5)&63)*255/63<<8)|((c&31)*255/31);}return ((unsigned*)sp_gpix)[i];}
static _Thread_local unsigned sp_gcol = 0xFFFFFFu;
static int sp_gquit = 0, sp_gframes = 0, sp_gmx = 0, sp_gmy = 0, sp_gmdown = 0, sp_right=0;

void sp_g_need(void) {
    if (!sp_gpix) { fputs("Runtime error: open a window first, like:  window 640, 480, \"My game\"\n", stderr); exit(1); }
}
void sp_g_pixel(int x, int y) {
    sp_g_need();
    if ((unsigned)x < (unsigned)sp_gw && (unsigned)y < (unsigned)sp_gh) sp_put(y * sp_gw + x,sp_gcol);
}
void sp_g_hspan(int x0, int x1, int y) {
    if (y < 0 || y >= sp_gh) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= sp_gw) x1 = sp_gw - 1;
    for (int x = x0; x <= x1; x++) sp_put(y * sp_gw + x,sp_gcol);
}
void sp_g_rect(int x, int y, int w, int h) {
    sp_g_need();
    for (int j = 0; j < h; j++) sp_g_hspan(x, x + w - 1, y + j);
}
void sp_g_circle(int cx, int cy, int r) {
    sp_g_need();
    for (int dy = -r; dy <= r; dy++) {
        int dx = (int)(sqrt((double)(r * r - dy * dy)) + 0.5);
        sp_g_hspan(cx - dx, cx + dx, cy + dy);
    }
}
void sp_g_line(int x0, int y0, int x1, int y1) {
    sp_g_need();
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        sp_g_pixel(x0, y0);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
void sp_g_box(int x, int y, int w, int h) {
    sp_g_line(x, y, x + w - 1, y); sp_g_line(x, y + h - 1, x + w - 1, y + h - 1);
    sp_g_line(x, y, x, y + h - 1); sp_g_line(x + w - 1, y, x + w - 1, y + h - 1);
}
void sp_g_ring(int cx, int cy, int r) {
    sp_g_need();
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        sp_g_pixel(cx + x, cy + y); sp_g_pixel(cx + y, cy + x); sp_g_pixel(cx - y, cy + x); sp_g_pixel(cx - x, cy + y);
        sp_g_pixel(cx - x, cy - y); sp_g_pixel(cx - y, cy - x); sp_g_pixel(cx + y, cy - x); sp_g_pixel(cx + x, cy - y);
        y++;
        if (err < 0) err += 2 * y + 1; else { x--; err += 2 * (y - x) + 1; }
    }
}

/* classic 5x7 font, characters 32..126, one byte per column (bit 0 = top row) */
static const unsigned char sp_font[95][5] = {
{0,0,0,0,0},{0,0,0x5F,0,0},{0,7,0,7,0},{0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},
{0x23,0x13,8,0x64,0x62},{0x36,0x49,0x56,0x20,0x50},{0,8,7,3,0},{0,0x1C,0x22,0x41,0},{0,0x41,0x22,0x1C,0},
{0x2A,0x1C,0x7F,0x1C,0x2A},{8,8,0x3E,8,8},{0,0x80,0x70,0x30,0},{8,8,8,8,8},{0,0,0x60,0x60,0},
{0x20,0x10,8,4,2},{0x3E,0x51,0x49,0x45,0x3E},{0,0x42,0x7F,0x40,0},{0x72,0x49,0x49,0x49,0x46},{0x21,0x41,0x49,0x4D,0x33},
{0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x31},{0x41,0x21,0x11,9,7},{0x36,0x49,0x49,0x49,0x36},
{0x46,0x49,0x49,0x29,0x1E},{0,0,0x14,0,0},{0,0x40,0x34,0,0},{0,8,0x14,0x22,0x41},{0x14,0x14,0x14,0x14,0x14},
{0,0x41,0x22,0x14,8},{2,1,0x59,9,6},{0x3E,0x41,0x5D,0x59,0x4E},{0x7C,0x12,0x11,0x12,0x7C},{0x7F,0x49,0x49,0x49,0x36},
{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x41,0x3E},{0x7F,0x49,0x49,0x49,0x41},{0x7F,9,9,9,1},{0x3E,0x41,0x41,0x51,0x73},
{0x7F,8,8,8,0x7F},{0,0x41,0x7F,0x41,0},{0x20,0x40,0x41,0x3F,1},{0x7F,8,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
{0x7F,2,0x1C,2,0x7F},{0x7F,4,8,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},{0x7F,9,9,9,6},{0x3E,0x41,0x51,0x21,0x5E},
{0x7F,9,0x19,0x29,0x46},{0x26,0x49,0x49,0x49,0x32},{3,1,0x7F,1,3},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},
{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,8,0x14,0x63},{3,4,0x78,4,3},{0x61,0x59,0x49,0x4D,0x43},{0,0x7F,0x41,0x41,0x41},
{2,4,8,0x10,0x20},{0,0x41,0x41,0x41,0x7F},{4,2,1,2,4},{0x40,0x40,0x40,0x40,0x40},{0,3,7,8,0},
{0x20,0x54,0x54,0x78,0x40},{0x7F,0x28,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x28},{0x38,0x44,0x44,0x28,0x7F},{0x38,0x54,0x54,0x54,0x18},
{0,8,0x7E,9,2},{0x18,0xA4,0xA4,0x9C,0x78},{0x7F,8,4,4,0x78},{0,0x44,0x7D,0x40,0},{0x20,0x40,0x40,0x3D,0},
{0x7F,0x10,0x28,0x44,0},{0,0x41,0x7F,0x40,0},{0x7C,4,0x78,4,0x78},{0x7C,8,4,4,0x78},{0x38,0x44,0x44,0x44,0x38},
{0xFC,0x18,0x24,0x24,0x18},{0x18,0x24,0x24,0x18,0xFC},{0x7C,8,4,4,8},{0x48,0x54,0x54,0x54,0x24},{4,4,0x3F,0x44,0x24},
{0x3C,0x40,0x40,0x20,0x7C},{0x1C,0x20,0x40,0x20,0x1C},{0x3C,0x40,0x30,0x40,0x3C},{0x44,0x28,0x10,0x28,0x44},{0x4C,0x90,0x90,0x90,0x7C},
{0x44,0x64,0x54,0x4C,0x44},{0,8,0x36,0x41,0},{0,0,0x77,0,0},{0,0x41,0x36,8,0},{2,1,2,4,2}
};
void sp_g_text(int x, int y, const char *s, int scale) {
    sp_g_need();
    if (scale < 1) scale = 1;
    for (; *s; s++, x += 6 * scale) {
        unsigned char c = (unsigned char)*s;
        if (c < 32 || c > 126) c = '?';
        for (int col = 0; col < 5; col++)
            for (int row = 0; row < 8; row++)
                if (sp_font[c - 32][col] & (1 << row)) sp_g_rect(x + col * scale, y + row * scale, scale, scale);
    }
}
void sp_g_fonttext(int x,int y,const char *s,int size,const char *font){
 if(size<1||size>128){fputs("invalid font size\n",stderr);exit(1);}
 if(!strcmp(font,"builtin")){sp_g_text(x,y,s,(size+7)/8);return;}
 FILE *f=fopen(font,"rb");unsigned char h[4],glyph[32];
 if(!f||fread(h,1,4,f)!=4||h[0]!=0x36||h[1]!=4||h[3]<1||h[3]>32){if(f)fclose(f);fputs("expected PSF1 font\n",stderr);exit(1);}
 int k=(size+h[3]-1)/h[3];
 for(;*s;s++,x+=8*k){if(fseek(f,4+(unsigned char)*s*h[3],SEEK_SET)||fread(glyph,1,h[3],f)!=h[3]){fclose(f);exit(1);}for(int r=0;r<h[3];r++)for(int c=0;c<8;c++)if(glyph[r]&(128>>c))sp_g_rect(x+c*k,y+r*k,k,k);}
 fclose(f);
}
void sp_g_color(int r, int g, int b) {
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (b < 0) b = 0; if (b > 255) b = 255;
    sp_gcol = ((unsigned)r << 16) | ((unsigned)g << 8) | (unsigned)b;
}
void sp_g_color_name(const char *n) {
    static const struct { const char *name; int r, g, b; } t[] = {
        {"red",230,40,40},{"green",40,200,70},{"blue",50,90,230},{"yellow",250,220,40},{"orange",250,140,30},
        {"purple",150,70,210},{"pink",250,130,190},{"white",255,255,255},{"black",0,0,0},{"gray",128,128,128},
        {"cyan",40,210,230},{"brown",140,90,50} };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (!strcmp(n, t[i].name)) { sp_g_color(t[i].r, t[i].g, t[i].b); return; }
    fprintf(stderr, "Runtime error: I don't know the color \"%s\". Try red, green, blue, yellow, orange, purple, pink, white, black, gray, cyan or brown.\n", n);
    exit(1);
}
void sp_g_background(void) {
    sp_g_need();
    for (int i = 0; i < sp_gw * sp_gh; i++) sp_put(i,sp_gcol);
}

#ifdef SP_USE_SGR
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
static Display *sp_d; static Window sp_w; static GC sp_gc; static XImage *sp_im; static Atom sp_del;
void sp_g_backend_close(void){if(sp_im)XDestroyImage(sp_im);if(sp_d)XCloseDisplay(sp_d);}
void sp_g_backend_open(const char *title){
 sp_d=XOpenDisplay(NULL);if(!sp_d){fputs("SGR: no X display; use --headless\n",stderr);exit(1);}
 int sc=DefaultScreen(sp_d),w=sp_gw*sp_sx,h=sp_gh*sp_sy;
 if(w>8192||h>8192)exit(1);
 sp_w=XCreateSimpleWindow(sp_d,RootWindow(sp_d,sc),0,0,w,h,0,0,0);sp_gc=DefaultGC(sp_d,sc);
 XStoreName(sp_d,sp_w,title);sp_del=XInternAtom(sp_d,"WM_DELETE_WINDOW",False);XSetWMProtocols(sp_d,sp_w,&sp_del,1);
 XSelectInput(sp_d,sp_w,ExposureMask|StructureNotifyMask);XMapWindow(sp_d,sp_w);
 sp_im=XCreateImage(sp_d,DefaultVisual(sp_d,sc),DefaultDepth(sp_d,sc),ZPixmap,0,NULL,w,h,32,0);
 if(!sp_im||!(sp_im->data=calloc(h,sp_im->bytes_per_line)))exit(1);atexit(sp_g_backend_close);
}
static unsigned long sp_mask(unsigned v,unsigned long m){if(!m)return 0;int sh=0;while(!(m&1)){m>>=1;sh++;}return ((v*m+127)/255)<<sh;}
void sp_g_backend_present(void){
 for(int y=0;y<sp_gh;y++)for(int x=0;x<sp_gw;x++){unsigned c=sp_get(y*sp_gw+x);unsigned long p=sp_mask(c>>16,sp_im->red_mask)|sp_mask((c>>8)&255,sp_im->green_mask)|sp_mask(c&255,sp_im->blue_mask);for(int j=0;j<sp_sy;j++)for(int i=0;i<sp_sx;i++)XPutPixel(sp_im,x*sp_sx+i,y*sp_sy+j,p);}
 XPutImage(sp_d,sp_w,sp_gc,sp_im,0,0,0,0,sp_im->width,sp_im->height);XFlush(sp_d);
 while(XPending(sp_d)){XEvent e;XNextEvent(sp_d,&e);if(e.type==ClientMessage&&(Atom)e.xclient.data.l[0]==sp_del)sp_gquit=1;if(e.type==DestroyNotify)sp_gquit=1;}
 Window root,child;int rx,ry,x,y;unsigned mask;if(XQueryPointer(sp_d,sp_w,&root,&child,&rx,&ry,&x,&y,&mask)){sp_gmx=x/sp_sx;sp_gmy=y/sp_sy;sp_gmdown=!!(mask&Button1Mask);sp_right=!!(mask&Button3Mask);}
 sp_sleep(16);
}
int sp_g_key_down(const char *name){if(!sp_d)return 0;if(!strcmp(name,"MouseRight"))return sp_right;const char *n=name;if(!strcmp(n,"left"))n="Left";else if(!strcmp(n,"right"))n="Right";else if(!strcmp(n,"up"))n="Up";else if(!strcmp(n,"down"))n="Down";else if(!strcmp(n,"enter"))n="Return";else if(!strcmp(n,"esc"))n="Escape";KeyCode k=XKeysymToKeycode(sp_d,XStringToKeysym(n));char keys[32];XQueryKeymap(sp_d,keys);return k&&((keys[k/8]>>(k%8))&1);}
#else
/* ---- headless backend: no window; the last picture is saved as an image file ---- */
void sp_g_save(void) {
    const char *path = getenv("SP_SNAPSHOT");
    FILE *f = fopen(path ? path : "sparks_frame.ppm", "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", sp_gw, sp_gh);
    for (int i = 0; i < sp_gw * sp_gh; i++) { unsigned c = sp_get(i); fputc((c >> 16) & 255, f); fputc((c >> 8) & 255, f); fputc(c & 255, f); }
    fclose(f);
    fprintf(stderr, "(headless mode: no window was opened; the last picture was saved to %s)\n", path ? path : "sparks_frame.ppm");
}
void sp_g_backend_open(const char *title) { (void)title; atexit(sp_g_save); }
void sp_g_backend_present(void) {
    const char *n = getenv("SP_FRAMES");
    if (sp_gframes >= (n ? atoi(n) : 60)) sp_gquit = 1;
}
int sp_g_key_down(const char *name) { (void)name; sp_g_need(); return 0; }
#endif

void sp_g_window(int w, int h, const char *title) {
    if (w < 1 || h < 1 || w > 4000 || h > 4000) { fputs("Runtime error: window size must be between 1 and 4000\n", stderr); exit(1); }
    if (sp_gpix) { fputs("Runtime error: the window is already open\n", stderr); exit(1); }
    sp_gw = w; sp_gh = h;
    sp_gpix = calloc((size_t)w * h, (size_t)sp_bits/8);
    if (!sp_gpix) { fputs("Out of memory\n", stderr); exit(1); }
    sp_g_backend_open(title);
}
void sp_g_show(void) {
    sp_g_need();
    sp_gframes++;
    sp_g_backend_present();
}
int sp_g_is_open(void) { return sp_gpix != NULL && !sp_gquit; }
int sp_g_mouse_x(void) { return sp_gmx; }
int sp_g_mouse_y(void) { return sp_gmy; }
int sp_g_mouse_down(void) { return sp_gmdown; }
int sp_g_screen_w(void) { return sp_gw; }
int sp_g_screen_h(void) { return sp_gh; }
void sp_g_bg(int r,int g,int b){unsigned old=sp_gcol;sp_g_color(r,g,b);sp_g_background();sp_gcol=old;}
void sp_g_namedbg(const char*s){unsigned old=sp_gcol;sp_g_color_name(s);sp_g_background();sp_gcol=old;}
void sp_g_number(int x,int y,int n,int s){char t[16];snprintf(t,sizeof t,"%d",n);sp_g_text(x,y,t,s);}

#include <omp.h>
void sp_g_rows(void (*shader)(void*,int),void *ctx,int count){
    if(count<=0)return;
    unsigned ink=sp_gcol;
    int threads=omp_get_max_threads();
    if(threads>count)threads=count;
    if(threads>256)threads=256;
    #pragma omp parallel for schedule(dynamic,4) num_threads(threads) if(threads>1 && !omp_in_parallel())
    for(int i=0;i<count;i++){
        unsigned old=sp_gcol;
        sp_gcol=ink;
        shader(ctx,i);
        sp_gcol=old;
    }
}
