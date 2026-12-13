#!/usr/bin/env python3
"""Sumire Desktop -> Android 1.7.182 JSON backups / optional Room template copy."""
import argparse, json, pathlib, sqlite3, tempfile, shutil, time, hashlib, importlib.util
from contextlib import closing
import android_system_dat as dat
spec=importlib.util.spec_from_file_location('android_import',pathlib.Path(__file__).with_name('android-data-import.py'))
imp=importlib.util.module_from_spec(spec);spec.loader.exec_module(imp)
FILES={'templates':'android-templates.json','user':'android-user-dictionary.tsv','system_user':'android-system-user-dictionary.tsv','learning':'learning-v2.tsv','order':'candidate-order.tsv','ng':'ng-words.tsv','romaji':'android-romaji.tsv','settings':'tail-prediction.mode','ngram':'android-ngram-rules.tsv'}
NAMES={'templates':'user_template_backup.txt','user':'user_dictionary_backup.txt','system_user':'entries_system_user_dictionary.json','learning':'learned_dictionary_backup.json','bigram':'learn_bigram_table.json','order':'candidate_order_override.json','ng':'ng_words.json','romaji':'romaji_maps_backup.json','settings':'settings_backup.json','ngram':'ngram_rules.json','sequence':'learn_event_seq_meta.json'}
KEYS={'templates':('reading','word'),'user':('reading','word'),'system_user':('yomi','tango','leftId','rightId'),'learning':('input','out'),'bigram':('prevOut','nextInput','nextOut'),'order':('input','scope','candidate'),'ng':('yomi','tango','matchMode'),'romaji':('name',),'sequence':('id',)}
for kind in imp.HISTORY:
    FILES[kind]='android-'+kind+'.json'
    NAMES[kind]=imp.TABLES[kind]+'.json'
