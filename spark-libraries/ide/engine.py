"""SparkBench Linux build worker. No Tk calls from this thread."""
import os, errno, signal, subprocess, tempfile, threading, re, shutil, time, codecs, selectors
from pathlib import Path

ROOT = Path(__file__).resolve().parent
NATIVE = ROOT/"native" if (ROOT/"native/spc").exists() else ROOT.parent/"native"
HELLO = (NATIVE/'hello.sp').read_text()
WINDOW = '''$import "graphics"

fn main()
    pixel_size 2,2
    window 480,270,"Sparks"
    mut x = 240
    loop is_open()
        if key_down("esc")
            break
        if key_down("left") and x > 30
            x -= 2
        if key_down("right") and x < 450
            x += 2
        background 15,24,40
        color 255,152,54
        draw circle x,135,28
        show'''
BLOCKS = {
 'Hello world': HELLO.rstrip(),
 'Window + controls': WINDOW,
 'Function': 'fn double(n) -> int\n    return n * 2',
 'Struct': 'struct Point\n    x: int\n    y: int',
 'Print': 'print "Sparks"',
 'Branch': 'if true\n    print "yes"\nelse\n    print "no"',
 'Range loop': 'for i in 0..5\n    print i',
 'While loop': 'mut n = 0\nloop n < 5\n    print n\n    n += 1',
 'Array': 'let data = [3, 5, 8]\nfor i in 0..len(data)\n    print data[i]',
 'Allocate': 'mut buf = alloc(8)\nbuf[0] = 42\nprint buf[0]\nrs!(buf)',
 'Assembly': 'spasm\n    clobber "eax"\n    asm "xorl %eax, %eax"',
 'Circle': 'color 255,152,54\ndraw circle 120,90,24',
 'Rectangle': 'color 97,215,193\ndraw rect 30,30,80,48',
 'Line': 'color "white"\ndraw line 0,0,120,90',
 'Text': 'color "white"\ndraw text 12,12,"Sparks" {font "builtin", size 16}',
}
KEYS='fn struct return if else for in loop break let mut print true false and or not spasm asm hex clobber $import'.split()
TYPES='int str bool void array i8 i16 i32 i64 u8 u16 u32 u64'.split()
FUN='alloc raw_alloc resize resized clone len addr rs! asm_i32 window pixel_bits pixel_size is_open key_down background color draw show rect circle ring line text font size'.split()
WORDS=KEYS+TYPES+FUN+['draw '+x for x in ('rect','circle','ring','line','text')]
TOKEN=re.compile(r'(?P<comment>//[^\n]*)|(?P<string>"(?:\\.|[^"\\\n])*"?)|(?P<number>\b(?:0x[\da-fA-F]+|\d+)\b)|(?P<word>\$?\b[A-Za-z_]\w*!?)')
LOC=re.compile(r'--> .*?:(\d+):(\d+)')
def options(src,left):
    m=re.search(r'(?:\bdraw +)?\$?[\w!]*$',left)
    prefix=m[0] if m else ''
    names=re.findall(r'\b(?:fn|struct|mut|let|for)\s+(\w+)',src)
    return prefix,sorted(w for w in set(WORDS+names) if w.startswith(prefix))

def reason(log):
    low=log.lower()
    for token,why in [
        ('out of bounds','Array indices must be at least zero and less than len(array). Check loop limits and resize calls.'),
        ('unknown variable','Check spelling, declaration order and block scope.'),
        ('unknown function','Verify the function name, definition and imports.'),
        ('indent','Use four spaces per level. Check the preceding block.'),
        ('type','Compare the declared type with the supplied value or argument.'),
        ('sigsegv','Invalid memory access. Inspect pointers, bounds and released storage.'),
        ('sigfpe','Check division and remainder operations for zero divisors.'),
        ('outstanding mappings','Check raw allocations for missing rs! calls on every exit path.'),
        ('undefined reference','Link failed. Check SGCC runtime objects and libraries.'),
        ('expected','Look for incomplete expressions, missing punctuation or an empty block.'),
        ('no such file','Verify your compiler path, runtime files and build dependencies.')]:
        if token in low:return why
    return 'Review the first diagnostic above. Use check to isolate compile errors.'

