#pragma once
#include <cstdint>
#include <istream>
#include <optional>
#include <string_view>
#include <array>
// Authenticode may append an aligned certificate table after the original payload.
// Return the actual payload end, never an offset outside the executable.
namespace sumire_payload {
inline bool read(std::istream& in,std::uint64_t size,std::uint64_t offset,void* data,std::size_t count){if(offset>size||count>size-offset)return false;in.clear();in.seekg(static_cast<std::streamoff>(offset));return static_cast<bool>(in.read(static_cast<char*>(data),static_cast<std::streamsize>(count)));}
inline std::optional<std::uint32_t> le(std::istream& in,std::uint64_t size,std::uint64_t offset,std::size_t count){std::array<unsigned char,4> bytes{};if(count>bytes.size()||!read(in,size,offset,bytes.data(),count))return {};std::uint32_t v=0;for(size_t i=0;i<count;++i)v|=std::uint32_t(bytes[i])<<(8*i);return v;}
inline constexpr std::string_view magic="SUMIRE_PAYLOAD1";
inline std::optional<std::uint64_t> findEnd(std::istream& in,std::uint64_t size){
 auto matches=[&](std::uint64_t end){std::array<char,magic.size()> b{};return end>=magic.size()+8&&read(in,size,end-magic.size(),b.data(),b.size())&&std::string_view(b.data(),b.size())==magic;};
 if(matches(size))return size;
 auto mz=le(in,size,0,2),pe=le(in,size,60,4);if(!mz||*mz!=0x5a4d||!pe)return {};std::uint64_t h=*pe;
 auto signature=le(in,size,h,4),optSize=le(in,size,h+20,2);if(!signature||*signature!=0x4550||!optSize)return {};auto opt=h+24;auto kind=le(in,size,opt,2);if(!kind)return {};std::uint64_t dir=*kind==0x10b?96:*kind==0x20b?112:0;if(!dir||*optSize<dir+40||opt>size||*optSize>size-opt)return {};
 auto count=le(in,size,opt+dir-4,4),cert=le(in,size,opt+dir+32,4),certSize=le(in,size,opt+dir+36,4);
 if(!count||*count<5||!cert||!certSize||!*certSize||*cert<opt+*optSize||*cert%8||*cert>size||*certSize!=size-*cert)return {};
 for(std::uint64_t padding=0;padding<8&&padding<=*cert;++padding){auto end=std::uint64_t(*cert)-padding;if(matches(end))return end;if(!end)break;auto byte=le(in,size,end-1,1);if(!byte||*byte!=0)break;}
 return {};
}
}
