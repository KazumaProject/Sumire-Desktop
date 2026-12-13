#!/usr/bin/env python3
"""Offline Android 1.7.182 -> Sumire Desktop R25 data migration. Python 3.10+ stdlib."""
import base64, re
import argparse, json, sqlite3, pathlib, tempfile, shutil, time, zipfile, hashlib
from contextlib import closing
import android_system_dat as dat
POS=(1851,578,2194,12,29,433,2589,2591,2594,2642,2657,1)
TABLES={'symbols':'clicked_symbol_history','clipboard':'clipboard_history','prompts':'gemma_prompt_template','templates':'user_template','system_user':'system_user_dictionary_entry','user':'user_word','learning':'learn_table','bigram':'learn_bigram_table','order':'candidate_order_override','ng':'ng_word','romaji':'romaji_maps','ngram':'ngram_rule','sequence':'learn_event_seq_meta'}
LIMIT=64*1024*1024

def read_json(p):
    p=pathlib.Path(p)
    if p.stat().st_size>LIMIT: raise ValueError('JSON exceeds 64 MiB')
    return json.loads(p.read_text(encoding='utf-8-sig'))
def integer(v,lo,hi):
    if type(v) is not int or not lo<=v<=hi: raise ValueError(f'invalid integer: {v!r}')
    return v
def field(v,limit=512):
    if not isinstance(v,str) or not v or any(c in v for c in '\0\r\n\t') or len(v.encode('utf-16-le'))//2>limit: raise ValueError('invalid or unsupported text field')
    return v
def hx(v): return field(v,256).encode('utf-16-be').hex()
def rows(v):
    if not isinstance(v,list) or len(v)>200000 or any(not isinstance(r,dict) for r in v): raise ValueError('expected bounded array of records')
    return v
def unique(rs,key):
    result={}
    for r in rs:
        k=key(r)
        if k in result: raise ValueError('duplicate record; resolve before import')
        result[k]=r
    return list(result.values())
def write_lines(out,name,lines):
    (out/name).write_text(''.join(l+'\n' for l in lines),encoding='utf-8',newline='\n')
def tsv(*args): return '\t'.join(map(str,args))
def load_db(path):
    p=pathlib.Path(path).resolve()
    if not p.is_file(): raise ValueError('DB does not exist')
    # No immutable=1: SQLite must see any accompanying WAL. Never modify the source.
    with closing(sqlite3.connect(p.as_uri()+'?mode=ro',uri=True)) as db, db:
        db.row_factory=sqlite3.Row
        db.execute('PRAGMA query_only=ON'); db.execute('PRAGMA trusted_schema=OFF'); db.execute('BEGIN')
        names={r[0] for r in db.execute("SELECT name FROM sqlite_master WHERE type='table'")}
        data={k:rows([dict(r) for r in db.execute('SELECT * FROM "'+t+'" LIMIT 200001')]) for k,t in TABLES.items() if t in names}
        if not data: raise ValueError('no recognized Android Room tables')
        return data,db.execute('PRAGMA user_version').fetchone()[0],sorted(names-set(TABLES.values()))
def learn_envelope(v):
    if isinstance(v,list): return rows(v),0
    if not isinstance(v,dict) or v.get('formatVersion')!=2: raise ValueError('unknown learning format')
    return rows(v['entries']),integer(v.get('lastEventSeq',0),0,10**12)
def ngram_records(v):
    if isinstance(v,list):
        return rows(v)
    if not isinstance(v,dict): raise ValueError('invalid N-gram backup')
    if v.get('version')==2: rules=rows(v['rules'])
    elif 'version' not in v and ('twoNodeRules' in v or 'threeNodeRules' in v):
        rules=[dict(nodes=[r['prev'],r['current']],adjustment=r['adjustment']) for r in rows(v.get('twoNodeRules',[]))]+[dict(nodes=[r['first'],r['second'],r['third']],adjustment=r['adjustment']) for r in rows(v.get('threeNodeRules',[]))]
    else: raise ValueError('unknown N-gram backup version')
    result=[]
    for r in rules:
        ns=rows(r['nodes']);n=integer(len(ns),2,5);row={'nodeCount':n,'adjustment':integer(r['adjustment'],-10000,10000)}
        for i in range(1,6):
            node=ns[i-1] if i<=n else {};row.update({f'node{i}Word':node.get('word') or '',f'node{i}LeftId':-1 if node.get('leftId') is None else node['leftId'],f'node{i}RightId':-1 if node.get('rightId') is None else node['rightId']})
        result.append(row)
    return result

