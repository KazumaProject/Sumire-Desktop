#pragma once
#include <functional>
#include <string>
namespace desktop_zenz {
bool load(const std::string&,int threads=4,int gpu_layers=0);
void close();
std::string generate(const std::string& left,const std::string& right,const std::string& reading,const std::string& profile={},const std::string& topic={},const std::string& style={},const std::string& preference={},const std::function<bool()>& cancelled={});
std::string evaluate(const std::string& left,const std::string& right,const std::string& reading,const std::string& draft);
std::string prompt_for_test(const std::string&,const std::string&,const std::string&);
}
