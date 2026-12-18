import queue, threading, unittest, textwrap
from engine import *

class Tests(unittest.TestCase):
    def build(self,s,mode='check',want='Passed'):
        q=queue.Queue()
        Job(q).run(NATIVE/'spc',s,ROOT,mode)
        result=list(q.queue)
        self.assertEqual(result[-1],('done',want),str(result)[:550])
        return ''.join(v for k,v in result if k=='text')
    def test_snippets(self):
        for name,code in BLOCKS.items():
            with self.subTest(name=name):
                if name in ['Function','Struct']:code+='\n\n'+HELLO
                elif name in ['Circle','Rectangle','Line','Text']:
                    code=WINDOW.replace('        show',textwrap.indent(code,'        ')+'\n        show')
                elif name not in ['Hello world','Window + controls']:
                    code='fn main()\n'+textwrap.indent(code,'    ')
                self.build(code+'\n')
    def test_runner(self):
        for mode in ['run','audit']:
            self.assertIn('Hello from Sparks!',self.build(HELLO,mode,'Finished'))
        for mode in ['ir','asm']:
            self.assertIn('sparks_main',self.build(HELLO,mode,'Finished'))
    def test_failure(self):
        log=self.build('fn main()\n    print nope\n','run','Failed')
        self.assertEqual(LOC.search(log).groups(),('2','11'))
        self.assertIn('scope',reason(log))
        print(self.build((NATIVE/'bounds.sp').read_text(),'run','Failed'))
    def test_stop(self):
        q=queue.Queue();job=Job(q)
        before=set(Path(ramroot()).glob('spark-*'))
        t=threading.Thread(target=job.run,args=(NATIVE/'spc','fn main()\n    loop true\n        print 42\n',ROOT,'run'))
        t.start()
        try:
            while True:
                k,s=q.get(timeout=8)
                if k=='text' and '42' in s:break
                self.assertNotEqual(k,'done')
        finally:job.stop.set();t.join(5)
        self.assertEqual(list(q.queue)[-1],('done','Stopped'))
        self.assertFalse(set(Path(ramroot()).glob('spark-*'))-before)
    def test_options(self):
        self.assertIn('print',options('','    pri')[1])
        self.assertEqual(options('','draw ci'),('draw ci',['draw circle']))
        self.assertIn('beam',options('mut beam = 2','print be')[1])
        self.assertEqual([m.lastgroup for m in TOKEN.finditer('print "if // 123" // hi')],['word','string','comment'])
if __name__=='__main__':unittest.main()
