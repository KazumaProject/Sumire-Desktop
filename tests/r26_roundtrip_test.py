from contextlib import closing
import json, pathlib, sqlite3, subprocess, sys, tempfile, unittest, zipfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
IMPORT=ROOT/'scripts/android-data-import.py';EXPORT=ROOT/'scripts/android-data-export.py'
USER={'id':7,'word':'菫','reading':'すみれ','posIndex':1,'posScore':1000}
LEARN={'id':9,'input':'すみれ','out':'菫','score':777,'leftId':1851,'rightId':1851,'usageCount':2,'lastUsedAt':1234567,'isPhrase':False,'baseScore':4500,'explicitCount':1,'penaltyCount':0,'isManualScore':True,'lastUsedEventSeq':42}
RULE={'version':2,'rules':[{'nodes':[{'word':'猫'},{'word':'が','leftId':12}], 'adjustment':-3000}]}
class Tests(unittest.TestCase):
 def command(self,tool,*args,ok=True):
  result=subprocess.run([sys.executable,str(tool),*map(str,args)],capture_output=True,text=True);self.assertEqual(result.returncode==0,ok,result.stderr)
 def write(self,p,v):p.write_text(json.dumps(v,ensure_ascii=False),encoding='utf-8');return p
 def read(self,p):return json.loads(p.read_text(encoding='utf-8'))
 def test_json_roundtrip(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);a=p/'import';b=p/'export';c=p/'again'
   ng=[{'id':1,'yomi':'ねこ','tango':'猫','matchMode':'PARTIAL'}];romaji=[{'name':'custom','mapData':{'ka':{'first':'か','second':2}},'isActive':True,'autoN':False,'autoSokuon':False}];settings={'version':2,'entries':[{'key':'prediction_aggressiveness_preference','type':'string','value':'standard'}],'shortcutIds':['example']};learn={'formatVersion':2,'lastEventSeq':100,'entries':[LEARN]}
   args=[]
   for k,v in [('user',[USER]),('learning',learn),('ng',ng),('romaji',romaji),('ngram',RULE),('settings',settings)]:args+=['--'+k,self.write(p/(k+'.json'),v)]
   self.command(IMPORT,*args,'--output',a);self.command(EXPORT,'--source',a,'--output',b)
   for f,v in [('user_dictionary_backup.txt',[USER]),('learned_dictionary_backup.json',learn),('ng_words.json',ng),('romaji_maps_backup.json',romaji),('ngram_rules.json',RULE),('settings_backup.json',settings)]:self.assertEqual(self.read(b/f),v)
   self.assertEqual((a/'android-ngram-rules.tsv').read_text().strip(),'2\t-3000\t732b\t-1\t-1\t304c\t12\t-1')
   self.command(IMPORT,'--user',b/'user_dictionary_backup.txt','--learning',b/'learned_dictionary_backup.json','--ngram',b/'ngram_rules.json','--output',c)
   for f in ('android-user-dictionary.tsv','learning-v2.tsv','android-ngram-rules.tsv'):self.assertEqual((a/f).read_bytes(),(c/f).read_bytes())
 def test_modified_rows(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);a=p/'import';b=p/'out';self.command(IMPORT,'--user',self.write(p/'u',[USER]),'--learning',self.write(p/'l',{'formatVersion':2,'lastEventSeq':100,'entries':[LEARN]}),'--output',a)
   f=a/'android-user-dictionary.tsv';f.write_text(f.read_text(encoding='utf-8').replace('1000','1234')+'ねこ\t1851\t1851\t500\t猫\n',encoding='utf-8')
   f=a/'learning-v2.tsv';f.write_text(f.read_text().replace('\t777\n','\t888\n'),encoding='utf-8');self.command(EXPORT,'--source',a,'--output',b)
   u=self.read(b/'user_dictionary_backup.txt');self.assertEqual(u[0],dict(USER,posScore=1234));self.assertEqual(u[1]['word'],'猫');l=self.read(b/'learned_dictionary_backup.json');self.assertEqual(l['entries'][0]['score'],888);self.assertEqual(l['entries'][0]['lastUsedAt'],1234567);self.assertEqual(l['lastEventSeq'],100)
 def test_template_copy(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);db=p/'room.db';a=p/'import';b=p/'out'
   with closing(sqlite3.connect(db)) as c, c:
    c.executescript('PRAGMA user_version=56; CREATE TABLE user_word(id INTEGER PRIMARY KEY AUTOINCREMENT,word TEXT NOT NULL,reading TEXT NOT NULL,posIndex INTEGER NOT NULL,posScore INTEGER NOT NULL, UNIQUE(word,reading)); CREATE TABLE untouched(value TEXT); INSERT INTO untouched VALUES ("keep"); CREATE TABLE room_master_table(id INTEGER PRIMARY KEY, identity_hash TEXT); INSERT INTO room_master_table VALUES(42,"fixture");');c.execute('INSERT INTO user_word VALUES(?,?,?,?,?)',tuple(USER.values()))
   original=db.read_bytes();self.command(IMPORT,'--db',db,'--output',a);f=a/'android-user-dictionary.tsv';f.write_text(f.read_text(encoding='utf-8').replace('1000','2500'),encoding='utf-8');self.command(EXPORT,'--source',a,'--template-db',db,'--output',b)
   self.assertEqual(db.read_bytes(),original)
   with closing(sqlite3.connect(b/'android-room-migrated.db')) as c:
    self.assertEqual(c.execute('SELECT id,posScore FROM user_word').fetchall(),[(7,2500)]);self.assertEqual(c.execute('SELECT * FROM untouched').fetchone(),('keep',));self.assertEqual(c.execute('SELECT identity_hash FROM room_master_table').fetchone(),('fixture',));self.assertEqual(c.execute('PRAGMA integrity_check').fetchone(),('ok',))
 def test_reject_and_ngram_limit(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);a=p/'a';a.mkdir();(a/'android-user-dictionary.tsv').write_text('すみれ\t12\t29\t1000\t菫\n',encoding='utf-8');self.command(EXPORT,'--source',a,'--output',p/'out',ok=False);self.assertFalse((p/'out').exists());self.command(IMPORT,'--ngram',self.write(p/'n',{'version':2,'rules':RULE['rules']*33}),'--output',p/'bad',ok=False);self.assertFalse((p/'bad').exists())
 def test_system_zip_preserve(self):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);z=p/'orig.zip';a=p/'a';b=p/'b'
   with zipfile.ZipFile(z,'w') as f:
    for n in ('yomi','tango','token','pos_table'):f.writestr(n+'_system_user_dictionary.dat',b'fixture-not-real-dat')
    f.writestr('entries_system_user_dictionary.json',json.dumps([dict(yomi='ねこ',tango='猫',leftId=12,rightId=29,score=1000)]))
   self.command(IMPORT,'--system-user-zip',z,'--output',a);self.command(EXPORT,'--source',a,'--output',b);self.assertEqual(z.read_bytes(),(b/'system_user_dictionary_original.zip').read_bytes())
if __name__=='__main__':unittest.main(verbosity=2)
