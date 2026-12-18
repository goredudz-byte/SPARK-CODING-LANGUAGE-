// Fixed Linux x86-64 support, compiled once. No generated program source.
typedef unsigned long U;
static long sys(long no,long a,long b,long c){
    long out;
    __asm__ volatile("syscall":"=a"(out):"a"(no),"D"(a),"S"(b),"d"(c):"rcx","r11","memory");
    return out;
}
__attribute__((noreturn)) static void stop(int code){sys(60,code,0,0);__builtin_unreachable();}
#include "faults.h"
extern int sparks_main(void);
static int balance;
#ifdef HOSTED
int main(void){
#else
__asm__(".global _start\n_start:\n call rt_start\n");
void rt_start(void){
#endif
    seed_guard();
    int rc=sparks_main();
#ifdef AUDIT
    if(balance) {
        static const char msg[]="SGCC audit: outstanding mappings\n";
        sys(1,2,(long)msg,sizeof msg-1);
        rc=6;
    }
#endif
#ifdef HOSTED
    return rc;
#else
    stop(rc);
#endif
}
int rt_strlen(const char*s){int i=0;while(s[i])i++;return i;}
void rt_str(const char*s){
    long n=rt_strlen(s);
    while(n){long k=sys(1,1,(long)s,n);if(k==-4)continue;if(k<=0)stop(1);s+=k;n-=k;}
}
void rt_bool(_Bool v){rt_str(v?"true":"false");}
void rt_int(int x){
    char buf[14],*p=buf+13;*p=0;
    unsigned a=x<0?0u-(unsigned)x:(unsigned)x;
    do{*--p='0'+a%10;a/=10;}while(a);
    if(x<0)*--p='-';
    rt_str(p);
}
int rt_div(int x,int y){if(!y)stop(2);return (long)x/y;}
int rt_mod(int x,int y){if(!y)stop(2);return (long)x%y;}
int *rt_alloc(int n){
    if(n<0){SAY("Sparks: negative allocation length\n");plea_msg();stop(4);}
    register long flags __asm__("r10")=34;
    register long fd __asm__("r8")=-1;
    register long off __asm__("r9")=0;
    long p;
    __asm__ volatile("syscall":"=a"(p):"a"(9),"D"(0),"S"(8+4L*n),"d"(3),"r"(flags),"r"(fd),"r"(off):"rcx","r11","memory");
    if(p<=0){SAY("Sparks: memory mapping failed\n");plea_msg();stop(5);}
    ++balance;*(long*)p=n;return (int*)(p+8);
}
int rt_len(int*p){return p?((long*)p)[-1]:0;}
int rt_index(int*p,int i){if((unsigned)i>=(unsigned)rt_len(p)){SAY("Sparks: array index out of bounds\n");plea_msg();stop(3);}return i;}
void rt_drop(int*p){if(p){if(sys(11,(long)p-8,8+4L*rt_len(p),0))stop(4);--balance;}}

// Newly mapped pages are zeroed. Keep the old storage live during copy.
int *rt_copy(int *src,int n){
    int *dst=rt_alloc(n);
    int count=rt_len(src);
    if(count>n) count=n;
    for(int i=0;i<count;i++) dst[i]=src[i];
    return dst;
}

// Separate sections keep wide-number support out of small int-only programs.
static void digits64(unsigned long x,int neg){
    char b[22],*end=b+21;*end=0;
    do{*--end='0'+x%10;x/=10;}while(x);
    if(neg)*--end='-';
    rt_str(end);
}
void rt_signed64(long x){digits64(x<0?0UL-(unsigned long)x:(unsigned long)x,x<0);}
void rt_unsigned64(unsigned long x){digits64(x,0);}
long rt_quot(long x,long y){if(!y)stop(2);return y==-1?(long)(0UL-(unsigned long)x):x/y;}
long rt_rem(long x,long y){if(!y)stop(2);return y==-1?0:x%y;}
unsigned long rt_uquot(unsigned long x,unsigned long y){if(!y)stop(2);return x/y;}
unsigned long rt_urem(unsigned long x,unsigned long y){if(!y)stop(2);return x%y;}
