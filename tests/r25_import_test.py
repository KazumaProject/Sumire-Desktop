import json, pathlib, sqlite3, subprocess, sys, tempfile, unittest, zipfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
TOOL=ROOT/'scripts/android-data-import.py'
USER={'id':1,'word':'菫試験','reading':'すみれ','posIndex':1,'posScore':1234}
LEARN={'input':'すみれ','out':'菫学習','score':777,'leftId':1851,'rightId':1851,'usageCount':2,'lastUsedAt':0,'isPhrase':False,'baseScore':4500,'explicitCount':1,'penaltyCount':0,'isManualScore':True,'lastUsedEventSeq':42}
NG={'yomi':'すみれ','tango':'禁止','matchMode':'EXACT'}
ORDER={'input':'すみれ','scope':'EXACT_INPUT','candidate':'菫試験','rank':0}
ROMAJI={'name':'custom','mapData':{'ka':{'first':'か','second':2}},'isActive':True}
class Tests(unittest.TestCase):
 def run_import(self,*args,ok=True):
  result=subprocess.run([sys.executable,str(TOOL),*map(str,args)],capture_output=True,text=True)
  self.assertEqual(result.returncode==0,ok,result.stderr)
 def test_json(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);args=[]
   for k,v in {'user':[USER],'learning':{'formatVersion':2,'lastEventSeq':100,'entries':[LEARN]},'ng':[NG],'order':[ORDER],'romaji':[ROMAJI],'settings':{'version':2,'entries':[{'key':'prediction_aggressiveness_preference','type':'string','value':'standard'}]}}.items():
    f=p/(k+'.txt');f.write_text(json.dumps(v,ensure_ascii=False),encoding='utf-8');args.extend(['--'+k,f])
   out=p/'out';self.run_import(*args,'--output',out)
   self.assertIn('すみれ\t578\t578\t1234\t菫試験', (out/'android-user-dictionary.tsv').read_text(encoding='utf-8'))
   self.assertEqual((out/'android-romaji.tsv').read_text(encoding='utf-8'),'# SUMIRE_ANDROID_ROMAJI_V1\t1\t1\nka\tか\t2\n')
   self.assertTrue((out/'learning-v2.tsv').read_text(encoding='utf-8').startswith('#event-seq\t100\n'))
   self.assertTrue((out/'android-source/settings.json').exists());self.assertEqual((out/'tail-prediction.mode').read_text(encoding='utf-8'),'standard\n')
   self.run_import(*args,'--output',out,ok=False)
   if NATIVE: subprocess.run([NATIVE,str(out)],check=True)
 def test_db(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);db=p/'room.db';c=sqlite3.connect(db);c.execute('PRAGMA user_version=56');c.execute('PRAGMA journal_mode=WAL')
   for name,r in [('user_word',USER),('learn_table',LEARN),('ng_word',NG),('candidate_order_override',ORDER),('learn_event_seq_meta',{'id':1,'lastEventSeq':100}),('learn_bigram_table',{'prevOut':'猫','nextInput':'すみれ','nextOut':'菫学習','usageCount':3,'lastUsedAt':0})]:
    c.execute('CREATE TABLE '+name+' ('+','.join('"'+k+'"' for k in r)+')');c.execute('INSERT INTO '+name+' VALUES ('+','.join('?' for _ in r)+')',list(r.values()))
   c.commit();self.assertTrue((p/'room.db-wal').exists());out=p/'out';self.run_import('--db',db,'--output',out);self.assertEqual(json.loads((out/'import-report.json').read_text(encoding='utf-8'))['room_version'],56);self.assertEqual(len((out/'learning-v2.tsv').read_text(encoding='utf-8').splitlines()),3);c.close()
 def test_system_zip(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);z=p/'dictionary.zip';entry={'yomi':'てすと','tango':'試験','leftId':12,'rightId':29,'score':876}
   with zipfile.ZipFile(z,'w') as f: f.writestr('entries_system_user_dictionary.json',json.dumps([entry],ensure_ascii=False))
   out=p/'out';self.run_import('--system-user-zip',z,'--output',out);self.assertIn('てすと\t12\t29\t876\t試験',(out/'android-system-user-dictionary.tsv').read_text(encoding='utf-8'))
 def test_reject(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);f=p/'bad.json';f.write_text(json.dumps([dict(USER,posScore=999999)]));self.run_import('--user',f,'--output',p/'out',ok=False);self.assertFalse((p/'out').exists())
NATIVE=sys.argv.pop(1) if len(sys.argv)>1 else None
if __name__=='__main__': unittest.main(verbosity=2)