def dump(p,v): p.write_text(json.dumps(v,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
def load_rows(p,hash_reading=False):
    if p.stat().st_size>imp.LIMIT: raise ValueError(f'oversized {p.name}')
    return [x.split('\t') for x in p.read_text(encoding='utf-8-sig').splitlines() if x and (not x.startswith('#') or (hash_reading and '\t' in x))]
def num(s,lo=-2**31,hi=2**31-1): return imp.integer(int(s),lo,hi)
def unhex(s): return imp.field(bytes.fromhex(s).decode('utf-16-be'),256)
def fingerprint(p): return hashlib.sha256(p.read_bytes()).hexdigest()
def records(data,k):
    v=data.get(k,[])
    return imp.learn_envelope(v)[0] if k=='learning' else imp.ngram_records(v) if k=='ngram' else imp.romaji_rows(v) if k=='romaji' else imp.rows(v)
def key(k,r): return tuple(r.get(f,'EXACT_INPUT' if f=='scope' else 'PARTIAL' if f=='matchMode' else None) for f in KEYS[k])
def merge(k,old,new):
    before={key(k,r):r for r in old};return imp.unique([dict(before.get(key(k,r),{}),**r) for r in new],lambda r:key(k,r))
def score(r,seq,strength):
    import math
    profiles={'high':(800,30,14,0,0,900,250,550,650,3400,2600,150,1,900),'medium':(1400,14,7,400,150,450,120,400,400,2100,1500,80,2,1100),'low':(2000,7,3,150,60,180,50,240,220,1050,650,0,2147483647,1300)}
    if r['isManualScore']: return r['score']
    minimum,wd,pd,we,pe,eb,ib,fw,ew,wc,pc,recent,mu,pen=profiles[strength];phrase=r['isPhrase'];days=max(0,(time.time()-r['lastUsedAt']/1000)/86400) if r['lastUsedAt'] else 0
    decay=.5**(days/(pd if phrase else wd));half=pe if phrase else we
    if half and seq and r['lastUsedEventSeq']: decay=min(decay,.5**(max(0,seq-r['lastUsedEventSeq'])/half))
    bonus=min(pc if phrase else wc,int(((eb if r['explicitCount'] else ib)+fw*math.log1p(r['usageCount'])+ew*math.log1p(r['explicitCount']))*decay))
    rec=int((1-days)*recent) if recent and r['usageCount']>=mu and r['lastUsedAt'] and days<1 and not r['penaltyCount'] else 0
    return max(minimum,r['baseScore']-max(0,bonus+rec-pen*r['penaltyCount']))
def export(src,archive,strength):
    bundle=imp.read_json(src/'android-migration-source.json') if (src/'android-migration-source.json').exists() else {}
    old=bundle.get('data',{}); hashes=bundle.get('sha256',{}); warnings=[]; changed=[]
    if archive:
        old={k:imp.read_json(archive/(k+'.json')) for k in NAMES if (archive/(k+'.json')).exists()};hashes={}
        # Recover R25 projection, including original timestamps and unsupported fields.
        with tempfile.TemporaryDirectory() as d:
            temp=pathlib.Path(d);imp.convert(old,temp);hashes={name:fingerprint(temp/name) for name in FILES.values() if (temp/name).exists()}
    data=dict(old)
    def active(k):
        p=src/FILES[k]
        if not p.exists():
            if k in old: warnings.append(f'{k}: runtime file missing; original archive retained (not treated as deletion)')
            return False
        if hashes.get(p.name)==fingerprint(p): return False
        changed.append(k);return True
    for k in imp.HISTORY:
        if active(k) or (k=='clipboard' and (src/FILES[k]).exists()):
            data[k]=imp.history_rows(k,imp.read_json(src/FILES[k]))
    if active('templates'):
        data['templates']=imp.template_rows(imp.read_json(src/FILES['templates']))
    for k in ('user','system_user'):
        if not active(k): continue
        out=[]
        for row in load_rows(src/FILES[k],hash_reading=True):
            if len(row)!=5: raise ValueError('invalid dictionary row')
            y,l,r,c,w=row;l=num(l,0,2671);r=num(r,0,2671);c=num(c,-32768,32767);imp.field(y,128);imp.field(w,256)
            if k=='user':
                if l!=r or l not in imp.POS: raise ValueError('user dictionary POS cannot be represented; use system user dictionary')
                out.append(dict(reading=y,word=w,posIndex=imp.POS.index(l),posScore=c))
            else: out.append(dict(yomi=y,tango=w,leftId=l,rightId=r,score=c))
        data[k]=merge(k,records(old,k),out)
    if active('learning'):
        p=src/FILES['learning'];seq=0;unigrams=[];bigrams=[]
        if p.stat().st_size>imp.LIMIT: raise ValueError('learning file too large')
        for line in p.read_text(encoding='utf-8-sig').splitlines():
            if not line: continue
            a=line.split('\t')
            if a[0]=='#prune-writes':
                if len(a)!=3: raise ValueError('invalid prune counters')
                num(a[1],0,49);num(a[2],0,49)
                continue
            if a[0]=='#event-seq': seq=max(seq,num(a[1],0,10**12));continue
            if len(a) not in (7,10,12,14,16): raise ValueError('invalid learning record')
            y,w=('' if a[0]=='-' and a[2]!='-' else unhex(a[0])),unhex(a[1]);usage=num(a[3],1,2**31-1 if a[2]!='-' else 1000000);explicit=num(a[4],0,usage);ts=num(a[5],0,int(time.time())+86400)*1000;event=num(a[6],0,10**12);seq=max(seq,event)
            if a[2]!='-':
                row=dict(prevOut=unhex(a[2]),nextInput=y,nextOut=w,usageCount=usage,lastUsedAt=ts)
                if len(a)==16:
                    rid=num(a[14],0,2**31-1)
                    if rid:row['id']=rid
                    row['lastUsedAt']+=num(a[15],0,999)
                bigrams.append(row)
                continue
            if len(a)==16:raise ValueError('unexpected pair metadata')
            base,pen,phrase=(num(a[7],2500,7500),num(a[8],0,5),bool(num(a[9],0,1))) if len(a)>=10 else (4500,0,False)
            left,right=(num(a[10],-1,2671),num(a[11],-1,2671)) if len(a)>=12 else (-1,-1)
            if (left==-1)!=(right==-1): raise ValueError('partial connection ID')
            manual=bool(num(a[12],0,1)) if len(a)==14 else False
            unigrams.append(dict(input=y,out=w,usageCount=usage,explicitCount=explicit,lastUsedAt=ts,lastUsedEventSeq=event,baseScore=base,penaltyCount=pen,isPhrase=phrase,leftId=None if left==-1 else left,rightId=None if right==-1 else right,isManualScore=manual,score=num(a[13],0,32767) if manual else base))
        for r in unigrams:r['score']=score(r,seq,strength)
        # Keep subsecond timestamps and exact original score for rows whose projected attributes did not change.
        for k,rs in [('learning',unigrams),('bigram',bigrams)]:
            orig={key(k,r):r for r in records(old,k)}
            for r in rs:
                o=orig.get(key(k,r))
                if k=='learning' and o and o.get('lastUsedAt',0)//1000==r['lastUsedAt']//1000: r['lastUsedAt']=o.get('lastUsedAt',0)
                if k=='learning' and not r['isManualScore'] and o and all(o.get(f)==r[f] for f in r if f not in ('score','lastUsedAt')) and o.get('lastUsedAt',0)==r['lastUsedAt']: r['score']=o.get('score',r['score'])
        data['learning']={'formatVersion':2,'lastEventSeq':seq,'entries':merge('learning',records(old,'learning'),unigrams)}
        data['bigram']=merge('bigram',records(old,'bigram'),bigrams);data['sequence']=[dict(id=1,lastEventSeq=seq)]
        warnings.append('Changed learning rows: nonmanual score recomputed using desktop decay; Android runtime may rank differently.')
    if active('order'):
        rs=[];now=int(time.time()*1000)
        oldmap={key('order',r):r for r in records(old,'order')}
        for scope,y,w,rank in load_rows(src/FILES['order']):
            if scope not in ('EXACT_INPUT','LEXICAL_UNIT'):raise ValueError('invalid order scope')
            r=dict(scope=scope,input=imp.field(y),candidate=imp.field(w,1024),rank=num(rank,0,1000000));o=oldmap.get(key('order',r),{});r.update(createdAt=o.get('createdAt',now),updatedAt=o.get('updatedAt',now) if o.get('rank')==r['rank'] else now);rs.append(r)
        data['order']=merge('order',records(old,'order'),rs)
    if active('ng'):
        rs=[]
        for a in load_rows(src/FILES['ng']):
            if len(a)==3 and a[0]=='EXACT':rs.append(dict(matchMode='EXACT',yomi=imp.field(a[1]),tango=imp.field(a[2])))
            elif len(a)==2 and a[0]=='PARTIAL':
                prior=[r for r in records(old,'ng') if r.get('tango')==a[1] and r.get('matchMode','PARTIAL') in ('PARTIAL',None)]
                if not prior: raise ValueError('new PARTIAL NG word has no Android reading; add yomi to source archive before export')
                rs.extend(prior)
            else: raise ValueError('invalid NG row')
        data['ng']=merge('ng',records(old,'ng'),list({key('ng',r):r for r in rs}.values()))
    if active('romaji'):
        maps=records(old,'romaji');selected=bundle.get('romaji_name');matching=[r for r in maps if imp.romaji_name_of(r)==selected] if selected else [r for r in maps if imp.romaji_bool(r.get('isActive',False))]
        if not matching and len(maps)==1:matching=maps
        if len(matching)>1:raise ValueError('ambiguous active romaji map')
        m=dict(matching[0]) if matching else dict(name='Sumire Desktop',isActive=True,isDeletable=True,autoN=True,autoSokuon=True)
        entries={}
        for line in (src/FILES['romaji']).read_text(encoding='utf-8-sig').splitlines():
            if line.startswith('# SUMIRE_ANDROID_ROMAJI_V1'):
                tag,n,s=line.split('\t');m['autoN']=bool(num(n,0,1));m['autoSokuon']=bool(num(s,0,1));break
        m['name']=imp.romaji_name_of(m)
        for a,b,c in load_rows(src/FILES['romaji']):
            if a in entries:raise ValueError('duplicate romaji key')
            entries[imp.field(a,64)]={'first':imp.field(b,128),'second':num(c,1,2**31-1)}
        m['mapData']=entries;data['romaji']=[r for r in maps if imp.romaji_name_of(r)!=m['name']]+[m]
    if active('settings'):
        v=(src/FILES['settings']).read_text(encoding='utf-8-sig').strip()
        if v not in ('conservative','standard','aggressive'):raise ValueError('invalid tail mode')
        settings=dict(old.get('settings',{'version':2,'entries':[]}));entries=[r for r in settings['entries'] if r['key']!='prediction_aggressiveness_preference'];entries.append({'key':'prediction_aggressiveness_preference','type':'string','value':v});settings['entries']=entries;data['settings']=settings
    if active('ngram'):
        rs=[]
        for a in load_rows(src/FILES['ngram']):
            n=num(a[0],2,5);adj=num(a[1],-10000,10000)
            if len(a)!=2+3*n:raise ValueError('invalid N-gram record')
            nodes=[]
            for i in range(n):
                w,l,r=a[2+3*i:5+3*i];l=num(l,-1,2671);r=num(r,-1,2671);node={}
                if w!='-':node['word']=unhex(w)
                if l>=0:node['leftId']=l
                if r>=0:node['rightId']=r
                nodes.append(node)
            rs.append(dict(nodes=nodes,adjustment=adj))
        if len(rs)>32:raise ValueError('too many N-gram rules')
        data['ngram']=dict(version=2,rules=rs)
    return data,changed,warnings

def db_copy(template,target,data,changed):
    # Actual Room template is required; never fabricate Room's identity hash/schema.
    src=pathlib.Path(template).resolve()
    if not src.is_file():raise ValueError('template DB missing')
    with (closing(sqlite3.connect(src.as_uri()+'?mode=ro',uri=True)) as a,
          closing(sqlite3.connect(target)) as b, b):
        a.execute('PRAGMA query_only=ON');a.backup(b)
        if b.execute('PRAGMA user_version').fetchone()[0]!=56:raise ValueError('Room template version must be 56')
        b.execute('PRAGMA foreign_keys=ON');b.execute('PRAGMA trusted_schema=OFF')
        names={r[0] for r in b.execute("SELECT name FROM sqlite_master WHERE type='table'")}
        for k,t in imp.TABLES.items():
            if k not in data:continue
            if t not in names:raise ValueError('template missing '+t)
            rs=records(data,k);cols={r[1]:r for r in b.execute(f'PRAGMA table_info("{t}")')}
            old_rows=[dict(zip(cols,r)) for r in b.execute(f'SELECT * FROM "{t}"')] # schema column order
            original={key(k,r):r for r in old_rows} if k in KEYS else {}
            b.execute(f'DELETE FROM "{t}"')
            for r in rs:
                v=dict(original.get(key(k,r),{}) if k in KEYS else {},**r)
                if k in KEYS and key(k,r) not in original and k not in ('sequence','bigram'):v.pop('id',None)
                args={c:(json.dumps(v[c],ensure_ascii=False) if isinstance(v[c],(dict,list)) else v[c]) for c in cols if c in v}
                if not args:raise ValueError('empty row '+t)
                fields=','.join('"'+c+'"' for c in args);marks=','.join('?' for _ in args)
                b.execute(f'INSERT INTO "{t}" ({fields}) VALUES ({marks})',tuple(args.values()))
        if b.execute('PRAGMA integrity_check').fetchone()[0]!='ok' or b.execute('PRAGMA foreign_key_check').fetchone():raise ValueError('DB integrity failure')
        b.commit()

def export_romaji_map(r):
    out=dict(r);out['name']=imp.romaji_name_of(r)
    m=r.get('mapData',r.get('map',r.get('data')));m=json.loads(m) if isinstance(m,str) else m
    if not isinstance(m,dict):raise ValueError('invalid romaji map for export')
    # Android MapTypeConverter requires an object for each pair, not an array.
    out['mapData']={k:({'first':imp.romaji_rule(v,k)[0],'second':imp.romaji_rule(v,k)[1]} if isinstance(v,list) else v) for k,v in m.items()}
    return out

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--source',type=pathlib.Path,required=True);p.add_argument('--archive',type=pathlib.Path);p.add_argument('--output',type=pathlib.Path,required=True);p.add_argument('--template-db');p.add_argument('--compile-system-zip',action='store_true');p.add_argument('--strength',choices=['low','medium','high'],default='high');a=p.parse_args();target=a.output.resolve()
    if target.exists():raise ValueError('output must be new')
    data,changed,warnings=export(a.source,a.archive,a.strength)
    if not data:raise ValueError('no supported data')
    target.parent.mkdir(parents=True,exist_ok=True);temp=pathlib.Path(tempfile.mkdtemp(prefix='.sumire-export-',dir=target.parent))
    try:
        for k,v in data.items():
            if k not in NAMES:continue
            if k=='learning':
                rs,seq=imp.learn_envelope(v);seq=max(seq,max((r.get('lastUsedEventSeq',0) for r in rs),default=0),max((r.get('lastEventSeq',0) for r in data.get('sequence',[])),default=0));v={'formatVersion':2,'lastEventSeq':seq,'entries':rs}
            if k=='templates':v=imp.template_rows(v)
            if k=='ngram':v=imp.ngram_backup(v)
            if k=='learning':
                v['entries']=[dict(r,**{f:bool(r[f]) for f in ('isManualScore','isPhrase') if f in r}) for r in v['entries']]
            if k=='romaji':
                v=[dict(r,**{f:imp.romaji_bool(r[f]) for f in ('isActive','isDeletable','autoN','autoSokuon') if f in r}) for r in imp.romaji_rows(v)]
            if k=='romaji':
                v=[export_romaji_map(r) for r in imp.rows(v)]
            if k=='clipboard':
                for r in v:
                    if 'desktopText' not in r and 'desktopPng' not in r:continue
                    folder=temp/'clipboard-files'
                    folder.mkdir(exist_ok=True)
                    body=r.pop('desktopText').encode('utf-8') if r['itemType']=='TEXT' else imp.base64.b64decode(r.pop('desktopPng'),validate=True)
                    with (folder/imp.clipboard_filename(r)).open('xb') as file:file.write(body)
            dump(temp/NAMES[k],v)
        original_zip=a.source/'android-original-system.zip'
        if original_zip.exists() and 'system_user' in data and 'system_user' not in changed:
            import zipfile
            bundle=imp.read_json(a.source/'android-migration-source.json') if (a.source/'android-migration-source.json').exists() else {}
            required={'yomi_system_user_dictionary.dat','tango_system_user_dictionary.dat','token_system_user_dictionary.dat','pos_table_system_user_dictionary.dat'}
            if bundle.get('sha256',{}).get(original_zip.name)==fingerprint(original_zip):
                with zipfile.ZipFile(original_zip) as z:
                    if required.issubset(z.namelist()):shutil.copyfile(original_zip,temp/'system_user_dictionary_original.zip')
        if a.template_db:db_copy(a.template_db,temp/'android-room-migrated.db',data,changed)
        if a.compile_system_zip:
            if 'system_user' not in data:raise ValueError('no system user dictionary to compile')
            dat.build_zip(imp.rows(data['system_user']),temp/'system_user_dictionary.zip')
        elif 'system_user' in data: warnings.append('Use --compile-system-zip to rebuild the Android DAT ZIP (Java 17+). DB output requires matching Room environment.')
        warnings.append('Bigram/order/sequence/system user JSON are interchange records, not confirmed app UI import formats; use Room template copy where appropriate.')
        dump(temp/'export-report.json',dict(changed=changed,warnings=warnings,counts={k:len(v) if isinstance(v,list) else len(v.get('entries',[])) for k,v in data.items()}));temp.rename(target)
    finally:
        if temp.exists():shutil.rmtree(temp)
if __name__=='__main__':main()
