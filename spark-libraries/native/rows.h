// Lower parallel_rows(callback, context, count) to a synchronous OpenMP call.
// A typed trampoline keeps the runtime ABI identical for all pointer types.
static R7 *rows12(Node*n){
    static Fn7 *dispatch;
    static int serial;
    if(n->n!=3 || n->list[0]->kind!=N_IDENT)bad7(n,"Expected parallel_rows(function, context, count)");
    int i=0;
    while(i<unit7->n && strcmp(unit7->list[i]->name,n->list[0]->name))i++;
    if(i==unit7->n)bad7(n,"Unknown row callback");
    Node*f=unit7->list[i];
    if(f->n!=2||type7(f,V)!=V||!f->tname||type7(f->list[1],I)!=I)
        bad7(n,"Expected fn callback(context, row) -> void");
    int t=type7(f->list[0],I);
    if(t<PTR && t!=RAW)bad7(n,"Row context must be a pointer or raw");
    T7*vp=gcc_jit_context_get_type(j,GCC_JIT_TYPE_VOID_PTR);
    P7*a=gcc_jit_context_new_param(j,NULL,vp,"ctx"),*b=gcc_jit_context_new_param(j,NULL,types7[I],"row");
    char name[64];snprintf(name,sizeof name,"row_adapter_%d",serial++);
    Fn7*wrap=gcc_jit_context_new_function(j,NULL,GCC_JIT_FUNCTION_INTERNAL,types7[V],name,2,(P7*[]){a,b},0);
    Block7*blk=gcc_jit_function_new_block(wrap,NULL);
    R7*ptr=gcc_jit_context_new_bitcast(j,NULL,gcc_jit_param_as_rvalue(a),types7[t]);
    gcc_jit_block_add_eval(blk,NULL,call2(defs7[i],ptr,gcc_jit_param_as_rvalue(b)));
    gcc_jit_block_end_with_void_return(blk,NULL);
    R7*fun=gcc_jit_function_get_address(wrap,NULL);
    P7*args[]={gcc_jit_context_new_param(j,NULL,gcc_jit_rvalue_get_type(fun),"func"),
        gcc_jit_context_new_param(j,NULL,vp,"data"),gcc_jit_context_new_param(j,NULL,types7[I],"count")};
    if(!dispatch)dispatch=gcc_jit_context_new_function(j,NULL,GCC_JIT_FUNCTION_IMPORTED,types7[V],"sp_g_rows",3,args,0);
    R7*ctx=freeze7(t,expect7(n->list[1],t));
    R7*count=expect7(n->list[2],I);
    return gcc_jit_context_new_call(j,NULL,dispatch,3,(R7*[]){fun,gcc_jit_context_new_bitcast(j,NULL,ctx,vp),count});
}
