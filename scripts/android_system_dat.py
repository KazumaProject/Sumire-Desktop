"""Android system user dictionary DAT/ZIP bridge. Python 3.10+, Java 17+ for binary work."""
import pathlib, tempfile, subprocess, zipfile, shutil, json, collections
STEMS=('yomi','tango','token','pos_table')
REQUIRED=tuple(s+'_system_user_dictionary.dat' for s in STEMS)
META='meta_system_user_dictionary.dat'
ENTRIES='entries_system_user_dictionary.json'
LIMIT=64*1024*1024
JAVA=pathlib.Path(__file__).resolve().parents[1]/'tools/SystemDictionaryDat.java'
def run_java(mode,a,b):
    java=shutil.which('java')
    if not java: raise ValueError('Java 17+ required for compiled Android DAT conversion; JSON migration does not require Java')
    result=subprocess.run([java,'-Xmx768m','-Dfile.encoding=UTF-8',str(JAVA),mode,str(a),str(b)],capture_output=True,text=True,encoding='utf-8',errors='replace',timeout=180)
    if result.returncode: raise ValueError('DAT conversion failed: '+result.stderr[-2000:])
def rows_from_dat(directory):
    with tempfile.TemporaryDirectory(prefix='sumire-dat-') as d:
        tsv=pathlib.Path(d)/'decoded.tsv';run_java('decode',directory,tsv)
        result=[]
        for line in tsv.read_text(encoding='utf-8').rstrip('\n').split('\n'):
            y,l,r,c,w=line.split('\t');result.append(dict(yomi=y,tango=w,leftId=int(l),rightId=int(r),score=int(c)))
        return result
def signature(rows):
    return collections.Counter((r['yomi'],r['tango'],r['leftId'],r['rightId'],r['score']) for r in rows)
def read_zip(path, verify=False):
    """JSON-only legacy archives are allowed. Binary-only archives are decoded.
    If JSON is present it remains authoritative for metadata; verify DAT separately on request.
    """
    if pathlib.Path(path).stat().st_size>256*1024*1024: raise ValueError('system ZIP exceeds 256 MiB')
    with zipfile.ZipFile(path) as z:
        allowed=set(REQUIRED+(META,ENTRIES)); selected={}
        for i in z.infolist():
            if i.is_dir():continue
            name=i.filename.rsplit('/',1)[-1]
            if name not in allowed:continue
            if name in selected or i.file_size>LIMIT:raise ValueError('duplicate or oversized system ZIP entry')
            selected[name]=i
        if sum(i.file_size for i in selected.values())>256*1024*1024:raise ValueError('system ZIP expanded size exceeds limit')
        entries=json.loads(z.read(selected[ENTRIES]).decode('utf-8-sig')) if ENTRIES in selected else None
        if entries is not None and not verify:return entries
        if not all(n in selected for n in REQUIRED):raise ValueError('complete DAT set required for binary decode/verification')
        with tempfile.TemporaryDirectory(prefix='sumire-dat-') as d:
            folder=pathlib.Path(d)
            for n in REQUIRED:
                with z.open(selected[n]) as src,(folder/n).open('wb') as dst:shutil.copyfileobj(src,dst)
            decoded=rows_from_dat(folder)
            if entries is not None:
                if signature(entries)!=signature(decoded):raise ValueError('entries JSON and compiled DAT disagree; rebuild from authoritative JSON or resolve mismatch')
                return entries
            return decoded
def build_zip(rows, target):
    if not rows: raise ValueError('empty dictionary cannot be compiled by Android')
    if target.exists():raise ValueError('compiled ZIP destination exists')
    with tempfile.TemporaryDirectory(prefix='sumire-dat-') as d:
        folder=pathlib.Path(d);tsv=folder/'entries.tsv';dat=folder/'dat'
        with tsv.open('w',encoding='utf-8',newline='\n') as f:
            for r in rows:
                for k in ('yomi','tango'):
                    if not isinstance(r[k],str) or any(c in r[k] for c in '\r\n\t\0'):raise ValueError('invalid dictionary text')
                for k in ('leftId','rightId','score'):
                    if type(r[k]) is not int:raise ValueError('invalid dictionary integer')
                f.write('\t'.join(str(r[k]) for k in ('yomi','leftId','rightId','score','tango'))+'\n')
        run_java('build',tsv,dat)
        if signature(rows)!=signature(rows_from_dat(dat)):raise ValueError('compiled dictionary verification mismatch')
        # Keep metadata when available; supply Room defaults for binary-only input.
        entries=[dict({'id':0,'createdAt':0,'updatedAt':0},**r) for r in rows]
        with zipfile.ZipFile(target,'x',compression=zipfile.ZIP_DEFLATED) as z:
            for n in REQUIRED+(META,):z.write(dat/n,n)
            z.writestr(ENTRIES,json.dumps(entries,ensure_ascii=False).encode('utf-8'))
