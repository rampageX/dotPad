#include "../src/storage.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>
int main(){
 dp::Book b;b.pages.push_back({1,true,"中文","秘密","{\\rtf1 text}",""});
 auto k=dp::newKey(L"correct horse battery staple");
 auto a=dp::pack(b,k),c=dp::pack(b,k);assert(a!=c);assert(dp::serialize(dp::unpack(a,k))==dp::serialize(b));
 auto wrong=dp::derive(L"incorrect password",k.salt,k.iterations);
 try{dp::unpack(a,wrong);assert(false);}catch(const std::runtime_error&){}
 for(size_t i:{size_t(21),dp::Header, a.size()-1}){auto bad=a;bad[i]^=1;try{dp::unpack(bad,k);assert(false);}catch(const std::runtime_error&){}}
 dp::CryptoKey none;auto plain=dp::pack(b,none);assert(dp::serialize(dp::unpack(plain,none))==dp::serialize(b));plain.back()^=1;try{dp::unpack(plain,none);assert(false);}catch(const std::runtime_error&){}
 std::cout<<"CNG storage tests passed\n";
}
