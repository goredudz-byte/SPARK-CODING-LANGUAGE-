// Native value types. The pointer tag is the pointee's ID plus PTR.
typedef struct {
    Node *decl;
    gcc_jit_field *field[MAX_FIELDS];
    int member[MAX_FIELDS];
} Record;
static Record records[PTR];
static int next_record=RECORD;
static Fn7 *print_signed,*print_unsigned,*quot[2],*remfn[2];
static const char *widths[]={"i8","u8","i16","u16","u32","i64","u64"};
static int integer(int t){return t==I||(t>=I8&&t<=U64);}
static int unsign(int t){return t==U8||t==U16||t==U32||t==U64;}
static int width(const char *name){
    if(!strcmp(name,"i32"))return I;
    for(int i=I8;i<=U64;i++)if(!strcmp(name,widths[i-I8]))return i;
    return 0;
}
static int lookup_type(const char *name){
    const char *basic[]={"","int","bool","str","void","array","raw"};
    for(int t=I;t<=RAW;t++)if(!strcmp(name,basic[t]))return t;
    for(int t=RECORD;t<next_record;t++)
        if(!strcmp(name,records[t].decl->name))return t;
    return width(name);
}
static int pointer_to(Node*n,int t){
    if(!(integer(t)||t==B||(t>=RECORD&&t<PTR)))bad7(n,"Expected scalar or struct");
    if(!types7[PTR+t])types7[PTR+t]=gcc_jit_type_get_pointer(types7[t]);
    return PTR+t;
}
static int type7(Node*n,int def){
    if(!n->tname)return def;
    if(!strncmp(n->tname,"ptr_",4))return pointer_to(n,lookup_type(n->tname+4));
    int t=lookup_type(n->tname);
    if(!t)bad7(n,"Unknown type or forward struct reference");
    return t;
}
static void declarations(void){
    int bytes[]={1,1,2,2,4,8,8};
    for(int t=I8;t<=U64;t++)
        types7[t]=gcc_jit_context_get_int_type(j,bytes[t-I8],!unsign(t));
    int count=0;
    for(int i=0;i<unit7->n;i++){
        Node *d=unit7->list[i];
        if(d->kind!=N_STRUCT){unit7->list[count++]=d;continue;}
        if(!isupper((unsigned char)d->name[0])||lookup_type(d->name))
            bad7(d,"Use a unique uppercase struct name");
        if(next_record>=PTR||d->n<1||d->n>MAX_FIELDS)bad7(d,"Struct capacity exceeded");
        Record *r=&records[next_record];
        r->decl=d;
        for(int k=0;k<d->n;k++){
            Node *f=d->list[k];
            for(int h=0;h<k;h++)if(!strcmp(d->list[h]->name,f->name))bad7(f,"Duplicate field");
            int t=type7(f,V);
            if(t==ARR||t==V)bad7(f,"Unsupported struct field");
            r->member[k]=t;
            r->field[k]=gcc_jit_context_new_field(j,NULL,types7[t],f->name);
        }
        types7[next_record++]=gcc_jit_struct_as_type(gcc_jit_context_new_struct_type(j,NULL,d->name,d->n,r->field));
    }
    unit7->n=count;
}
static int field_id(Node *n,int t){
    if(t<RECORD||t>=next_record)bad7(n,"Expected a struct");
    Node *d=records[t].decl;
    for(int i=0;i<d->n;i++)if(!strcmp(n->name,d->list[i]->name))return i;
    bad7(n,"Unknown field");return 0;
}
static R7 *convert(R7 *v,int from,int to){
    return from==to?v:gcc_jit_context_new_cast(j,NULL,v,types7[to]);
}
