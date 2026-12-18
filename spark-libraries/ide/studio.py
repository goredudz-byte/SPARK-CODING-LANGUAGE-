#!/usr/bin/env python3
import tkinter as tk
from tkinter import filedialog as files, messagebox as msg, simpledialog
from engine import *
import sys, queue

BG='#10141d'; PANEL='#191f2c'; EDGE='#293143'; INK='#ebeff7'; DIM='#9baac3'
GOLD='#ffb04a'; MINT='#6ee2c4'; RED='#ff8592'; BLUE='#86bfff'
UI=('sans-serif',10); BOLD=('sans-serif',10,'bold'); MONO=('monospace',11)
def frame(p,bg=PANEL,**kw):return tk.Frame(p,bg=bg,**kw)
def label(p,s,c=INK,font=UI):
    return tk.Label(p,text=s,bg=p['bg'],fg=c,font=font,anchor='w',bd=0)
def btn(p,s,do,bg=EDGE,fg=INK):
    return tk.Button(p,text=s,command=do,font=BOLD,bg=bg,fg=fg,activebackground=BLUE,
            activeforeground=BG,bd=0,relief='flat',highlightthickness=0,padx=9,pady=5,cursor='hand2')
def listing(p,height):
    return tk.Listbox(p,bg=BG,fg=INK,selectbackground='#304365',selectforeground='white',
            exportselection=False,activestyle='none',font=MONO,bd=0,highlightthickness=0,height=height,width=23)
def textwidget(p,**opts):
    return tk.Text(p,fg=INK,insertbackground=GOLD,selectbackground='#394d71',selectforeground='white',
                   bd=0,highlightthickness=0,width=1,height=1,**opts)
def scroll(p,widget):
    bar=tk.Scrollbar(p,command=widget.yview,width=11)
    bar.pack(side='right',fill='y')
    widget.configure(yscrollcommand=bar.set)
    return bar