def ramroot():
    for row in Path('/proc/self/mountinfo').read_text().splitlines()[::-1]:
        if row.split()[4]=='/dev/shm':
            if row.split(' - ')[1].split()[0]=='tmpfs':return '/dev/shm'
            break
    raise RuntimeError('Need tmpfs mounted at /dev/shm. Disk fallback disabled.')

def launch(binary,kw):
    fd=None
    try:
        try: fd=os.memfd_create('SparkBench',os.MFD_CLOEXEC|0x10)
        except OSError as e:
            if e.errno!=errno.EINVAL:raise
            fd=os.memfd_create('SparkBench',os.MFD_CLOEXEC)
        with binary.open('rb') as f,os.fdopen(os.dup(fd),'wb') as out:
            shutil.copyfileobj(f,out)
        os.fchmod(fd,0o700)
        return subprocess.Popen(['/proc/self/fd/'+str(fd)],pass_fds=(fd,),**kw)
    except PermissionError:
        return subprocess.Popen([str(binary)],**kw)
    finally:
        if fd is not None:os.close(fd)

class Job:
    def __init__(self,queue):
        self.queue=queue
        self.stop=threading.Event()
    def emit(self,kind,msg):
        self.queue.put((kind,msg))
    def monitor(self,p):
        decoder=codecs.getincrementaldecoder('utf8')('replace')
        remaining=128*1024
        with p.stdout,selectors.DefaultSelector() as sel:
            sel.register(p.stdout,selectors.EVENT_READ)
            try:
                while True:
                    if self.stop.is_set():
                        os.killpg(p.pid,signal.SIGKILL)
                        return p.wait()
                    if not sel.select(.06):
                        if p.poll() is not None:break
                        continue
                    b=os.read(p.stdout.fileno(),8192)
                    if not b:
                        while p.poll() is None and not self.stop.is_set():time.sleep(.05)
                        break
                    if remaining>0:
                        self.emit('text',decoder.decode(b[:remaining]))
                        remaining-=len(b)
                        if remaining<=0:self.emit('text','\n[Output capped at 128 KiB]\n')
                self.emit('text',decoder.decode(b'',True))
            finally:
                if p.poll() is None:
                    try:os.killpg(p.pid,signal.SIGKILL)
                    except ProcessLookupError:pass
                    p.wait()
        return p.returncode
    def run(self,compiler,source,cwd,mode):
        status='Failed'
        try:
            if mode not in ('run','check','audit','ir','asm','tiny'):raise ValueError(mode)
            with tempfile.TemporaryDirectory(dir=ramroot(),prefix='spark-') as tmp:
                src=Path(tmp)/'main.sp'
                out=Path(tmp)/'program'
                src.write_text(source,encoding='utf8')
                args={'check':['check'],'audit':['--audit'],'ir':['--ir'],'asm':['-S'],'tiny':['--tiny'],'run':[]}
                kw=dict(cwd=cwd,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                        stdin=subprocess.DEVNULL,start_new_session=True)
                env=dict(os.environ,TMPDIR=tmp,TMP=tmp,TEMP=tmp)
                rc=self.monitor(subprocess.Popen([str(compiler),*(["--native"] if Path(compiler).name=="spc" else []),*args[mode],str(src),'-o',str(out)],env=env,**kw))
                if self.stop.is_set():return
                if rc:
                    self.emit('text',f'\nCompile failed (exit {rc})\n')
                    return
                if mode in ('ir','asm'):
                    with out.open(errors='replace') as f:self.emit('text',f.read(131072))
                elif mode!='check':
                    self.emit('phase',f'{out.stat().st_size:,} bytes  ·  RAM  ·  Running')
                    rc=self.monitor(launch(out,kw))
                    if self.stop.is_set():return
                    if rc:
                        self.emit('text','\n'+('Signal '+signal.Signals(-rc).name if rc<0 else f'Program exited with code {rc}')+'\n')
                        return
                status='Passed' if mode=='check' else 'Finished'
        except Exception as e:self.emit('text',f'\n{e}\n')
        finally:self.emit('done','Stopped' if self.stop.is_set() else status)
