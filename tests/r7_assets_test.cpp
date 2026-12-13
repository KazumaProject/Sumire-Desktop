#include "android-native/session_native.h"
#include "android-native/kana_typo_neon.h"
#include "MozcSystemLexicon.h"
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <limits>
using namespace converter_native;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
static void write(const std::filesystem::path& p,const std::vector<uint8_t>& b){std::ofstream f(p,std::ios::binary);f.write(reinterpret_cast<const char*>(b.data()),b.size());}
static void put(std::vector<uint8_t>& b,size_t offset,uint32_t x){std::memcpy(b.data()+offset,&x,4);}
static std::vector<uint8_t> read(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
int main(int argc,char** argv){
 auto dir=std::filesystem::temp_directory_path()/("sumire-r7-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));std::filesystem::create_directories(dir);
 struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code ec;std::filesystem::remove_all(p,ec);}} cleanup{dir};
 auto root=std::filesystem::path(argv[1]);auto mode=argc>2?std::string(argv[2]):"all";
 if(mode=="all"||mode=="lex"){
  NativeLexicalVocab v;NativeLexicalScorer s;auto path=dir/"lex.bin";auto data=read(root/"android-runtime/lattice/lex_bigram_int8.bin");check(!data.empty(),"asset missing");check(v.loadFromSlxbFile(root/"android-runtime/lattice/lex_bigram_int8.bin",s),"valid lexical asset rejected");
  auto truncated=data;truncated.resize(32);write(path,truncated);check(!v.loadFromSlxbFile(path,s),"truncated lexical accepted");
  auto bad=data;put(bad,16,3);write(path,bad);check(!v.loadFromSlxbFile(path,s),"bad hash size accepted");
  bad=data;put(bad,12,0xffffffff);write(path,bad);check(!v.loadFromSlxbFile(path,s),"negative dimension accepted");
  bad=data;put(bad,24,0x7f800000);write(path,bad);check(!v.loadFromSlxbFile(path,s),"infinite PPMI accepted");
  bad=data;put(bad,32+65536*10,0xffffffff);write(path,bad);check(!v.loadFromSlxbFile(path,s),"invalid exact key accepted");
  uint64_t hashes[]={1,2};int16_t ids[]={0,1};check(!v.loadFromTables(hashes,ids,2),"full hash table accepted");
  // A malformed segmenter must not overflow its flattened bit index.
  NativeMozcSegmenter seg;int32_t left[]={0},right[]={65535},boundary[]={0,0};uint8_t bits[]={0};
  check(!seg.load(std::numeric_limits<int32_t>::max(),left,1,right,1,bits,1,boundary,2),"invalid segmenter index accepted");
  right[0]=0;check(seg.load(1,left,1,right,1,bits,1,boundary,2)&&!seg.isBoundary(0,0),"valid segmenter rejected");
 }
 if(mode=="all"||mode=="typo"){
  auto data=read(root/"android-runtime/kana_typo_flick_v4/model_v4_int8.bin");kana_typo::KanaTypoV4Engine t;check(t.loadFromMemory(data.data(),data.size()),"valid typo model rejected");
  auto bad=data;put(bad,28,0);check(!t.loadFromMemory(bad.data(),bad.size()),"zero FF dimension accepted");
  bad=data;put(bad,40,0xffffffff);check(!t.loadFromMemory(bad.data(),bad.size()),"invalid BOS accepted");
  bad=data;put(bad,64,0x7fc00000);check(!t.loadFromMemory(bad.data(),bad.size()),"NaN weight accepted");
  bad=data;bad.resize(64);put(bad,8,0xffffffff);check(!t.loadFromMemory(bad.data(),bad.size()),"huge header accepted");
  bad=data;bad.pop_back();check(!t.loadFromMemory(bad.data(),bad.size()),"truncated model accepted");
 }
 if(mode=="all"||mode=="mozc"){
  auto rejected=[&](){try{MozcSystemLexicon lex(dir);return !lex.IsLoaded();}catch(const std::exception&){return true;}};
  for(auto name:{"yomi_termid.louds","tango.louds","token_array.bin","pos_table.bin"})write(dir/name,{});
  check(rejected(),"empty binary dictionary accepted");
  auto good=root/"mozc";for(auto name:{"yomi_termid.louds","tango.louds","token_array.bin","pos_table.bin"})std::filesystem::copy_file(good/name,dir/name,std::filesystem::copy_options::overwrite_existing);
  auto data=read(dir/"token_array.bin");put(data,0,0xffffffff);write(dir/"token_array.bin",data);check(rejected(),"oversized token count accepted");
  data=read(good/"token_array.bin");data.pop_back();write(dir/"token_array.bin",data);check(rejected(),"truncated token array accepted");
 }
 std::cout<<"R7 asset integrity checks passed ("<<mode<<")\n";
}
