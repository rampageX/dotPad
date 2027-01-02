#include "../src/storage.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>
#include <thread>
int main(){
 dp::Book b;b.pages.push_back({1,true,"中文","秘密","{\\rtf1 text}",""});
 auto k=dp::newKey(L"correct horse battery staple");
 auto a=dp::pack(b,k),c=dp::pack(b,k);assert(a!=c);assert(dp::serialize(dp::unpack(a,k))==dp::serialize(b));
 auto wrong=dp::derive(L"incorrect password",k.salt,k.iterations);
 try{dp::unpack(a,wrong);assert(false);}catch(const std::runtime_error&){}
 for(size_t i:{size_t(21),dp::Header, a.size()-1}){auto bad=a;bad[i]^=1;try{dp::unpack(bad,k);assert(false);}catch(const std::runtime_error&){}}
 dp::CryptoKey none;auto plain=dp::pack(b,none);assert(dp::serialize(dp::unpack(plain,none))==dp::serialize(b));plain.back()^=1;try{dp::unpack(plain,none);assert(false);}catch(const std::runtime_error&){}
 wchar_t temp[MAX_PATH]{};assert(GetTempPathW(MAX_PATH,temp)>0);auto path=dp::temporaryPath(std::wstring(temp)+L"dotPad-CI");
 dp::atomicSave(path,a,false);assert(dp::readFile(path)==a);
 // Real transient sharing violation: permit the backup read but deny destination replacement.
 dp::Handle hold(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));assert(bool(hold));
 std::thread release([h=std::move(hold)]() mutable {Sleep(200);h.close();});
 try{dp::atomicSave(path,c,true);}catch(...){release.join();throw;}release.join();
 assert(dp::readFile(path)==c&&dp::readFile(path+L".bak")==a);
 // Persistent lock must fail without losing either the original or its backup.
 dp::Handle blocked(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));assert(bool(blocked));
 bool failed=false;try{dp::atomicSave(path,a,true);}catch(const std::runtime_error& e){failed=true;assert(std::string(e.what()).find("Win32")!=std::string::npos);}assert(failed);blocked.close();assert(dp::readFile(path)==c);
 DeleteFileW(path.c_str());DeleteFileW((path+L".bak").c_str());
 std::cout<<"CNG storage and atomic replacement tests passed\n";
}
