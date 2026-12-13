"""Compare the original Kotlin policy and C++ on identical primary-hypothesis features.
No numeral/style/alternate hypotheses, no real model or full IME pipeline in this test."""
import pathlib,random,subprocess,tempfile
p=pathlib.Path(__file__).resolve().parent; root=p.parents[1]
r=random.Random(24182); cases=[]
for j in range(1000):
 n=r.randrange(2,13); ext=r.randrange(2); right=r.randrange(2) if ext else 0; length=r.randrange(1,25); lines=[f'{n} {ext} {right} {length}']
 for i in range(n):
  ch=r.randrange(4); cost=r.randrange(-1000,16000); edit=round(r.uniform(.5,3.5),2) if ch==3 else 0; extra=r.randrange(1,5) if ch==2 and r.randrange(3)==0 else 0; pin=int(r.randrange(10)==0 and ch==0); stand=int(ch==0 and r.randrange(8)==0); score=round(r.uniform(-30,0),2);lines.append(f'{ch} {cost} {edit} {extra} {pin} {stand} {score}')
 cases.append('\n'.join(lines))
data='\n'.join(cases)+'\n'
with tempfile.TemporaryDirectory() as d:
 jar=pathlib.Path(d)/'oracle.jar'; exe=pathlib.Path(d)/'cpp'
 subprocess.run(['kotlinc',*map(str,p.glob('*.kt')),'-include-runtime','-d',str(jar)],check=True)
 subprocess.run(['g++','-std=c++17','-O2','-I',str(root),str(p/'driver.cpp'),'-o',str(exe)],check=True)
 a=subprocess.run(['java','-jar',str(jar)],input=data,text=True,capture_output=True,check=True).stdout.splitlines();b=subprocess.run([str(exe)],input=data,text=True,capture_output=True,check=True).stdout.splitlines()
 assert len(a)==len(b)==len(cases),(len(a),len(b))
 bad=[i for i,(x,y) in enumerate(zip(a,b)) if x!=y]; print(f'Original Kotlin fusion vs C++: {len(cases)-len(bad)}/{len(cases)} complete ranking matches');
 for i in bad[:5]:print(cases[i],a[i],b[i],sep='\n')
 if bad:raise SystemExit(1)
