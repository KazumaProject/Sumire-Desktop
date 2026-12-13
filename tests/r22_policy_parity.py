#!/usr/bin/env python3
"""Compare two actual Android Kotlin ranking policies with the C++ port.
Usage: python tests/r22_policy_parity.py /path/to/JapaneseKeyboard-1.7.182.zip
Requires kotlinc, java, and a C++17 compiler (CXX or c++). Only the Candidate API
used by the policies is stubbed. This is not an Android full-engine comparison.
"""
import os, pathlib, random, subprocess, sys, tempfile, zipfile
ROOT = pathlib.Path(__file__).resolve().parent.parent
PACKAGE = 'com.kazumaproject.markdownhelperkeyboard.converter.candidate'
STUB = '''package %s
const val CANDIDATE_TYPE_PARTIAL: Byte = 5
const val CANDIDATE_TYPE_LEARNED_DICTIONARY: Byte = 34
const val CANDIDATE_TYPE_USER_DICTIONARY: Byte = 28
const val CANDIDATE_TYPE_USER_TEMPLATE: Byte = 46
const val CANDIDATE_TYPE_TEXT_MACRO: Byte = 52
enum class CandidateDictionaryOrigin { LEARNED_DICTIONARY, USER_DICTIONARY, USER_TEMPLATE }
data class Candidate(val string: String, val correctionMask: Int, val type: Byte = 1, val dictionaryOrigins: Set<CandidateDictionaryOrigin> = emptySet())
object ConversionCorrection { const val NONE=0; const val OMISSION=1; const val JAPANESE_FLICK=2; const val TAIL_PREDICTION=4 }
''' % PACKAGE
KOTLIN = '''package %s
fun main(args: Array<String>) {
    java.io.File(args[0]).forEachLine { line ->
        val f=line.split("\\t"); val c=f.drop(3).map { x -> val p=x.split(":"); Candidate(p[0],p[1].toInt(),when(p[2].toInt()){4->28;8->34;else->1}.toByte()) }
        val out=if(f[0]=="Q") CleanOmissionQuotaPolicy.prioritize(c,f[1].toInt(),f[2].toInt()) else ExactInputCandidatePromotionPolicy.promote(f[1],c)
        println(out.joinToString("|"){it.string})
    }
}
''' % PACKAGE
CPP = r'''#include "AndroidLayer2Merge.h"
#include <codecvt>
#include <locale>
#include <fstream>
#include <iostream>
#include <sstream>
int main(int argc,char** argv){std::ifstream f(argv[1]);std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> cv;std::string line;while(std::getline(f,line)){std::vector<std::string> fields;std::stringstream ss(line);std::string v;while(std::getline(ss,v,'\t'))fields.push_back(v);ConversionResult r;for(size_t i=3;i<fields.size();++i){std::stringstream item(fields[i]);std::string surf,mask,source;std::getline(item,surf,':');std::getline(item,mask,':');std::getline(item,source,':');ConversionCandidate c;c.surface=cv.from_bytes(surf);c.correctionMask=std::stoi(mask);c.sourceMask=std::stoi(source);r.candidates.push_back(c);}if(fields[0]=="Q")android_layer2::prioritizeCleanOmission(r.candidates,std::stoul(fields[1]),std::stoul(fields[2]));else android_layer2::promoteExactInput(cv.from_bytes(fields[1]),r);for(size_t i=0;i<r.candidates.size();++i){if(i)std::cout<<"|";std::cout<<cv.to_bytes(r.candidates[i].surface);}std::cout<<"\n";}}
'''
def main():
    rng=random.Random(2217182); cases=[]
    for _ in range(200):
        names=['台子で','第ずで','第ずデ','第ず出','大豆で','台図で','代図で','大図で','大豆デ','台子出','合計','寝具']
        rng.shuffle(names); names=names[:rng.randint(1,len(names))]
        masks=[rng.choice([0,0,1,1,2,3,4]) for _ in names]
        cases.append(['Q',str(rng.randrange(1,9)),str(rng.randrange(1,6))]+[f'{n}:{m}:1' for n,m in zip(names,masks)])
    for _ in range(200):
        q=rng.choice(['はい','え','し','ての','なにこれ？','にほんご','あ','か？'])
        names=['候補A','候補B','候補C',q,'候補D','候補E'];rng.shuffle(names);names=names[:rng.randint(1,len(names))]
        cases.append(['E',q,'0']+[f'{n}:0:{rng.choice([1,1,4,8])}' for n in names])
    with tempfile.TemporaryDirectory() as d:
        d=pathlib.Path(d); inputs=d/'inputs.tsv';inputs.write_text('\n'.join('\t'.join(c) for c in cases)+'\n',encoding='utf-8')
        with zipfile.ZipFile(sys.argv[1]) as z:
            for basename in ['CleanOmissionQuotaPolicy.kt','ExactInputCandidatePromotionPolicy.kt']:
                matches=[p for p in z.namelist() if '/src/main/java/' in p and p.endswith('/'+basename)];assert len(matches)==1,matches
                (d/basename).write_bytes(z.read(matches[0]))
        (d/'Stub.kt').write_text(STUB,encoding='utf-8');(d/'Main.kt').write_text(KOTLIN,encoding='utf-8');(d/'main.cpp').write_text(CPP,encoding='utf-8')
        subprocess.run(['kotlinc',*map(str,d.glob('*.kt')),'-include-runtime','-d',str(d/'policy.jar')],check=True)
        subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-O2','-I',str(ROOT),str(d/'main.cpp'),'-o',str(d/'policy')],check=True)
        k=subprocess.check_output(['java','-jar',str(d/'policy.jar'),str(inputs)],encoding='utf-8').splitlines();c=subprocess.check_output([str(d/'policy'),str(inputs)],encoding='utf-8').splitlines()
        assert len(k)==len(c)==len(cases)
        for i,(a,b) in enumerate(zip(k,c)):
            if a!=b: raise AssertionError((i,cases[i],a,b))
        print('CleanOmissionQuotaPolicy: 200/200 exact order matches')
        print('ExactInputCandidatePromotionPolicy: 200/200 exact order matches')
        print('Scope: synthetic common Candidate fields, not full Android engine parity')
if __name__=='__main__':main()
