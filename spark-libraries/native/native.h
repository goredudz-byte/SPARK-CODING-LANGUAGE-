// One volatile GCC extended asm per block. Raw AT&T register names are
// escaped for GCC here. Clobbers describe effects across the whole block.
#include <ctype.h>
static gcc_jit_extended_asm *assembly(Node *n,const char *text){
    if(!*text)bad7(n,"Expected assembly instructions");
    gcc_jit_extended_asm *a=gcc_jit_block_add_extended_asm(bb,NULL,text);
    gcc_jit_extended_asm_set_volatile_flag(a,1);
    gcc_jit_extended_asm_add_clobber(a,"cc");
    gcc_jit_extended_asm_add_clobber(a,"memory");
    return a;
}
static void spasm_block(Node *n){
    size_t size=1;
    for(int i=0;i<n->n;i++)size+=10+6*strlen(n->list[i]->name);
    char *buf=xmalloc(size),*out=buf;
    for(int i=0;i<n->n;i++){
        Node *line=n->list[i];
        const unsigned char *s=(const unsigned char*)line->name;
        if(line->flag==2)continue;
        if(!*s)bad7(line,"Empty instruction");
        if(line->flag==1){
            int bytes=0;
            while(*s){
                if(isspace(*s)){s++;continue;}
                if(!isxdigit(s[0])||!isxdigit(s[1]))
                    bad7(line,"Expected pairs of hexadecimal digits");
                out+=sprintf(out,"%s0x%c%c",bytes++?",":".byte ",s[0],s[1]);
                s+=2;
            }
            if(!bytes)bad7(line,"Empty hex line");
        }else{
            while(*s){
                if(strchr("%{}|",*s))*out++='%';
                *out++=*s++;
            }
        }
        *out++='\n';
    }
    *out=0;
    gcc_jit_extended_asm *a=assembly(n,buf);
    for(int i=0;i<n->n;i++)if(n->list[i]->flag==2){
        char *reg=n->list[i]->name;
        if(!*reg||!strcmp(reg,"rsp")||!strcmp(reg,"esp")||!strcmp(reg,"sp"))
            bad7(n->list[i],"Invalid clobber");
        gcc_jit_extended_asm_add_clobber(a,reg);
    }
    free(buf);
}
// Tied input/output lets GCC choose a 32-bit register for a unary operation.
static R7 *inline_int(Node *n){
    if(n->n!=2||n->list[0]->kind!=N_STR)bad7(n,"Expected asm_i32(template, value)");
    char *s=n->list[0]->name;
    if(!strstr(s,"%0"))bad7(n,"Use %0 for the input/output register");
    for(char *p=s;*p;p++)if(*p=='%'&&*++p!='0')bad7(n,"Only %0 is allowed in asm_i32");
    R7 *in=freeze7(I,expect7(n->list[1],I));
    L7 *out=local7(I);
    gcc_jit_extended_asm *a=assembly(n,s);
    gcc_jit_extended_asm_add_output_operand(a,NULL,"=r",out);
    gcc_jit_extended_asm_add_input_operand(a,NULL,"0",in);
    return val(out);
}
