#pragma once
#include <filesystem>
#include <fstream>
#include <string>
#include <cstddef>
// Read only a bounded snapshot. Oversized lines are discarded, not partially parsed.
class BoundedTextFile {
    std::ifstream stream_; std::size_t remaining_; bool exhausted_=false;
public:
    BoundedTextFile(const std::filesystem::path& path,std::size_t maxBytes):stream_(path,std::ios::binary),remaining_(maxBytes) {
        std::error_code ec; auto n=std::filesystem::file_size(path,ec); if(ec||n>maxBytes) exhausted_=true;
    }
    bool Next(std::string& line,std::size_t maxLine) {
        line.clear(); if(exhausted_)return false;
        while(remaining_) {
            int ch=stream_.get();if(ch==std::char_traits<char>::eof()){exhausted_=true;return !line.empty()&&!stream_.bad();}
            --remaining_; if(ch=='\n')return true;
            if(line.size()<maxLine){line.push_back(static_cast<char>(ch));continue;}
            // discard remainder of overlong line, then return an empty record
            while(remaining_){ch=stream_.get();if(ch==std::char_traits<char>::eof()){exhausted_=true;break;}--remaining_;if(ch=='\n')break;}
            line.clear();return true;
        }
        exhausted_=true;return stream_.peek()==std::char_traits<char>::eof()&&!line.empty();
    }
};
