#include "../src/model.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace dp;
int main(int argc,char** argv){
 auto bytes=[](std::string_view s){return Bytes(s.begin(),s.end());};
 auto ansi=[](std::string_view s){return std::string(s);};
 std::string raw="MeMpAd.1";raw+='\0';raw+="/quick";raw+='\0';raw+='\1';raw+="根\t$FEEDF5";raw+='\0';raw+="中文\r\ncontent";raw+='\0';raw+='\2';raw+="子";raw+='\0';raw+="code";raw+='\0';raw+='\1';raw+="Other";raw+='\0';raw+='\0';
 auto b=importLegacy(bytes(raw),ansi);assert(b.pages.size()==3&&b.selected==1&&b.pages[0].title=="根"&&b.pages[0].legacyMeta=="$FEEDF5");
 b.pages[1].rtf="{\\rtf1 test}";auto encoded=serialize(b);assert(serialize(deserialize(encoded))==encoded);
 for(size_t n=0;n<encoded.size();n++){try{deserialize(Bytes(encoded.begin(),encoded.begin()+n));assert(false);}catch(const std::runtime_error&){}}
 auto orig=serialize(b);try{moveSubtree(b,0,1,2);assert(false);}catch(const std::runtime_error&){}assert(serialize(b)==orig);
 assert(moveSubtree(b,1,3,2)==2);assert(b.pages[2].title=="子"&&parent(b,2)==1);
 assert(!utf8("\xED\xA0\x80")&&!utf8("\xC0\x80")&&utf8("中文😀"));
 for(int i=1;i<argc;i++){std::ifstream f(argv[i],std::ios::binary);Bytes d((std::istreambuf_iterator<char>(f)),{});auto x=importLegacy(d,ansi);assert(serialize(deserialize(serialize(x)))==serialize(x));std::cout<<argv[i]<<": "<<x.pages.size()<<" pages\n";}
 std::cout<<"All model tests passed\n";
}
