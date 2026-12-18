// Linux x86-64 runtime. Keep logging independent of stdio and allocation.
#define SAY(s) sys(1,2,(long)(s),sizeof(s)-1)
static const char plea[]="please sir! your machine is not this powerful or flexible! atleast give it realistic expectations!!\n";
static void plea_msg(void){SAY(plea);}

// No TLS exists at our freestanding entry point. GCC uses a process guard.
// The hosted entry point initializes the same symbol for Sparks objects.
unsigned long __stack_chk_guard;
static void seed_guard(void){
    long n;
    do { n=sys(318,(long)&__stack_chk_guard,sizeof __stack_chk_guard,0); } while(n==-4);
    if(n!=sizeof __stack_chk_guard){SAY("Sparks: stack guard initialization failed\n");stop(7);}
}
#ifndef HOSTED
__attribute__((noreturn)) void __stack_chk_fail(void){
    SAY("Sparks: stack corruption detected\n");
    stop(7);
}
#endif

// rt_sigaction uses the kernel ABI. Restore the default disposition on
// entry. Returning retries a synchronous fault with the original context.
struct action64 {
    void (*handler)(int,void*,void*);
    unsigned long flags;
    void (*restore)(void);
    unsigned long mask;
};
__attribute__((naked)) static void restore64(void){
    __asm__("mov $15,%rax\n syscall");
}
static void fault64(int sig,void *info,void *ctx){
    (void)ctx;
    int code=((int*)info)[2];
    if(code>0){
        SAY("Sparks: SIGSEGV (invalid memory access)\n");
        plea_msg();
    }else{
        // Preserve an externally sent signal without a bogus bounds report.
        sys(234,sys(39,0,0,0),sys(186,0,0,0),sig);
    }
}
static long action11(struct action64 *next,struct action64 *prev){
    register long size __asm__("r10")=8;
    long ret;
    __asm__ volatile("syscall":"=a"(ret):"a"(13),"D"(11),"S"(next),"d"(prev),"r"(size):"rcx","r11","memory");
    return ret;
}
void rt_watch(int unused){
    (void)unused;
    struct action64 old;
    if(action11(0,&old)||old.handler)return;
    struct action64 a={fault64,0x84000004UL,restore64,0};
    if(action11(&a,0))SAY("Sparks: could not install fault diagnostic\n");
}
