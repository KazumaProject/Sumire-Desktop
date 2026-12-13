#include "PayloadFooter.h"
#include <sstream>
#include <cassert>
#include <iostream>
using namespace sumire_payload;
int main(){
 auto check=[](const std::string& data){std::istringstream in(data,std::ios::binary);return findEnd(in,data.size());};
 auto put=[](std::string& s,size_t p,std::uint32_t v,size_t n){for(size_t i=0;i<n;++i)s[p+i]=static_cast<char>((v>>(8*i))&255);};
 std::string raw(512,'\0');raw+=std::string(8,'\0')+std::string(magic);assert(check(raw)==raw.size());assert(!check("abc"));
 for(auto kind:{0x10b,0x20b})for(unsigned pad=0;pad<8;++pad){std::string exe(512,'\0');put(exe,0,0x5a4d,2);put(exe,60,128,4);put(exe,128,0x4550,4);put(exe,148,240,2);put(exe,152,kind,2);size_t dir=kind==0x10b?96:112;put(exe,152+dir-4,16,4);while((exe.size()+8+magic.size()+pad)%8)exe+='x';exe+=std::string(8,'\0')+std::string(magic);auto end=exe.size();exe.append(pad,'\0');auto cert=exe.size();put(exe,152+dir+32,cert,4);put(exe,152+dir+36,32,4);exe.append(32,'c');assert(check(exe)==end);auto bad=exe;put(bad,152+dir+36,33,4);assert(!check(bad));bad=exe;bad[end-1]='!';assert(!check(bad));}
 std::cout<<"Unsigned footer, PE32/PE32+ certificate alignment and invalid-range checks passed\n";
}
