import json,pathlib,subprocess,sys,tempfile,unittest
ROOT=pathlib.Path(__file__).resolve().parents[1]
class Tests(unittest.TestCase):
 def cmd(self,tool,*args,ok=True):
  r=subprocess.run([sys.executable,str(ROOT/'scripts'/tool),*map(str,args)],capture_output=True,text=True);self.assertEqual(r.returncode==0,ok,r.stderr)
 def write(self,p,v):p.write_text(json.dumps(v,ensure_ascii=False),encoding='utf-8');return p
 def test_formats(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);m={'ka':{'kana':'か','consume':2},'ta':{'first':'た','second':2},'ｐａ':{'c':'ぱ','d':2},'nn':{'x':'☆','y':2},'a':['あ',1]};src={'maps':[{'name':'custom','autoN':False,'autoSokuon':True,'isActive':True,'mapData':m}]};a=p/'a';b=p/'b';self.cmd('android-data-import.py','--romaji',self.write(p/'r',src),'--output',a);f=a/'android-romaji.tsv'
   romaji=f.read_text(encoding='utf-8')
   self.assertIn('# SUMIRE_ANDROID_ROMAJI_V1\t0\t1',romaji)
   self.assertIn('ｐａ\tぱ\t2',romaji)
   f.write_text(romaji.replace('V1\t0\t1','V1\t1\t0'),encoding='utf-8')
   self.cmd('android-data-export.py','--source',a,'--output',b)
   out=json.loads((b/'romaji_maps_backup.json').read_text(encoding='utf-8'))
   self.assertTrue(out[0]['autoN'])
   self.assertFalse(out[0]['autoSokuon'])
   self.assertEqual(out[0]['mapData']['ｐａ']['first'],'ぱ')
 def test_large_learning(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);a=p/'a';b=p/'b';data={'formatVersion':2,'lastEventSeq':3000,'entries':[dict(input='あ',out=chr(0x4e00+i),score=4000,usageCount=1,lastUsedEventSeq=i) for i in range(3000)]};self.cmd('android-data-import.py','--learning',self.write(p/'l',data),'--output',a)
   learning=(a/'learning-v2.tsv').read_text(encoding='utf-8')
   self.assertEqual(len(learning.splitlines()),3001)
   self.cmd('android-data-export.py','--source',a,'--output',b)
   backup=(b/'learned_dictionary_backup.json').read_text(encoding='utf-8')
   self.assertEqual(json.loads(backup),data)
 def test_conflict(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);self.cmd('android-data-import.py','--romaji',self.write(p/'r',[dict(name='c',mapData={'a':{'first':'あ','second':1},'ａ':{'first':'い','second':1}})]),'--output',p/'a',ok=False);self.assertFalse((p/'a').exists())
if __name__=='__main__':unittest.main(verbosity=2)
