import json, pathlib, tempfile, subprocess, unittest, sys, zipfile, shutil
ROOT=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'scripts'))
import android_system_dat as dat
ROWS=[dict(yomi=y,tango=w,leftId=l,rightId=r,score=c) for y,w,l,r,c in [
 ('ねこ','猫',12,29,1000),('ねこ','ネコ',12,12,1200),('ねこ','ねこ',12,12,1201),('ねこ','ぬこ',12,12,1300),('すみれ','菫🌸',578,578,-10),('す','す',12,12,100),('#','＃',12,12,500),('すみ','墨',12,29,1500)]]
NATIVE=sys.argv.pop(1) if len(sys.argv)>1 else None
class Tests(unittest.TestCase):
 def cmd(self,script,*args,ok=True):
  p=subprocess.run([sys.executable,str(ROOT/'scripts'/script),*map(str,args)],capture_output=True,text=True);self.assertEqual(p.returncode==0,ok,p.stderr)
 def test_roundtrip(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);src=p/'src';src.mkdir();f=src/'android-system-user-dictionary.tsv';f.write_text('# SUMIRE_ANDROID_COST_V1\n'+''.join('\t'.join(str(r[k]) for k in ('yomi','leftId','rightId','score','tango'))+'\n' for r in ROWS),encoding='utf-8');out=p/'out'
   self.cmd('android-data-export.py','--source',src,'--output',out,'--compile-system-zip');z=out/'system_user_dictionary.zip'
   with zipfile.ZipFile(z) as zz:
    self.assertEqual(set(zz.namelist()),set(dat.REQUIRED+(dat.META,dat.ENTRIES)))
    self.assertEqual(dat.signature(dat.read_zip(z,verify=True)),dat.signature(ROWS))
    bad=p/'mismatch.zip'
    with zipfile.ZipFile(bad,'w') as target:
     for n in dat.REQUIRED:target.writestr(n,zz.read(n))
     target.writestr(dat.ENTRIES,json.dumps(ROWS[:-1]))
    with self.assertRaises(ValueError):dat.read_zip(bad,verify=True)
    bare=p/'bare.zip'
    with zipfile.ZipFile(bare,'w') as target:
     for n in dat.REQUIRED:target.writestr(n,zz.read(n))
    direct=p/'direct';direct.mkdir()
    for n in dat.REQUIRED:(direct/n).write_bytes(zz.read(n))
   self.assertEqual(dat.signature(dat.rows_from_dat(direct)),dat.signature(ROWS));self.assertEqual(dat.signature(dat.read_zip(bare)),dat.signature(ROWS))
   imp=p/'import';self.cmd('android-data-import.py','--system-user-zip',bare,'--output',imp)
   directimp=p/'direct-import';self.cmd('android-data-import.py','--system-user-dat-dir',direct,'--output',directimp)
   self.assertEqual((imp/f.name).read_bytes(),(directimp/f.name).read_bytes())
   self.assertIn('#\t12\t12\t500\t＃',(imp/f.name).read_text(encoding='utf-8'))
   if NATIVE:subprocess.run([NATIVE,str(imp/f.name)],check=True)
   edited=p/'edited';ff=imp/f.name;ff.write_text(ff.read_text(encoding='utf-8').replace('1000\t猫','999\t猫'),encoding='utf-8');self.cmd('android-data-export.py','--source',imp,'--output',edited,'--compile-system-zip')
   self.assertIn(dict(yomi='ねこ',tango='猫',leftId=12,rightId=29,score=999),[ {k:r[k] for k in ROWS[0]} for r in dat.read_zip(edited/'system_user_dictionary.zip')])
 def test_invalid(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);z=p/'bad.zip'
   with zipfile.ZipFile(z,'w') as f:
    for n in dat.REQUIRED:f.writestr(n,b'not DAT')
   self.cmd('android-data-import.py','--system-user-zip',z,'--output',p/'bad',ok=False);self.assertFalse((p/'bad').exists())
   with self.assertRaises(ValueError):dat.build_zip([],p/'empty.zip')
   with self.assertRaises(ValueError):dat.build_zip(ROWS+[ROWS[0]],p/'duplicate.zip')
   self.assertFalse((p/'duplicate.zip').exists())
 def test_json_only(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);z=p/'json.zip'
   with zipfile.ZipFile(z,'w') as f:f.writestr(dat.ENTRIES,json.dumps(ROWS))
   self.assertEqual(dat.read_zip(z),ROWS)
if __name__=='__main__':unittest.main(verbosity=2)
