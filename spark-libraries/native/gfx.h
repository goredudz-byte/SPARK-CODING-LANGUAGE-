// Map each grammar form to a typed GCC import. No intermediate source.
typedef struct {const char *word,*symbol,*args;int result;Fn7 *fn;} Gfx;
static Gfx commands[]={
 {"pixel_bits","sp_g_bits","i",V},{"pixel_size","sp_g_scale","ii",V},
 {"window","sp_g_window","iis",V},{"show","sp_g_show","",V},
 {"color","sp_g_color","iii",V},{"color","sp_g_color_name","s",V},
 {"background","sp_g_bg","iii",V},{"background","sp_g_namedbg","s",V},
 {"draw rect","sp_g_rect","iiii",V},{"draw box","sp_g_box","iiii",V},
 {"draw circle","sp_g_circle","iii",V},{"draw ring","sp_g_ring","iii",V},
 {"draw pixel","sp_g_pixel","ii",V},{"draw line","sp_g_line","iiii",V},
 {"draw text","sp_g_text","iisi",V},{"font","sp_g_fonttext","iisis",V},
 {"number","sp_g_number","iiii",V},
 {"is_open","sp_g_is_open","",B},{"key_down","sp_g_key_down","s",B},
 {"mouse_down","sp_g_mouse_down","",B},{"mouse_x","sp_g_mouse_x","",I},
 {"mouse_y","sp_g_mouse_y","",I},{"screen_w","sp_g_screen_w","",I},
 {"screen_h","sp_g_screen_h","",I},{0}
};
static Value7 graphics8(Node*n){
    if(graphics_backend==1)bad7(n,"External graphics adapters unavailable");
    const char *key=n->name;
    int count=n->n;
    if(count>4)bad7(n,"Too many graphics arguments");
    Value7 a[5];
    for(int i=0;i<count;i++){
        a[i]=expr7(n->list[i]);
        if(a[i].t!=I&&a[i].t!=S)bad7(n,"Expected int or str");
        a[i].r=freeze7(a[i].t,a[i].r);
    }
    if(!strcmp(key,"window")&&count==2)a[count++]=(Value7){lit7("Sparks"),S};
    if(!strcmp(key,"draw text")){
        if(count==3)a[count++]=(Value7){num7(2),I};
        if(n->tname){key="font";a[count++]=(Value7){lit7(n->tname),S};}
        else if(count==4&&a[2].t==I)key="number";
    }
    for(Gfx*g=commands;g->word;g++){
        if(strcmp(g->word,key)||strlen(g->args)!=(size_t)count)continue;
        P7*p[5]; R7*r[5];
        for(int i=0;i<count;i++){
            int t=g->args[i]=='s'?S:I;same7(n,t,a[i].t);
            r[i]=a[i].r;
            if(!g->fn)p[i]=gcc_jit_context_new_param(j,NULL,types7[t],(const char*[]){"a","b","c","d","e"}[i]);
        }
        if(!g->fn)g->fn=gcc_jit_context_new_function(j,NULL,GCC_JIT_FUNCTION_IMPORTED,
            types7[g->result==B?I:g->result],g->symbol,count,p,0);
        R7*call=gcc_jit_context_new_call(j,NULL,g->fn,count,r);
        if(g->result==B)call=gcc_jit_context_new_comparison(j,NULL,GCC_JIT_COMPARISON_NE,call,num7(0));
        return (Value7){call,g->result};
    }
    bad7(n,"Invalid graphics arguments");exit(1);
}
