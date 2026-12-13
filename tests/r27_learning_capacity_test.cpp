#include "AndroidLearning.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
int main(int argc, char** argv)
{
    assert(argc == 2);
    const auto dir = std::filesystem::path(argv[1]);
    std::filesystem::create_directories(dir);
    std::ofstream(dir/"learning.enabled") << "high\n";
    const auto file = dir/"learning-v2.tsv";
    {
        std::ofstream out(file);
        out << "#event-seq\t8000\n";
        for (int i=0; i<8000; ++i) {
            out << "3042\t" << std::hex << (0x4e00+i) << std::dec
                << "\t-\t1\t0\t0\t" << i << "\t4500\t" << (i==7999?2:0)
                << "\t" << (i==7998?1:0) << (i==0?"\t-1\t-1\t1\t500":"") << "\n";
            if(i<6000) out << "3042\t" << std::hex << (0x4e00+i)
                << std::dec << "\t524d\t1\t0\t0\t0\t4500\t0\t0\n";
        }
        out << "#prune-writes\t48\t49\n";
    }
    AndroidLearning learner(dir);
    learner.Remember(L"い", L"新規", true, L"");
    std::vector<LexiconEntry> matches;
    AndroidLearning(dir).LookupExact(L"あ", &matches);
    assert(matches.size()==8000);
    learner.Remember(L"う", L"次", true, L"新規");
    AndroidLearning reload(dir);
    reload.LookupExact(L"あ", &matches);
    assert(matches.size()==6998 && matches.front().wordCost==500);
    std::ifstream in(file);
    std::string line;
    int words=0,pairs=0;
    bool footer=false;
    while (std::getline(in,line)) {
        if(line.find("#prune-writes\t0\t0")==0) footer=true;
        if(line.empty() || line.front()=='#')continue;
        if(line.find("\t-\t")!=std::string::npos) {
            ++words;
            assert(line.find("3042\t6d3f\t")!=0 && line.find("3042\t6d3e\t")!=0);
        } else ++pairs;
    }
    in.close();
    assert(footer && words==7000 && pairs==5000);
    std::filesystem::remove(file);
    AndroidLearning session(dir);
    session.Remember(L"あす",L"明日",true,L"");
    session.Remember(L"とうきょうへいく",L"東京へ行く",true,L"明日",4500,true,-1,-1,
        {{L"とうきょうへ",L"東京へ"},{L"いく",L"行く"}});
    session.LookupExact(L"いく",&matches);
    assert(matches.size()==1 && matches.front().surface==L"行く");
    session.LookupExact(L"とうきょうへいく",&matches);
    assert(matches.size()==1);
    session.Remember(L"ひと",L"人",true,L"東京へ行く");
    auto next=session.ZeroQuery(L"人");
    assert(next.empty());
    session.Remember(L"あす",L"明日",true,L"");
    next=session.ZeroQuery(L"明日");
    assert(next.size()==2);
    session.ResetContext();
    assert(session.ZeroQuery(L"明日").empty());
    std::ifstream stored(file);
    pairs=0;
    while(std::getline(stored,line))
        if(!line.empty() && line.front()!='#' && line.find("\t-\t")==std::string::npos)++pairs;
    assert(pairs==4);
    stored.close();
    session.Remember(L"かい",L"貝",true,L"ここ");
    session.ObserveEdit(L"ここ");
    session.Remember(L"かい",L"会",true,L"ここ");
    session.LookupExact(L"かい",&matches);
    assert(matches.size()==1 && matches.front().surface==L"会");
    session.Remember(L"かい",L"階",true,L"ここ");
    session.ObserveEdit(L"ここ");
    session.Remember(L"そら",L"空",true,L"ここ");
    session.LookupExact(L"かい",&matches);
    assert(matches.size()==2);
    std::cout << "pruning, manual entries, phrase, segment and contextual prediction passed\n";
    std::filesystem::remove_all(dir);
}
