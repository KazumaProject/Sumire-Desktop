#include "android-native/system_ngram_native.h"
#include <filesystem>
#include <fstream>
#include <vector>
#include <iostream>
#include <stdexcept>
#include <limits>
#include <random>
static void check(bool x,const char* m){if(!x)throw std::runtime_error(m);}
static void set(std::vector<uint8_t>& b,size_t off,uint32_t n){for(int i=0;i<4;i++)b.at(off+i)=static_cast<uint8_t>(n>>(8*i));}
static uint32_t get(const std::vector<uint8_t>& b,size_t off){uint32_t n=0;for(int i=0;i<4;i++)n|=uint32_t(b.at(off+i))<<(8*i);return n;}
int main(int argc,char** argv){
 check(argc==2,"dictionary path");std::ifstream f(std::filesystem::path(argv[1])/"system_ngram.dat",std::ios::binary);std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)),{});check(b.size()>80,"asset missing");
 auto load=[](const auto& a){converter_native::PackedSystemNgramTable t;return t.load(a.data(),a.size(),false);};
 check(load(b),"valid ngram rejected");auto m=b;set(m,8,0x7fffffff);check(!load(m),"overflowing rule count accepted");m=b;set(m,24,0x7fffffff);check(!load(m),"huge key size accepted");
 // First record is length-prefixed. A malformed 5-byte varint must not wrap.
 m=b;auto off=get(m,52);for(int i=0;i<4;i++)m.at(off+i)=0xff;m.at(off+4)=0x07;check(!load(m),"oversized record accepted");
 m=b;for(int i=0;i<4;i++)m.at(off+i)=0x80;m.at(off+4)=0x10;check(!load(m),"overflowed varint accepted");
 std::mt19937 rng(62);for(int i=0;i<200;i++){m=b;for(int j=0;j<3;j++)m[rng()%m.size()]^=uint8_t(1u<<(rng()%8));(void)load(m);}
 std::cout<<"R6 ngram: five deterministic checks and 200 mutation cases\n";
}
