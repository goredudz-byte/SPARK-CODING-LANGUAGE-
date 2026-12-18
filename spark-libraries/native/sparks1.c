// SGCC 0.12.0. Parse Sparks into GCC JIT recording objects, AOT output only.
#define SGCC_NATIVE 1
#include "parser.h"
#include <libgccjit.h>
typedef gcc_jit_context J;
typedef gcc_jit_block Block7;
typedef gcc_jit_function Fn7;
typedef gcc_jit_lvalue L7;
typedef gcc_jit_rvalue R7;
typedef gcc_jit_type T7;
typedef gcc_jit_param P7;
enum { I=1,B,S,V,ARR,RAW,I8,U8,I16,U16,U32,I64,U64,RECORD,PTR=128 };
typedef struct {R7*r;int t;} Value7;
typedef struct {char *name;L7*l;int t,mut,owns;} Local7;
static Local7 slots7[2048];
static int watch_faults;
static int live7,base7,ret7,entry7;
static J *j;
static T7 *types7[PTR*2];
static Block7 *bb,*next7,*end7;
static Fn7 *fn7,**defs7,*output7[5],*new7,*copy7,*del7,*index7,*length7,*strlen7,*div7,*mod7;
static Node *unit7;
#define val(l) gcc_jit_lvalue_as_rvalue(l)
#define assign(l,v) gcc_jit_block_add_assignment(bb,NULL,l,v)
#define eval7(r) gcc_jit_block_add_eval(bb,NULL,r)
#define call1(f,x) gcc_jit_context_new_call(j,NULL,f,1,(R7*[]){x})
#define call2(f,x,y) gcc_jit_context_new_call(j,NULL,f,2,(R7*[]){x,y})
#define lit7(s) gcc_jit_context_new_string_literal(j,s)
#define num7(x) gcc_jit_context_new_rvalue_from_int(j,types7[I],x)
#define block7() gcc_jit_function_new_block(fn7,NULL)
#define jump7(dst) gcc_jit_block_end_with_jump(bb,NULL,dst)
#define branch7(test,a,b) gcc_jit_block_end_with_conditional(bb,NULL,test,a,b)
#define local7(t) gcc_jit_function_new_local(fn7,NULL,types7[t],"tmp")
static void bad7(Node*n,const char*m){error_at(&n->tok,NULL,"%s",m);exit(1);}
#include "types11.h"
static void same7(Node*n,int t,int u){if(t!=u)bad7(n,"Type mismatch");}
static Local7 *get7(Node*n){
    for(int i=live7-1;i>=0;i--)if(!strcmp(slots7[i].name,n->name))return slots7+i;
    bad7(n,"Unknown variable");return NULL;
}
static L7 *bind7(Node*n,int t,R7*v,int wr,int own){
    if(t==V||live7>=2048)bad7(n,"Invalid binding");
    for(int i=0;i<live7;i++)if(!strcmp(slots7[i].name,n->name))bad7(n,"Repeated name");
    L7*l=gcc_jit_function_new_local(fn7,NULL,types7[t],n->name);
    slots7[live7++]=(Local7){n->name,l,t,wr,own};assign(l,v);return l;
}
static void cleanup7(int base){
    for(int i=live7-1;i>=base;i--)if(slots7[i].owns)eval7(call1(del7,val(slots7[i].l)));
}
static Fn7 *import7(const char*name,int t,int a,int b){
    P7*p[2]={gcc_jit_context_new_param(j,NULL,types7[a],"a"),NULL};
    if(b)p[1]=gcc_jit_context_new_param(j,NULL,types7[b],"b");
    return gcc_jit_context_new_function(j,NULL,GCC_JIT_FUNCTION_IMPORTED,types7[t],name,b?2:1,p,0);
}
static Value7 expr7(Node*);
static R7 *expect7(Node*n,int t){Value7 v=expr7(n);same7(n,t,v.t);return v.r;}
static R7 *freeze7(int t,R7*r){L7*l=local7(t);assign(l,r);return val(l);}
#include "gfx.h"
#include "native.h"
static L7 *item7(Node*n,int wr,int *type){
    *type=I;
    if(n->a->kind!=N_IDENT)bad7(n,"Expected named array");
    Local7*s=get7(n->a);
    if(s->t==RAW||s->t>=PTR)watch_faults=1;
    if(s->t>=PTR){
        *type=s->t-PTR;
        R7 *idx=freeze7(I,expect7(n->b,I));
        return gcc_jit_context_new_array_access(j,NULL,val(s->l),idx);
    }
    if(s->t!=ARR&&s->t!=RAW)bad7(n,"Indexing requires array or pointer");
    if(wr&&!s->mut&&s->t!=RAW)bad7(n,"Cannot write a borrowed or immutable array");
    R7*i=expect7(n->b,I);
    if(s->t==ARR)i=call2(index7,val(s->l),i);
    i=freeze7(I,i);
    return gcc_jit_context_new_array_access(j,NULL,val(s->l),i);
}
static L7 *field_place(Node*n,int *type){
    int t;L7 *base;
    if(n->a->kind==N_IDENT){
        Local7 *v=get7(n->a);
        if(v->t>=PTR){watch_faults=1;
            t=v->t-PTR;
            int k=field_id(n,t);*type=records[t].member[k];
            return gcc_jit_rvalue_dereference_field(val(v->l),NULL,records[t].field[k]);
        }
        if(!v->mut)bad7(n,"Field assignment needs mut");
        base=v->l;t=v->t;
    }else if(n->a->kind==N_FIELD)base=field_place(n->a,&t);
    else if(n->a->kind==N_INDEX)base=item7(n->a,1,&t);
    else {bad7(n,"Expected a writable struct");return NULL;}
    if(t>=PTR){t-=PTR;base=gcc_jit_rvalue_dereference(val(base),NULL);}
    int k=field_id(n,t);*type=records[t].member[k];
    return gcc_jit_lvalue_access_field(base,NULL,records[t].field[k]);
}
static int fresh7(Node*n){return n->kind==N_ARRAY||(n->kind==N_CALL&&(!strcmp(n->name,"alloc")||!strcmp(n->name,"clone")||!strcmp(n->name,"resized")));}
static R7 *alloc7(Node*n){
    if(n->kind==N_CALL && strcmp(n->name,"alloc") && strcmp(n->name,"raw_alloc")){
        int clone=!strcmp(n->name,"clone");
        if(n->n!=(clone?1:2))bad7(n,"Expected clone(array) or resized(array, size)");
        R7 *src=freeze7(ARR,expect7(n->list[0],ARR));
        R7 *size=clone?call1(length7,src):expect7(n->list[1],I);
        return freeze7(ARR,call2(copy7,src,size));
    }
    if(n->kind==N_CALL && n->n!=1)bad7(n,"Expected array length");
    R7*len=n->kind==N_ARRAY?num7(n->n):expect7(n->list[0],I);
    R7*p=freeze7(ARR,call1(new7,len));
    if(n->kind==N_ARRAY)for(int i=0;i<n->n;i++){
        R7*v=expect7(n->list[i],I);
        assign(gcc_jit_context_new_array_access(j,NULL,p,num7(i)),v);
    }
    return p;
}
static R7 *arith7(Node*n,R7*a,R7*b,int t){
    if(!integer(t))bad7(n,"Expected integer operands");
    if(t!=I&&(n->op==T_SLASH||n->op==T_SLASHEQ||n->op==T_PERCENT)){
        int u=unsign(t),wide=u?U64:I64;
        Fn7 *fn=n->op==T_PERCENT?remfn[u]:quot[u];
        return convert(call2(fn,convert(a,t,wide),convert(b,t,wide)),wide,t);
    }
    enum gcc_jit_binary_op op;
    switch(n->op){
    case T_PLUS:case T_PLUSEQ:op=GCC_JIT_BINARY_OP_PLUS;break;
    case T_MINUS:case T_MINUSEQ:op=GCC_JIT_BINARY_OP_MINUS;break;
    case T_STAR:case T_STAREQ:op=GCC_JIT_BINARY_OP_MULT;break;
    case T_SLASH:case T_SLASHEQ:return call2(div7,a,b);
    case T_PERCENT:return call2(mod7,a,b);
    default:bad7(n,"Unsupported operation");return NULL;
    }
    return gcc_jit_context_new_binary_op(j,NULL,op,types7[t],a,b);
}
#include "rows.h"
static Value7 expr7(Node*n){
#define VALUE7(t,x) return (Value7){x,t}
    switch(n->kind){
    case N_INT:
        if(n->ival>2147483647LL)VALUE7(I64,gcc_jit_context_new_rvalue_from_long(j,types7[I64],n->ival));
        VALUE7(I,num7(n->ival));
    case N_BOOL:VALUE7(B,gcc_jit_context_new_rvalue_from_int(j,types7[B],n->ival));
    case N_STR:VALUE7(S,lit7(n->name));
    case N_IDENT:{Local7*s=get7(n);VALUE7(s->t,val(s->l));}
    case N_INDEX:{int t;L7*l=item7(n,0,&t);VALUE7(t,val(l));}
    case N_STRUCTLIT:{
        int t=lookup_type(n->name);
        if(t<RECORD||n->n!=records[t].decl->n)bad7(n,"Expected one initializer per struct field");
        L7 *obj=local7(t);
        int seen[MAX_FIELDS]={0};
        for(int i=0;i<n->n;i++){
            Node *f=n->list[i];int k=field_id(f,t);
            if(seen[k]++)bad7(f,"Duplicate initializer");
            R7 *v=expect7(f->a,records[t].member[k]);
            assign(gcc_jit_lvalue_access_field(obj,NULL,records[t].field[k]),v);
        }
        VALUE7(t,val(obj));
    }
    case N_FIELD:{
        Value7 x=expr7(n->a);
        if(x.t>=PTR)watch_faults=1;
        int t=x.t>=PTR?x.t-PTR:x.t;
        int k=field_id(n,t);
        gcc_jit_field *f=records[t].field[k];
        R7 *v=x.t>=PTR?val(gcc_jit_rvalue_dereference_field(x.r,NULL,f)):gcc_jit_rvalue_access_field(x.r,NULL,f);
        VALUE7(records[t].member[k],v);
    }
    case N_UNARY:{
        Value7 x=expr7(n->a);int t=x.t;R7*a=x.r;
        if(n->op==T_NOT?t!=B:!integer(t))bad7(n,"Invalid unary operand");
        VALUE7(t,gcc_jit_context_new_unary_op(j,NULL,t==B?GCC_JIT_UNARY_OP_LOGICAL_NEGATE:GCC_JIT_UNARY_OP_MINUS,types7[t],a));
    }
    case N_BINARY:{
        Value7 a=expr7(n->a);
        if(!integer(a.t)&&a.t!=B)bad7(n,"Expected integer or boolean");
        a.r=freeze7(a.t,a.r);
        if(n->op==T_AND||n->op==T_OR){
            same7(n,a.t,B);L7*l=local7(B);assign(l,a.r);
            Block7 *rhs=block7(),*exitb=block7();
            if(n->op==T_AND)branch7(a.r,rhs,exitb);else branch7(a.r,exitb,rhs);
            bb=rhs;R7*b=expect7(n->b,B);assign(l,b);jump7(exitb);bb=exitb;
            VALUE7(B,val(l));
        }
        R7*b=expect7(n->b,a.t);
        if(a.t==B&&n->op!=T_EQ&&n->op!=T_NE)bad7(n,"Expected integers");
        if(n->op>=T_EQ&&n->op<=T_GE){
            enum gcc_jit_comparison ops[]={GCC_JIT_COMPARISON_EQ,GCC_JIT_COMPARISON_NE,GCC_JIT_COMPARISON_LT,GCC_JIT_COMPARISON_LE,GCC_JIT_COMPARISON_GT,GCC_JIT_COMPARISON_GE};
            VALUE7(B,gcc_jit_context_new_comparison(j,NULL,ops[n->op-T_EQ],a.r,b));
        }
        VALUE7(a.t,arith7(n,a.r,b,a.t));
    }
    case N_CALL:{
        if(!strcmp(n->name,"parallel_rows"))VALUE7(V,rows12(n));
        int target=width(n->name);
        if(target){
            if(n->n!=1)bad7(n,"Cast requires one integer");
            Value7 x=expr7(n->list[0]);
            if(!integer(x.t))bad7(n,"Expected integer");
            VALUE7(target,convert(x.r,x.t,target));
        }
        if(!strcmp(n->name,"addr")){
            if(n->n!=1||n->list[0]->kind!=N_IDENT)bad7(n,"addr needs a mutable variable");
            Local7 *v=get7(n->list[0]);
            if(!v->mut)bad7(n,"addr needs mut");
            int t=pointer_to(n,v->t);
            VALUE7(t,gcc_jit_lvalue_get_address(v->l,NULL));
        }
        if(!strcmp(n->name,"asm_i32"))VALUE7(I,inline_int(n));
        for(Gfx*g=commands;g->word;g++)if(g->result!=V&&!strcmp(g->word,n->name))return graphics8(n);
        if(!strcmp(n->name,"raw_alloc"))VALUE7(RAW,alloc7(n));
        if(!strcmp(n->name,"len")&&n->n==1){
            Value7 a=expr7(n->list[0]);
            if(a.t!=ARR&&a.t!=RAW&&a.t!=S)bad7(n,"Expected array or str");
            VALUE7(I,call1(a.t==S?strlen7:length7,a.r));
        }
        for(int i=0;i<unit7->n;i++){
            Node*f=unit7->list[i];if(strcmp(f->name,n->name))continue;
            if(f->n!=n->n||i==entry7)bad7(n,"Invalid call");
            R7**av=xmalloc(sizeof *av*(n->n+1));
            for(int k=0;k<n->n;k++){
                int t=type7(f->list[k],I);
                av[k]=freeze7(t,expect7(n->list[k],t));
            }
            R7*r=gcc_jit_context_new_call(j,NULL,defs7[i],n->n,av);free(av);
            VALUE7(type7(f,I),r);
        }
        bad7(n,"Unknown function or unbound allocation");break;
    }
    default:bad7(n,"Unsupported expression");
    }
    exit(1);
}
static void stmt7(Node*n){
    int saved=live7;
    switch(n->kind){
    case N_SPASM:watch_faults=1;spasm_block(n);break;
    case N_GFX:eval7(graphics8(n).r);break;
    case N_BLOCK:
        for(int i=0;i<n->n&&bb;i++)stmt7(n->list[i]);
        if(bb)cleanup7(saved);
        live7=saved;break;
    case N_LET:{
        int own=fresh7(n->a);
        Value7 v=own?(Value7){alloc7(n->a),ARR}:expr7(n->a);
        if(!own&&v.t==ARR)bad7(n,"Use a borrowed parameter or a raw handle");
        same7(n,type7(n,v.t),v.t);bind7(n,v.t,v.r,n->flag==1,own);break;
    }
    case N_RELEASE:{
        Local7*s=get7(n);
        if(s->t==S&&s->mut){assign(s->l,lit7(""));break;}
        if(!s->owns&&s->t!=RAW)bad7(n,"Cannot release borrowed value");
        eval7(call1(del7,val(s->l)));assign(s->l,gcc_jit_context_null(j,types7[ARR]));break;
    }
    case N_ASSIGN:{
        L7*l;int t=I;
        if(n->a->kind==N_INDEX)l=item7(n->a,1,&t);
        else if(n->a->kind==N_FIELD)l=field_place(n->a,&t);
        else{
            if(n->a->kind!=N_IDENT)bad7(n,"Expected variable");
            Local7*s=get7(n->a);l=s->l;t=s->t;
            if(!s->mut)bad7(n,"Assignment needs mut");
            if(s->owns){
                if(!fresh7(n->b)||n->op!=T_ASSIGN)bad7(n,"Expected fresh array");
                R7*v=alloc7(n->b);eval7(call1(del7,val(l)));assign(l,v);break;
            }
        }
        R7*v=expect7(n->b,t);
        if(n->op!=T_ASSIGN){v=arith7(n,val(l),v,t);}
        assign(l,v);break;
    }
    case N_PRINT:
        for(int i=0;i<n->n;i++){
            if(i)eval7(call1(output7[S],lit7(" ")));
            Value7 v=expr7(n->list[i]);if(integer(v.t)&&v.t!=I){
                int u=unsign(v.t);
                eval7(call1(u?print_unsigned:print_signed,convert(v.r,v.t,u?U64:I64)));
                continue;
            }
            if(v.t<I||v.t>S)bad7(n,"Cannot print this type");
            eval7(call1(output7[v.t],v.r));
        }
        eval7(call1(output7[S],lit7("\n")));break;
    case N_IF:{
        R7*v=expect7(n->a,B);Block7 *yes=block7(),*no=block7();
        branch7(v,yes,no);bb=yes;stmt7(n->b);yes=bb;
        bb=no;if(n->c)stmt7(n->c);
        if(yes&&bb){Block7*join=block7();jump7(join);bb=yes;jump7(join);bb=join;}
        else if(yes)bb=yes;
        break;
    }
    case N_LOOP:case N_FOR:{
        Block7*on=next7,*oe=end7,*test=block7(),*body=block7();
        int ob=base7;base7=live7;
        end7=block7();next7=test;
        L7*counter=NULL;R7*limit=NULL;
        if(n->kind==N_FOR){
            R7*start=freeze7(I,expect7(n->a,I));limit=freeze7(I,expect7(n->b,I));
            counter=bind7(n,I,start,0,0);next7=block7();
        }
        jump7(test);bb=test;
        if(counter)branch7(gcc_jit_context_new_comparison(j,NULL,GCC_JIT_COMPARISON_LT,val(counter),limit),body,end7);
        else if(n->a){R7*v=expect7(n->a,B);branch7(v,body,end7);}
        else jump7(body);
        bb=body;stmt7(counter?n->c:n->b);
        if(bb)jump7(next7);
        if(counter){
            bb=next7;gcc_jit_block_add_assignment_op(bb,NULL,counter,GCC_JIT_BINARY_OP_PLUS,num7(1));jump7(test);
        }
        bb=end7;next7=on;end7=oe;base7=ob;live7=saved;break;
    }
    case N_BREAK:case N_CONTINUE:
        if(!end7)bad7(n,"Outside a loop");
        cleanup7(base7);jump7(n->kind==N_BREAK?end7:next7);bb=NULL;break;
    case N_RETURN:{
        R7*v=NULL;
        if(n->a){
            Value7 a=expr7(n->a);same7(n,a.t,ret7);
            if(a.t==V)eval7(a.r);else v=freeze7(a.t,a.r);
        }else same7(n,ret7,V);
        cleanup7(0);
        if(!v&&fn7==defs7[entry7])v=num7(0);
        if(v)gcc_jit_block_end_with_return(bb,NULL,v);else gcc_jit_block_end_with_void_return(bb,NULL);
        bb=NULL;break;
    }
    case N_EXPRSTMT:{
        Node *c=n->a;
        if(c->kind==N_CALL&&!strcmp(c->name,"resize")){
            if(c->n!=2||c->list[0]->kind!=N_IDENT)bad7(c,"Expected resize(variable, size)");
            Local7 *dst=get7(c->list[0]);
            if(!dst->owns||!dst->mut)bad7(c,"resize requires a mutable owned array");
            R7 *size=freeze7(I,expect7(c->list[1],I));
            R7 *next=freeze7(ARR,call2(copy7,val(dst->l),size));
            eval7(call1(del7,val(dst->l)));
            assign(dst->l,next);break;
        }
        Value7 v=expr7(n->a);eval7(v.r);break;}
    default:bad7(n,"Unsupported statement");
    }
}
static void generate7(void){
    types7[I]=gcc_jit_context_get_type(j,GCC_JIT_TYPE_INT);
    types7[B]=gcc_jit_context_get_type(j,GCC_JIT_TYPE_BOOL);
    types7[S]=gcc_jit_context_get_type(j,GCC_JIT_TYPE_CONST_CHAR_PTR);
    types7[V]=gcc_jit_context_get_type(j,GCC_JIT_TYPE_VOID);
    types7[ARR]=types7[RAW]=gcc_jit_type_get_pointer(types7[I]);
    declarations();
    print_unsigned=import7("rt_unsigned64",V,U64,0);
    print_signed=import7("rt_signed64",V,I64,0);
    quot[0]=import7("rt_quot",I64,I64,I64);
    quot[1]=import7("rt_uquot",U64,U64,U64);
    remfn[0]=import7("rt_rem",I64,I64,I64);
    remfn[1]=import7("rt_urem",U64,U64,U64);
    output7[I]=import7("rt_int",V,I,0);output7[B]=import7("rt_bool",V,B,0);
    output7[S]=import7("rt_str",V,S,0);strlen7=import7("rt_strlen",I,S,0);
    copy7=import7("rt_copy",ARR,ARR,I);
    new7=import7("rt_alloc",ARR,I,0);del7=import7("rt_drop",V,ARR,0);
    index7=import7("rt_index",I,ARR,I);length7=import7("rt_len",I,ARR,0);
    div7=import7("rt_div",I,I,I);mod7=import7("rt_mod",I,I,I);
    entry7=-1;defs7=xmalloc(sizeof *defs7*(unit7->n+1));
    for(int i=0;i<unit7->n;i++){
        Node*f=unit7->list[i];
        if(f->kind!=N_FN)bad7(f,"Expected a function declaration");
        for(int k=0;k<i;k++)if(!strcmp(f->name,unit7->list[k]->name))bad7(f,"Duplicate function");
        if(!strcmp(f->name,"parallel_rows")||width(f->name)||!strcmp(f->name,"addr")||!strcmp(f->name,"clone")||!strcmp(f->name,"resize")||!strcmp(f->name,"resized")||!strcmp(f->name,"asm_i32")||!strcmp(f->name,"alloc")||!strcmp(f->name,"raw_alloc")||!strcmp(f->name,"len"))bad7(f,"Reserved name");
        int mainfn=!strcmp(f->name,"main");
        int ret=type7(f,mainfn?V:I);
        if(ret==ARR)bad7(f,"Cannot return a borrowed array");
        if(mainfn){
            if(f->n||(ret!=V&&ret!=I))bad7(f,"Expected main() returning int or void");
            entry7=i;ret=I;
        }
        P7**ps=xmalloc(sizeof *ps*(f->n+1));
        for(int k=0;k<f->n;k++){
            int t=type7(f->list[k],I);if(t==V)bad7(f,"Invalid parameter type");
            ps[k]=gcc_jit_context_new_param(j,NULL,types7[t],f->list[k]->name);
        }
        char name[64];snprintf(name,sizeof name,"sparks_fn_%d",i);
        defs7[i]=gcc_jit_context_new_function(j,NULL,mainfn?GCC_JIT_FUNCTION_EXPORTED:GCC_JIT_FUNCTION_INTERNAL,types7[ret],mainfn?"sparks_main":name,f->n,ps,0);
        free(ps);
    }
    Block7 *prelude=NULL,*body=NULL;
    if(entry7<0)die("Expected fn main()");
    for(int i=0;i<unit7->n;i++){
        Node*f=unit7->list[i];fn7=defs7[i];bb=block7();live7=0;
        if(i==entry7){prelude=bb;body=bb=block7();}
        ret7=type7(f,i==entry7?V:I);
        for(int k=0;k<f->n;k++)bind7(f->list[k],type7(f->list[k],I),gcc_jit_param_as_rvalue(gcc_jit_function_get_param(fn7,k)),0,0);
        if(ret7!=V&&f->a->n){
            Node*last=f->a->list[f->a->n-1];if(last->kind==N_EXPRSTMT)last->kind=N_RETURN;
        }
        stmt7(f->a);
        if(bb){
            if(ret7!=V)bad7(f,"Missing return value");
            if(i==entry7)gcc_jit_block_end_with_return(bb,NULL,num7(0));
            else gcc_jit_block_end_with_void_return(bb,NULL);
        }
    }
    bb=prelude;
    if(watch_faults)eval7(call1(import7("rt_watch",V,I,0),num7(0)));
    jump7(body);
}
int main(int argc,char**argv){
    if(argc<2)return 2;
    unit7=node(N_PROGRAM,NULL);parse_file(argv[1],NULL,unit7);fail_if_errors();
    j=gcc_jit_context_acquire();if(!j)return 2;
    const char*out=NULL,*opt="-Os";
    enum gcc_jit_output_kind kind=GCC_JIT_OUTPUT_KIND_ASSEMBLER;
    gcc_jit_context_set_bool_allow_unreachable_blocks(j,1);
    for(int i=2;i<argc;i++){
        if(!strcmp(argv[i],"-o")&&i+1<argc)out=argv[++i];
        else if(!strcmp(argv[i],"--object"))kind=GCC_JIT_OUTPUT_KIND_OBJECT_FILE;
        else if(!strncmp(argv[i],"-O",2))opt=argv[i];
        else if(!strncmp(argv[i],"-fdump-tree-",12)||!strncmp(argv[i],"-g",2))gcc_jit_context_add_command_line_option(j,argv[i]);
        else {fprintf(stderr,"sparks1: unexpected argument %s\n",argv[i]);return 2;}
    }
    if(!out)die("Expected -o output");
    gcc_jit_context_add_command_line_option(j,opt);
    gcc_jit_context_add_command_line_option(j,"-fstack-protector-strong");
    gcc_jit_context_add_command_line_option(j,"-mstack-protector-guard=global");
    gcc_jit_context_add_command_line_option(j,"-fwrapv");
    gcc_jit_context_add_command_line_option(j,"-fno-asynchronous-unwind-tables");
    gcc_jit_context_add_command_line_option(j,"-ffunction-sections");
    generate7();
    gcc_jit_context_compile_to_file(j,kind,out);
    int failed=gcc_jit_context_get_first_error(j)!=NULL;
    gcc_jit_context_release(j);return failed;
}