class Studio:
    def __init__(self,r):
        self.r=r
        r.geometry('1180x680'); r.minsize(850,550);r.configure(bg=BG)
        self.compiler=Path(os.environ.get('SGCC') or NATIVE/'spc').expanduser().absolute()
        self.path=None;self.saved='';self.job=None; self.q=queue.Queue();self.timer=None
        self.last='';self.snapshot=None;self.closing=False
        header=frame(r);header.pack(fill='x',pady=(0,1))
        self.logo=tk.PhotoImage(file=str(ROOT/"sparkide.png"))
        self.small=self.logo.subsample(7,7)
        r.iconphoto(True,self.logo,self.small)
        tk.Label(header,image=self.small,bg=PANEL,bd=0).pack(side="left",padx=(12,0))
        label(header,'SparkIDE',GOLD,('sans-serif',14,'bold')).pack(side='left',padx=15,pady=12)
        for name,cmd in [('New',self.new),('Open',self.open),('Save',self.save),('Save as',lambda:self.save(True)),('Compiler',self.pick)]:
            btn(header,name,cmd,PANEL).pack(side='left')
        self.tiny=tk.BooleanVar(value=False)
        btn(header,'▶   TestCompile    F5',lambda:self.start('tiny' if self.tiny.get() else 'run'),GOLD,BG).pack(side='right',padx=12)
        btn(header,'■  Stop',self.stop,EDGE,RED).pack(side='right')
        tk.Checkbutton(header,text='Tiny',variable=self.tiny,bg=PANEL,fg=INK,selectcolor=BG,
                       activebackground=PANEL,activeforeground=GOLD,highlightthickness=0).pack(side='right',padx=6)
        status=frame(r,EDGE);status.pack(side='bottom',fill='x')
        self.state=label(status,'Ready',MINT,BOLD);self.state.pack(side='left',padx=12,pady=4)
        self.pos=label(status,'',DIM);self.pos.pack(side='right',padx=12)
        self.tool=label(status,str(self.compiler),DIM);self.tool.pack(side='left',padx=10)
        panes=tk.PanedWindow(r,orient='vertical',bg=EDGE,bd=0,sashwidth=5,sashrelief='flat')
        panes.pack(fill='both',expand=True)
        top=frame(panes,BG); bottom=frame(panes,BG)
        panes.add(top,minsize=260,stretch='always');panes.add(bottom,height=178,minsize=115,stretch='never')
        side=frame(top);side.pack(side='right',fill='y')
        label(side,'SYNTAX BLOCKS',GOLD,BOLD).pack(anchor='w',padx=14,pady=10)
        self.ins=btn(side,'Insert at cursor',self.insert_block)
        self.ins.pack(side='bottom',fill='x',padx=10,pady=9)
        self.preview=textwidget(side,bg=PANEL,font=('monospace',9),wrap='none',padx=8,pady=4)
        self.preview.configure(height=5,width=30,state='disabled')
        self.preview.pack(side='bottom',fill='x')
        wrap=frame(side);wrap.pack(fill='both',expand=True,padx=10,pady=4)
        self.blocks=listing(wrap,5);scroll(wrap,self.blocks);self.blocks.pack(fill='both',expand=True)
        self.blocks.insert('end',*BLOCKS);self.blocks.selection_set(0)
        self.blocks.bind('<<ListboxSelect>>',self.peek);self.peek()
        for ev in ('<Double-1>','<Return>'):self.blocks.bind(ev,lambda e:self.insert_block())
        tab=frame(top);tab.pack(fill='x',padx=(0,1))
        self.title=label(tab,'',INK,BOLD);self.title.pack(side='left',padx=15)
        btn(tab,'Complete   Ctrl+Space',self.complete,PANEL,BLUE).pack(side='right',padx=5)
        btn(tab,'Check   F6',lambda:self.start('check'),PANEL,MINT).pack(side='right')
        body=frame(top,BG);body.pack(fill='both',expand=True)
        self.lines=tk.Canvas(body,bg=BG,width=52,highlightthickness=0);self.lines.pack(side='left',fill='y')
        ed=self.ed=textwidget(body,bg=BG,font=MONO,padx=8,pady=10,wrap='none',undo=True,maxundo=400)
        h=tk.Scrollbar(body,orient='horizontal',command=ed.xview,width=10);h.pack(side='bottom',fill='x')
        v=scroll(body,ed);ed.configure(xscrollcommand=h.set,yscrollcommand=lambda a,b:(v.set(a,b),self.gutter()))
        ed.pack(fill='both',expand=True)
        self.colors=dict(comment='#8194aa',string=MINT,number=GOLD,keyword='#ce9aff',builtin=BLUE,typename='#ff919e',name='#ffe3a4')
        for tag,c in self.colors.items():ed.tag_configure(tag,foreground=c)
        ed.tag_configure('error',background='#542635',underline=True);ed.tag_raise('sel')
        ed.bind('<<Modified>>',self.changed);ed.bind('<Configure>',self.gutter)
        for ev in ('<KeyRelease>','<ButtonRelease-1>'):ed.bind(ev,self.cursor)
        ed.bind('<Tab>',lambda e:self.replace('    '))
        ed.bind('<Return>',self.enter)
        ed.bind('<Control-space>',lambda e:self.complete())
        ed.bind('<Control-f>',self.find)
        cmdbar=frame(bottom,PANEL);cmdbar.pack(side='bottom',fill='x')
        label(cmdbar,'sparks ›',GOLD,BOLD).pack(side='left',padx=12,pady=7)
        self.entry=tk.Entry(cmdbar,bg=PANEL,fg=INK,insertbackground=MINT,font=MONO,bd=0,highlightthickness=0)
        self.entry.pack(side='left',fill='x',expand=True)
        self.entry.bind('<Return>',self.command)
        btn(cmdbar,'Help',self.help,PANEL,BLUE).pack(side='right')
        dock=frame(bottom);dock.pack(fill='x')
        label(dock,'DIAGNOSTICS   /   OUTPUT',DIM,BOLD).pack(side='left',padx=12)
        btn(dock,'Clear',self.clear,PANEL,DIM).pack(side='right')
        btn(dock,'Why?',self.why,PANEL,BLUE).pack(side='right')
        self.out=textwidget(bottom,bg='#0c1017',font=('monospace',10),wrap='char',padx=12,pady=5,state='disabled')
        scroll(bottom,self.out);self.out.pack(fill='both',expand=True)
        for c in (GOLD,MINT,RED,DIM,BLUE):self.out.tag_configure(c,foreground=c)
        self.out.bind('<Double-1>',self.jump)
        for key,func in [('Control-s',self.save),('Control-o',self.open),('Control-n',self.new),('F5',lambda:self.start('tiny' if self.tiny.get() else 'run')),('F6',lambda:self.start('check')),('Shift-F5',self.stop),('Control-l',self.entry.focus_set)]:
            r.bind('<'+key+'>',lambda e,f=func:f())
        r.protocol('WM_DELETE_WINDOW',self.close)
        self.load(HELLO,None)
        self.log('F5 runs the current buffer. Only run trusted code.  Ctrl+L opens Sparks commands.\n',MINT)
        self.help()
        r.after(40,self.poll)
    def src(self):return self.ed.get('1.0','end-1c')
    def cursor(self,*_):
        n,c=map(int,self.ed.index('insert').split('.'))
        self.pos.config(text=f'Ln {n}   Col {c+1}     •     Sparks    UTF-8')
    def gutter(self,*_):
        self.lines.delete('all');n=int(self.ed.index('@0,0').split('.')[0])
        while (d:=self.ed.dlineinfo(f'{n}.0')):
            self.lines.create_text(45,d[1],text=str(n),font=MONO,fill='#71839d',anchor='ne')
            n+=1
            if self.ed.compare(f'{n}.0','>=','end'):break
    def changed(self,*_):
        if not self.ed.edit_modified():return
        self.ed.edit_modified(False)
        self.ed.tag_remove('error','1.0','end')
        if self.timer:self.r.after_cancel(self.timer)
        self.timer=self.r.after(100,self.paint)
    def paint(self):
        self.timer=None;src=self.src();e=self.ed
        name=(self.path.name if self.path else 'untitled.sp')+('  •' if src!=self.saved else '')
        self.title.config(text=name);self.r.title(name+'  —  SparkIDE')
        for tag in self.colors:e.tag_remove(tag,'1.0','end')
        spans={k:[] for k in self.colors}
        for i,line in enumerate(src.split('\n'),1):
            for m in TOKEN.finditer(line):
                t=m.lastgroup;w=m[0]
                if t=='word':
                    if w in KEYS:t='keyword'
                    elif w in TYPES or w.startswith('ptr_'):t='typename'
                    elif w in FUN:t='builtin'
                    elif line[m.end():].startswith('('):t='name'
                    else:continue
                spans[t].extend((f'{i}.{m.start()}',f'{i}.{m.end()}'))
        for t,ranges in spans.items():
            for j in range(0,len(ranges),800):e.tag_add(t,*ranges[j:j+800])
        self.cursor();self.gutter()
    def replace(self,s):
        e=self.ed;e.edit_separator()
        if e.tag_ranges('sel'):e.delete('sel.first','sel.last')
        e.insert('insert',s);e.edit_separator();e.see('insert');e.focus_set();return 'break'
    def enter(self,event):
        left=self.ed.get('insert linestart','insert')
        return self.replace('\n'+re.match(r'\s*',left)[0])
    def peek(self,*_):
        if not self.blocks.curselection():return
        self.block=BLOCKS[self.blocks.get(self.blocks.curselection()[0])]
        self.ins.config(text='New from template' if self.block in (WINDOW, HELLO.rstrip()) else 'Insert at cursor')
        p=self.preview;p.config(state='normal');p.delete('1.0','end');p.insert('1.0',self.block);p.config(state='disabled')
    def insert_block(self):
        e=self.ed
        start='sel.first' if e.tag_ranges('sel') else 'insert'
        pad=re.match(r'\s*',e.get(start+' linestart',start))[0]
        if self.block in (WINDOW, HELLO.rstrip()) :
            if not self.confirm():return
            self.load('',None);pad=''
        self.replace(self.block.replace('\n','\n'+pad))
    def complete(self):
        e=self.ed;left=e.get('insert linestart','insert');prefix,items=options(self.src(),left)
        if not items:
            self.log('No matches for '+prefix+'\n',DIM);return 'break'
        popup=frame(self.r,BLUE,padx=1,pady=1)
        box=listing(popup,min(9,len(items)));box.pack();box.insert('end',*items)
        box.selection_set(0);box.activate(0)
        def cancel(*_):
            popup.destroy();e.focus_set();return 'break'
        def choose(*_):
            if box.curselection():
                word=box.get(box.curselection()[0])
                e.edit_separator()
                if prefix:e.delete(f'insert-{len(prefix)}c','insert')
                e.insert('insert',word);e.edit_separator();e.see('insert')
            return cancel()
        for ev in ('<Return>','<Double-1>','<Tab>'):box.bind(ev,choose)
        box.bind('<Escape>',cancel)
        e.see('insert');popup.update_idletasks()
        x,y,_,h=e.bbox('insert') or (10,10,0,20)
        x+=e.winfo_rootx()-self.r.winfo_rootx();y+=e.winfo_rooty()-self.r.winfo_rooty()
        ph=popup.winfo_reqheight()
        popup.place(x=min(x,self.r.winfo_width()-popup.winfo_reqwidth()),y=y+h if y+h+ph<self.r.winfo_height() else max(0,y-ph))
        popup.lift();box.focus_set()
        box.bind('<FocusOut>',lambda ev:popup.destroy() if popup.winfo_exists() else None)
        return 'break'
    def find(self,*_):
        word=simpledialog.askstring('Find','Search this buffer',parent=self.r)
        if word:
            e=self.ed;i=e.search(word,'insert','end') or e.search(word,'1.0','end')
            if i:
                end=f'{i}+{len(word)}c';e.tag_remove('sel','1.0','end');e.tag_add('sel',i,end);e.mark_set('insert',end);e.see(i)
            else:self.log('No match.\n',DIM)
        return 'break'
    def load(self,src,path):
        self.saved=src;self.path=path;e=self.ed;e.delete('1.0','end');e.insert('1.0',src);e.edit_reset()
        e.mark_set('insert','1.0');e.see('1.0');e.focus_set();self.paint()
    def confirm(self):
        if self.src()==self.saved:return True
        a=msg.askyesnocancel('SparkIDE','Save your edits first?')
        return a is False or (a is True and self.save())
    def new(self):
        if self.confirm():self.load('',None)
    def open(self,path=None):
        if not self.confirm():return
        path=path or files.askopenfilename(filetypes=[('Sparks','*.sp'),('All','*')])
        if path:
            try:self.load(Path(path).read_text(encoding='utf8'),Path(path).absolute())
            except (OSError,UnicodeError) as err:msg.showerror('Open',str(err))
    def save(self,as_new=False):
        path=self.path if not as_new else None
        path=path or files.asksaveasfilename(defaultextension='.sp',filetypes=[('Sparks','*.sp')])
        if not path:return False
        try:Path(path).write_text(self.src(),encoding='utf8')
        except OSError as err:msg.showerror('Save',str(err));return False
        self.path=Path(path);self.saved=self.src();self.paint();return True
    def pick(self):
        path=files.askopenfilename(title='Choose trusted spc or sgcc executable')
        if path:self.compiler=Path(path);self.tool.config(text=path)
    def log(self,s,c=INK):
        o=self.out;o.config(state='normal');o.insert('end',s,c);o.see('end');o.config(state='disabled')
    def clear(self):
        self.out.config(state='normal');self.out.delete('1.0','end');self.out.config(state='disabled')
    def start(self,mode):
        if self.job:self.log('Stop the current job first.\n',GOLD);return
        self.clear();self.last='';self.snapshot=self.src();self.ed.tag_remove('error','1.0','end')
        self.log('› '+mode+'   /   '+(self.path.name if self.path else 'untitled.sp')+'\n',BLUE)
        self.state.config(text='Compiling…',fg=GOLD)
        self.job=Job(self.q)
        threading.Thread(target=self.job.run,args=(self.compiler,self.snapshot,self.path.parent if self.path else Path.cwd(),mode)).start()
    def poll(self):
        for _ in range(100):
            try:k,s=self.q.get_nowait()
            except queue.Empty:break
            if k=='text':
                self.last+=s;self.log(s,RED if 'error:' in s.lower() else INK)
            elif k=='phase':self.log(s+'\n',MINT);self.state.config(text='Running',fg=MINT)
            else:
                self.job=None;c=RED if s=='Failed' else MINT
                self.state.config(text=s,fg=c);self.log('\n'+s+'\n',c)
                if s=='Failed':
                    self.why()
                    if (m:=LOC.search(self.last)):self.goto(*map(int,m.groups()),error=True)
                if self.closing:self.r.destroy();return
        self.r.after(40,self.poll)
    def stop(self):
        if self.job:self.job.stop.set()
    def close(self):
        if self.confirm():
            if self.job:self.closing=True;self.r.withdraw();self.stop()
            else:self.r.destroy()
    def goto(self,n,col=1,error=False):
        if error and self.snapshot!=self.src():self.log('Buffer changed. Check again.\n',GOLD);return
        e=self.ed;i=f'{n}.{max(0,col-1)}'
        if error:e.tag_add('error',f'{n}.0',f'{n}.end')
        e.mark_set('insert',i);e.see(i);e.focus_set();self.cursor()
    def jump(self,ev):
        i=f'@{ev.x},{ev.y}'
        if (m:=LOC.search(self.out.get(i+' linestart',i+' lineend'))):self.goto(*map(int,m.groups()),error=True)
    def why(self):
        self.log((reason(self.last) if self.last else 'No diagnostic yet. Try check.')+'\n',GOLD)
    def help(self):
        self.log('check   ·   ir   ·   asm   ·   why   ·   goto N   ·   clear   ·   stop   ·   audit (runs code)\n',DIM)
    def command(self,*_):
        cmd=self.entry.get().strip();self.entry.delete(0,'end')
        if cmd in ('check','ir','asm','audit'):self.start(cmd)
        elif cmd=='help':self.help()
        elif cmd=='why':self.why()
        elif cmd=='stop':self.stop()
        elif cmd=='clear':self.clear()
        elif re.fullmatch(r'goto [1-9][0-9]{0,6}',cmd):self.goto(int(cmd.split()[1]))
        else:self.log('Unknown diagnostic. Type help.\n',RED)

if __name__=='__main__':
    root=tk.Tk(className="SparkIDE");app=Studio(root)
    if len(sys.argv)>1:app.open(sys.argv[1])
    root.mainloop()
