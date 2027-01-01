#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace dp {
inline constexpr size_t MaxFile = 64u*1024u*1024u, MaxPages=100000;
using Bytes = std::vector<uint8_t>;
struct Page { uint8_t level=1; bool expanded=true; std::string title, text, rtf, legacyMeta; };
struct Book { std::vector<Page> pages; uint32_t selected=0; std::string quickPath; };
inline void require(bool b, const char* why) { if(!b) throw std::runtime_error(why); }
inline bool utf8(std::string_view s) {
    for(size_t i=0;i<s.size();) {
        unsigned c=(unsigned char)s[i++]; if(c<128) {if(!c)return false;continue;}
        unsigned n=0,v=0,min=0;
        if(c>=0xc2&&c<=0xdf){n=1;v=c&31;min=0x80;}
        else if(c>=0xe0&&c<=0xef){n=2;v=c&15;min=0x800;}
        else if(c>=0xf0&&c<=0xf4){n=3;v=c&7;min=0x10000;}
        else return false;
        if(i+n>s.size())return false;
        while(n--){auto a=(unsigned char)s[i++];if((a&192)!=128)return false;v=(v<<6)|(a&63);}
        if(v<min||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return false;
    } return true;
}
inline size_t subtree(const Book& b,size_t i) {
    size_t j=i+1; while(j<b.pages.size()&&b.pages[j].level>b.pages[i].level)++j;return j;
}
inline size_t parent(const Book& b,size_t i) {
    if(i>=b.pages.size()||b.pages[i].level==1)return b.pages.size();
    const auto l=b.pages[i].level;while(i>0)if(b.pages[--i].level<l)return i;return b.pages.size();
}
inline void validate(const Book& b) {
    require(!b.pages.empty()&&b.pages.size()<=MaxPages&&b.selected<b.pages.size(),"Invalid page count or selection");
    unsigned prev=0;
    for(const auto& p:b.pages){
        require(p.level>=1&&p.level<=99&&p.level<=prev+1,"Invalid tree hierarchy");prev=p.level;
        require(!p.title.empty()&&utf8(p.title)&&utf8(p.text)&&utf8(p.legacyMeta),"Invalid UTF-8");
        require(p.rtf.empty()||p.rtf.starts_with("{\\rtf"),"Invalid rich text");
    }
    require(utf8(b.quickPath),"Invalid quick path");
}
inline void put32(Bytes& out,uint32_t v){for(int i=0;i<4;++i)out.push_back(uint8_t(v>>(8*i)));}
inline void putStr(Bytes& out,std::string_view s){
    require(s.size()<=MaxFile&&out.size()+s.size()+4<=MaxFile,"Document is too large");
    put32(out,uint32_t(s.size()));out.insert(out.end(),s.begin(),s.end());
}
struct Reader{
    const Bytes& b;size_t pos=0;
    uint8_t byte(){require(pos<b.size(),"Truncated data");return b[pos++];}
    uint32_t u32(){uint32_t n=0;for(unsigned i=0;i<4;i++)n|=uint32_t(byte())<<(8*i);return n;}
    std::string str(){auto n=u32();require(n<=b.size()-pos,"Truncated string");std::string s(b.begin()+pos,b.begin()+pos+n);pos+=n;return s;}
    std::string z(){auto end=std::find(b.begin()+pos,b.end(),uint8_t(0));require(end!=b.end(),"Missing MemPad terminator");std::string s(b.begin()+pos,end);pos=size_t(end-b.begin())+1;return s;}
};
inline Bytes serialize(const Book& b){
    validate(b);Bytes out;put32(out,1);put32(out,uint32_t(b.pages.size()));put32(out,b.selected);putStr(out,b.quickPath);
    for(const auto& p:b.pages){out.push_back(p.level);out.push_back(p.expanded?1:0);putStr(out,p.title);putStr(out,p.text);putStr(out,p.rtf);putStr(out,p.legacyMeta);}
    return out;
}
inline Book deserialize(const Bytes& data){
    require(data.size()<=MaxFile,"Document is too large");Reader r{data};require(r.u32()==1,"Unsupported document version");
    uint32_t count=r.u32();require(count>0&&count<=MaxPages,"Invalid page count");
    Book b;b.selected=r.u32();b.quickPath=r.str();b.pages.reserve(count);
    for(uint32_t i=0;i<count;i++){Page p;p.level=r.byte();auto e=r.byte();require(e<=1,"Invalid expanded flag");p.expanded=e==1;p.title=r.str();p.text=r.str();p.rtf=r.str();p.legacyMeta=r.str();b.pages.push_back(std::move(p));}
    require(r.pos==data.size(),"Unexpected trailing data");validate(b);return b;
}
// The MemPad 3.x published format uses zero-terminated strings and binary levels.
inline Book importLegacy(const Bytes& data,const std::function<std::string(std::string_view)>& ansi){
    require(data.size()<=MaxFile,"Document is too large"); Reader r{data};auto h=r.z();
    require(h.size()>=7&&h.size()<=12&&h.starts_with("MeMpAd")&&(h[6]=='.'||h[6]==' '),"Not a plaintext MemPad 3.x file; decrypt it in MemPad first");
    const bool isUtf=h[6]=='.';
    auto decode=[&](std::string_view s){std::string x=isUtf?std::string(s):ansi(s);require(utf8(x),"Invalid text encoding");return x;};
    unsigned selected=0;
    for(size_t i=7;i<h.size();i++){require(h[i]>='0'&&h[i]<='9',"Invalid MemPad initial page");selected=selected*10+unsigned(h[i]-'0');}
    Book b;b.quickPath=decode(r.z());
    while(r.pos<data.size()){
        require(b.pages.size()<MaxPages,"Too many pages");
        Page p;p.level=r.byte();auto t=decode(r.z());auto tab=t.find('\t');p.title=t.substr(0,tab);
        if(tab!=std::string::npos)p.legacyMeta=t.substr(tab+1);
        if(p.title.empty())p.title="Untitled";
        p.text=decode(r.z());b.pages.push_back(std::move(p));
    }
    require(!b.pages.empty(),"No pages in MemPad file");b.selected=std::min<uint32_t>(selected,uint32_t(b.pages.size()-1));validate(b);return b;
}
// Reparent/reorder one complete preorder subtree. Insert is a boundary in the original vector.
inline size_t moveSubtree(Book& b,size_t from,size_t insert,uint8_t newLevel){
    require(from<b.pages.size()&&insert<=b.pages.size()&&newLevel>=1&&newLevel<=99,"Invalid move");
    const auto end=subtree(b,from);require(insert<=from||insert>=end,"Cannot move into own subtree");
    auto copy=b;const int delta=int(newLevel)-int(copy.pages[from].level);
    std::vector<Page> part(copy.pages.begin()+from,copy.pages.begin()+end);
    for(auto& p:part){int v=int(p.level)+delta;require(v>=1&&v<=99,"Invalid target depth");p.level=uint8_t(v);}
    copy.pages.erase(copy.pages.begin()+from,copy.pages.begin()+end);
    if(insert>=end)insert-=end-from;
    copy.pages.insert(copy.pages.begin()+insert,part.begin(),part.end());copy.selected=uint32_t(insert);validate(copy);b=std::move(copy);return insert;
}
}