def ngram_backup(v):
    result=[]
    for r in ngram_records(v):
        nodes=[]
        for i in range(1,integer(r['nodeCount'],2,5)+1):
            node={};w=r[f'node{i}Word'];l=integer(r[f'node{i}LeftId'],-1,2671);rr=integer(r[f'node{i}RightId'],-1,2671)
            if w:node['word']=field(w,256)
            if l>=0:node['leftId']=l
            if rr>=0:node['rightId']=rr
            nodes.append(node)
        result.append(dict(nodes=nodes,adjustment=integer(r['adjustment'],-10000,10000)))
    return dict(version=2,rules=result)

def romaji_rows(v):
    if isinstance(v,dict): v=next((v[k] for k in ('maps','romajiMaps','romaji_maps','items','list') if k in v),[v])
    return rows(v)
def romaji_bool(v):
    if type(v) is bool: return v
    if type(v) is int and v in (0,1): return bool(v)
    if v in ('true','false'): return v=='true'
    raise ValueError('invalid romaji boolean')
def romaji_name_of(r): return r.get('name',r.get('mapName',r.get('title')))
def romaji_rule(v,key):
    if isinstance(v,list) and len(v)==2: kana,consume=v
    elif isinstance(v,dict):
        kana=next((v[k] for k in ('kana','first','c') if k in v),None)
        if kana is None: kana=next((x for x in v.values() if isinstance(x,str) and x.strip()),None)
        consume=next((v[k] for k in ('consume','second','d') if k in v),None)
        if consume is None: consume=next((x for x in v.values() if type(x) is int or isinstance(x,str) and x.lstrip('-').isdecimal()),len(key.encode('utf-16-le'))//2)
    else: raise ValueError('invalid romaji mapping')
    if isinstance(consume,str) and consume.lstrip('-').isdecimal(): consume=int(consume)
    return field(kana,128),max(1,integer(consume,-2**31,2**31-1))
def normalize_romaji_key(key):
    return ''.join(chr(ord(c)-0xfee0) if 0xff01<=ord(c)<=0xff5e else c for c in key)
def template_rows(value):
    entries=unique(rows(value),lambda r:(r['reading'],r['word']))
    for r in entries:
        if set(r)-{'id','word','reading','posIndex','posScore'}: raise ValueError('unknown template field')
        if field(r['reading'],128).startswith('\ufeff'): raise ValueError('invalid template reading')
        body=r['word']
        if not isinstance(body,str) or not body or '\0' in body or len(body.encode('utf-16-le'))>65534: raise ValueError('invalid template body')
        integer(r.get('id',0),0,2**31-1)
        integer(r['posIndex'],0,2**31-1)
        integer(r['posScore'],-2**31,2**31-1)
    return sorted(entries,key=lambda r:r.get('id',0))

HISTORY=('symbols','clipboard','prompts')
def history_rows(k,value,folder=None):
    result=[]
    budget=LIMIT
    for item in unique(rows(value),lambda r:r['id']):
        r=dict(item)
        integer(r['id'],0,2**63-1)
        def text(name,limit=32767):
            v=r[name]
            if not isinstance(v,str) or '\0' in v or len(v.encode('utf-16-le'))>limit*2:raise ValueError('invalid '+name)
        if k!='prompts':integer(r['timestamp'],0,2**63-1)
        if k=='symbols':
            if r['mode'] not in ('EMOJI','EMOTICON','SYMBOL'):raise ValueError('invalid symbol mode')
            field(r['symbol'],256)
        elif k=='clipboard':
            if r['itemType'] not in ('TEXT','IMAGE'):raise ValueError('invalid clipboard type')
            text('preview');field(r['contentPath'],4096)
            if folder:
                name=clipboard_filename(r)
                p=folder/name
                if p.is_file():
                    if p.is_symlink() or p.resolve().parent!=folder.resolve() or p.stat().st_size>min(8*1024*1024,budget):raise ValueError('invalid clipboard file')
                    data=p.read_bytes()
                    budget-=len(data)
                    if r['itemType']=='TEXT':r['desktopText']=data.decode('utf-8')
                    else:r['desktopPng']=base64.b64encode(data).decode('ascii')
            if 'desktopText' in r:text('desktopText',4*1024*1024)
            if 'desktopPng' in r:
                data=base64.b64decode(r['desktopPng'],validate=True)
                if not data.startswith(b'\x89PNG\r\n\x1a\n') or len(data)>8*1024*1024:raise ValueError('invalid clipboard PNG')
        else:
            text('title');text('prompt')
            for name in ('createdAt','updatedAt'):integer(r[name],0,2**63-1)
            integer(r['sortOrder'],-2**31,2**31-1)
            if r.get('inputModality','TEXT') not in ('TEXT','IMAGE','AUDIO'):raise ValueError('invalid input modality')
        for name in ('isPinned','isEnabled','isBuiltIn','showInActionMenu'):
            if name in r:
                if r[name] not in (0,1):raise ValueError('invalid boolean')
                r[name]=bool(r[name])
        result.append(r)
    return result

def clipboard_filename(r):
    name=r['contentPath'].split('/')[-1]
    suffix='.txt' if r['itemType']=='TEXT' else '.png'
    if not re.fullmatch(r'clipboard_[A-Za-z0-9_-]{1,128}\.(txt|png)',name) or not name.endswith(suffix):
        raise ValueError('invalid clipboard basename')
    return name

def convert(data,out,romaji_name=None,clipboard_files=None):
    warnings=[]; counts={}; archive=out/'android-source'; archive.mkdir()
    for k,v in data.items(): (archive/(k+'.json')).write_text(json.dumps(v,ensure_ascii=False,indent=2),encoding='utf-8')
    for k in HISTORY:
        if k not in data:continue
        items=history_rows(k,data[k],clipboard_files)
        if k=='clipboard':
            missing=sum('desktopText' not in r and 'desktopPng' not in r for r in items)
            if missing:warnings.append(f'{missing} clipboard files missing, previews only')
        payload=json.dumps(items,ensure_ascii=False,separators=(',',':')).encode('utf-8')
        if len(payload)>LIMIT:raise ValueError('history exceeds 64 MiB')
        (out/('android-'+k+'.json')).write_bytes(payload)
        counts[k]=len(items)
    if 'templates' in data:
        templates=template_rows(data['templates'])
        payload=json.dumps(templates,ensure_ascii=False,separators=(',',':')).encode('utf-8')
        if len(payload)>LIMIT: raise ValueError('templates exceed 64 MiB')
        (out/'android-templates.json').write_bytes(payload)
        counts['templates']=len(templates)
    if 'user' in data:
        rs=unique(rows(data['user']),lambda r:(r['reading'],r['word'])); lines=['# SUMIRE_ANDROID_COST_V1']
        for r in rs:
            pos=integer(r['posIndex'],0,len(POS)-1); cid=POS[pos]
            lines.append(tsv(field(r['reading'],128),cid,cid,integer(r['posScore'],-32768,32767),field(r['word'],256)))
        write_lines(out,'android-user-dictionary.tsv',lines); counts['user']=len(rs)
    if 'system_user' in data:
        rs=unique(rows(data['system_user']),lambda r:(r['yomi'],r['tango'],r['leftId'],r['rightId']))
        lines=['# SUMIRE_ANDROID_COST_V1']
        for r in rs:
            lines.append(tsv(field(r['yomi'],128),integer(r['leftId'],0,2671),integer(r['rightId'],0,2671),integer(r['score'],-32768,32767),field(r['tango'],256)))
        write_lines(out,'android-system-user-dictionary.tsv',lines);counts['system_user']=len(rs)
    seq=0
    if 'sequence' in data:
        seq=max((integer(r['lastEventSeq'],0,10**12) for r in rows(data['sequence'])),default=0)
    if 'learning' in data or 'bigram' in data:
        rs,declared=learn_envelope(data.get('learning',[])); seq=max(seq,declared); lines=[]
        for r in sorted(unique(rs,lambda r:(r['input'],r['out'])),key=lambda r:r.get('id') or 0):
            reading=field(r['input'],128)
            if not all('\u3041'<=c<='\u309f' or c=='ー' for c in reading): raise ValueError('learning reading outside desktop supported kana range')
            usage=integer(r.get('usageCount',1),0,1000000) or 1; explicit=min(usage,max(0,integer(r.get('explicitCount',0),-2**31,2**31-1)))
            event=integer(r.get('lastUsedEventSeq',0),0,10**12); seq=max(seq,event)
            score=integer(r.get('score',3000),-32768,32767); base=integer(r.get('baseScore',0),-2**31,2**31-1); base=max(2500,min(7500,base if base>0 else score))
            ts=integer(r.get('lastUsedAt',0),0,(int(time.time())+86400)*1000)//1000
            left,right=r.get('leftId'),r.get('rightId'); manual=int(bool(r.get('isManualScore',False)))
            if manual and score<0: raise ValueError('negative manual score unsupported; source not modified')
            if (left is None)!=(right is None): raise ValueError('partial connection ID not supported')
            left,right=(-1,-1) if left is None else (integer(left,0,2671),integer(right,0,2671))
            lines.append(tsv(hx(reading),hx(r['out']),'-',usage,explicit,ts,event,base,min(5,max(0,integer(r.get('penaltyCount',0),-2**31,2**31-1))),int(bool(r.get('isPhrase',False))),left,right,manual,max(0,score)))
        counts['learning']=len(lines)
        # Bigram rows remain separate by context; do not invent unigram history.
        for r in sorted(unique(rows(data.get('bigram',[])),lambda r:(r['prevOut'],r['nextInput'],r['nextOut'])),key=lambda r:r.get('id') or 0):
            reading=r['nextInput']
            stamp=integer(r.get('lastUsedAt',0),0,(int(time.time())+86400)*1000)
            row_id=integer(r.get('id') or 0,0,2**31-1)
            lines.append(tsv(hx(reading) if reading!='' else '-',hx(r['nextOut']),hx(r['prevOut']),integer(r.get('usageCount',1),1,2**31-1),0,stamp//1000,0,4500,0,0,-1,-1,0,0,row_id,stamp%1000))
        counts['bigram']=len(lines)-counts['learning']
        if len(lines)>200000: raise ValueError('more than 200000 learning records; no silent truncation')
        if counts['learning']>8000 or counts['bigram']>6000:
            warnings.append('Rows preserved on import. Desktop will prune over-limit learning after 50 writes per type.')
        write_lines(out,'learning-v2.tsv',['#event-seq\t'+str(seq)]+lines)
    if 'order' in data:
        rs=unique(rows(data['order']),lambda r:(r['input'],r.get('scope','EXACT_INPUT'),r['candidate'])); lines=[]
        if len(rs)>4096: raise ValueError('too many candidate order rows')
        for r in rs:
            scope=r.get('scope','EXACT_INPUT')
            if scope not in ('EXACT_INPUT','LEXICAL_UNIT'): raise ValueError('unknown candidate scope')
            lines.append(tsv(scope,field(r['input']),field(r['candidate'],1024),integer(r['rank'],0,1000000)))
        write_lines(out,'candidate-order.tsv',lines);counts['order']=len(rs)
    if 'ng' in data:
        rs=rows(data['ng']); lines=[]
        if len(rs)>4096: raise ValueError('too many NG rows')
        for r in rs:
            mode=r.get('matchMode','PARTIAL'); y=field(r['yomi']); w=field(r['tango'])
            if mode not in ('PARTIAL','EXACT',None): raise ValueError('unknown NG mode')
            lines.append(tsv('EXACT',y,w) if mode=='EXACT' else tsv('PARTIAL',w))
        write_lines(out,'ng-words.tsv',lines);counts['ng']=len(rs)
    if 'romaji' in data:
        rs=romaji_rows(data['romaji']); matches=[r for r in rs if romaji_name_of(r)==romaji_name] if romaji_name else [r for r in rs if romaji_bool(r.get('isActive',False))]
        if not matches and len(rs)==1 and not romaji_name: matches=rs
        if len(matches)!=1: warnings.append('Romaji map not activated: select one with --romaji-name. All maps archived.')
        else:
            r=matches[0]; m=r.get('mapData',r.get('map',r.get('data'))); m=json.loads(m) if isinstance(m,str) else m
            if not isinstance(m,dict) or not m or len(m)>32768: raise ValueError('invalid romaji map')
            lines=[tsv('# SUMIRE_ANDROID_ROMAJI_V1',int(romaji_bool(r.get('autoN',True))),int(romaji_bool(r.get('autoSokuon',True))))]; normalized={}
            for k,v in m.items():
                key=field(k,64); kana,consume=romaji_rule(v,key); nk=''.join(c.lower() if 'A'<=c<='Z' else c for c in normalize_romaji_key(key))
                if key.startswith('#') or key!=key.strip() or kana!=kana.strip(): raise ValueError('romaji TSV cannot represent this key/value')
                if nk in normalized and normalized[nk]!=(kana,consume): raise ValueError('conflicting half/full-width romaji rules')
                normalized[nk]=(kana,consume);lines.append(tsv(key,kana,consume))
            write_lines(out,'android-romaji.tsv',lines);counts['romaji']=len(lines)-1
            warnings.append('Imported romaji autoN/autoSokuon applied to Desktop raw-input conversion; explicit desktop map path takes precedence.')
    if 'settings' in data:
        settings=data['settings']
        if not isinstance(settings,dict) or settings.get('version') not in (1,2): raise ValueError('unsupported settings backup')
        prefs={r['key']:r.get('value') for r in rows(settings['entries'])}
        mode=prefs.get('prediction_aggressiveness_preference')
        if mode in ('conservative','standard','aggressive'):
            write_lines(out,'tail-prediction.mode',[mode]);counts['settings_mapped']=1
        strength=prefs.get('learn_dictionary_strength_preference')
        if prefs.get('learn_dictionary_preference') is False: strength='off'
        elif strength is None and prefs.get('learn_dictionary_preference') is True: strength='high'
        if strength in ('off','low','medium','high'): warnings.append('Android learning strength: '+strength+'; apply explicitly with set-ime-learning.ps1 (not auto-enabled).')
        warnings.append('Other settings archived only; runtime mapping not implemented.')
    if 'ngram' in data:
        rules=ngram_backup(data['ngram'])['rules'];lines=[]
        if len(rules)>32: raise ValueError('desktop custom N-gram limit: 32 rules; no silent truncation')
        for r in rules:
            parts=[len(r['nodes']),r['adjustment']]
            for node in r['nodes']:parts.extend([hx(node['word']) if 'word' in node else '-',node.get('leftId',-1),node.get('rightId',-1)])
            lines.append(tsv(*parts))
        write_lines(out,'android-ngram-rules.tsv',lines);counts['ngram']=len(lines)
    for name,max_bytes in [('learning-v2.tsv',LIMIT),('android-romaji.tsv',4*1024*1024),('candidate-order.tsv',1024*1024),('ng-words.tsv',4*1024*1024),('android-user-dictionary.tsv',LIMIT),('android-system-user-dictionary.tsv',LIMIT)]:
        p=out/name
        if p.exists() and (p.stat().st_size>max_bytes or any(len(l.encode('utf-8'))>4096 for l in p.read_text(encoding='utf-8').splitlines())): raise ValueError(name+' exceeds desktop limits')
    return {'counts':counts,'warnings':warnings}
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--db');p.add_argument('--system-user-zip');p.add_argument('--system-user-dat-dir',type=pathlib.Path);p.add_argument('--verify-system-dat',action='store_true');p.add_argument('--output',required=True,type=pathlib.Path);p.add_argument('--romaji-name')
    for k in ('symbols','clipboard','prompts','templates','user','system_user','learning','bigram','order','ng','romaji','ngram','settings'): p.add_argument('--'+k.replace('_','-'))
    p.add_argument('--clipboard-files',type=pathlib.Path)
    a=p.parse_args();data={};meta={}
    if a.db: data,version,other=load_db(a.db);meta={'room_version':version,'unmapped_tables':other}
    for k in ('symbols','clipboard','prompts','templates','user','system_user','learning','bigram','order','ng','romaji','ngram','settings'):
        if getattr(a,k):
            if k in data: raise ValueError('DB and JSON overlap: '+k)
            data[k]=read_json(getattr(a,k))
    if a.system_user_zip or a.system_user_dat_dir:
        if 'system_user' in data or (a.system_user_zip and a.system_user_dat_dir): raise ValueError('overlapping system user dictionaries')
        data['system_user']=dat.read_zip(a.system_user_zip,a.verify_system_dat) if a.system_user_zip else dat.rows_from_dat(a.system_user_dat_dir)
    if not data: p.error('provide --db or JSON input')
    target=a.output.resolve()
    if target.exists(): raise ValueError('output must be a new directory; no overwrite')
    target.parent.mkdir(parents=True,exist_ok=True)
    temp=pathlib.Path(tempfile.mkdtemp(prefix='.sumire-import-',dir=target.parent))
    try:
        report=convert(data,temp,a.romaji_name,a.clipboard_files);report.update(meta)
        if a.system_user_zip and not a.verify_system_dat: report['warnings'].append('If entries JSON is present, it is authoritative; original DAT/JSON agreement has not been checked. Recompile for verified output.')
        if a.system_user_zip:
            original=pathlib.Path(a.system_user_zip)
            if original.stat().st_size>256*1024*1024: raise ValueError('system ZIP exceeds 256 MiB')
            shutil.copyfile(original,temp/'android-original-system.zip')
        bundle={'data':data,'romaji_name':a.romaji_name,'sha256':{f.name:hashlib.sha256(f.read_bytes()).hexdigest() for f in temp.iterdir() if f.is_file()}}
        (temp/'android-migration-source.json').write_text(json.dumps(bundle,ensure_ascii=False,indent=2),encoding='utf-8')
        if (temp/'android-migration-source.json').stat().st_size>LIMIT: raise ValueError('combined migration archive exceeds 64 MiB')
        (temp/'import-report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
        temp.rename(target); print(json.dumps(report,ensure_ascii=False,indent=2))
    finally:
        if temp.exists(): shutil.rmtree(temp)
if __name__=='__main__': main()
