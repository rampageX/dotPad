#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <cstring>
#include <utility>
#include <iterator>
#include <optional>
#include "model.hpp"

namespace dp {
inline void ok(NTSTATUS s,const char* msg){require(s>=0,msg);}
inline void wipe(void* p,size_t n){if(n)SecureZeroMemory(p,n);}
template<class T> inline void clearSecret(T& v){wipe(v.data(),v.size()*sizeof(typename T::value_type));v.clear();}
inline std::wstring wide(std::string_view text,UINT cp=CP_UTF8){
    if(text.empty())return {};
    DWORD flags=cp==CP_UTF8?MB_ERR_INVALID_CHARS:0;
    int n=MultiByteToWideChar(cp,flags,text.data(),int(text.size()),nullptr,0);require(n>0,"Cannot decode text");
    std::wstring w(n,L'\0');require(MultiByteToWideChar(cp,flags,text.data(),int(text.size()),w.data(),n)==n,"Cannot decode text");return w;
}
inline std::string narrow(std::wstring_view w){
    if(w.empty())return {};
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,w.data(),int(w.size()),nullptr,0,nullptr,nullptr);require(n>0,"Cannot encode text");
    std::string s(n,'\0');require(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,w.data(),int(w.size()),s.data(),n,nullptr,nullptr)==n,"Cannot encode text");return s;
}
struct Alg {
    BCRYPT_ALG_HANDLE h=nullptr;
    Alg(LPCWSTR id,ULONG flags=0){ok(BCryptOpenAlgorithmProvider(&h,id,nullptr,flags),"Cannot open CNG provider");}
    ~Alg(){if(h)BCryptCloseAlgorithmProvider(h,0);}Alg(const Alg&)=delete;
};
struct CryptoKey {
    std::array<uint8_t,32> key{};std::array<uint8_t,16> salt{};uint32_t iterations=600000;bool active=false;
    CryptoKey()=default;~CryptoKey(){reset();}
    CryptoKey(const CryptoKey&)=delete;CryptoKey& operator=(const CryptoKey&)=delete;
    CryptoKey(CryptoKey&& o)noexcept{*this=std::move(o);}
    CryptoKey& operator=(CryptoKey&& o)noexcept{if(this!=&o){reset();key=o.key;salt=o.salt;iterations=o.iterations;active=o.active;o.reset();}return *this;}
    void reset(){wipe(key.data(),key.size());wipe(salt.data(),salt.size());active=false;iterations=600000;}
};
inline void randomBytes(uint8_t* p,ULONG n){ok(BCryptGenRandom(nullptr,p,n,BCRYPT_USE_SYSTEM_PREFERRED_RNG),"Random number generation failed");}
inline CryptoKey derive(std::wstring_view password,const std::array<uint8_t,16>& salt,uint32_t iterations){
    require(!password.empty()&&iterations>=100000&&iterations<=3000000,"Invalid password or KDF parameters");
    CryptoKey k;k.salt=salt;k.iterations=iterations;Alg a(BCRYPT_SHA256_ALGORITHM,BCRYPT_ALG_HANDLE_HMAC_FLAG);
    std::string pass=narrow(password);
    auto rc=BCryptDeriveKeyPBKDF2(a.h,reinterpret_cast<PUCHAR>(pass.data()),ULONG(pass.size()),k.salt.data(),ULONG(k.salt.size()),iterations,k.key.data(),ULONG(k.key.size()),0);
    clearSecret(pass);ok(rc,"Password derivation failed");k.active=true;return k;
}
inline CryptoKey newKey(std::wstring_view password){std::array<uint8_t,16>s{};randomBytes(s.data(),ULONG(s.size()));return derive(password,s,600000);}
inline constexpr uint8_t Magic[]={'D','O','T','P','A','D',1,0};
inline constexpr size_t Header=8+1+4+16+12+4, Tag=16;
struct HeaderInfo {bool encrypted=false;uint32_t iterations=0,length=0;std::array<uint8_t,16> salt{};std::array<uint8_t,12> nonce{};};
inline HeaderInfo parseHeader(const Bytes& file){
    require(file.size()>=Header+Tag&&std::equal(std::begin(Magic),std::end(Magic),file.begin()),"Not a dotPad v1 file");
    Reader r{file,8};HeaderInfo h;auto f=r.byte();require(f<=1,"Invalid encryption flag");h.encrypted=f==1;h.iterations=r.u32();
    for(auto& x:h.salt)x=r.byte();for(auto& x:h.nonce)x=r.byte();h.length=r.u32();
    require(h.length<=MaxFile&&file.size()==Header+Tag+h.length,"Invalid file length");
    if(h.encrypted)require(h.iterations>=100000&&h.iterations<=3000000,"Invalid KDF iterations");
    else require(h.iterations==0&&std::all_of(h.salt.begin(),h.salt.end(),[](auto x){return x==0;})&&std::all_of(h.nonce.begin(),h.nonce.end(),[](auto x){return x==0;}),"Invalid plaintext header");
    return h;
}
struct Aes {
    Alg a{BCRYPT_AES_ALGORITHM};BCRYPT_KEY_HANDLE h=nullptr;Bytes obj;
    explicit Aes(const CryptoKey& k){
        ok(BCryptSetProperty(a.h,BCRYPT_CHAINING_MODE,(PUCHAR)BCRYPT_CHAIN_MODE_GCM,ULONG(sizeof(BCRYPT_CHAIN_MODE_GCM)),0),"Cannot enable AES-GCM");
        ULONG n=0,got=0;ok(BCryptGetProperty(a.h,BCRYPT_OBJECT_LENGTH,(PUCHAR)&n,sizeof n,&got,0),"Cannot get key object size");obj.resize(n);
        ok(BCryptGenerateSymmetricKey(a.h,&h,obj.data(),n,(PUCHAR)k.key.data(),ULONG(k.key.size()),0),"Cannot create AES key");
    }
    ~Aes(){if(h)BCryptDestroyKey(h);clearSecret(obj);}
};
inline std::array<uint8_t,32> digest(const uint8_t* data,size_t len){
    Alg a(BCRYPT_SHA256_ALGORITHM);std::array<uint8_t,32> out{};BCRYPT_HASH_HANDLE h=nullptr;
    ULONG n=0,got=0;ok(BCryptGetProperty(a.h,BCRYPT_OBJECT_LENGTH,(PUCHAR)&n,sizeof n,&got,0),"Cannot get hash size");Bytes obj(n);
    ok(BCryptCreateHash(a.h,&h,obj.data(),n,nullptr,0,0),"Cannot create hash");
    auto rc=BCryptHashData(h,(PUCHAR)data,ULONG(len),0);if(rc>=0)rc=BCryptFinishHash(h,out.data(),ULONG(out.size()),0);BCryptDestroyHash(h);clearSecret(obj);ok(rc,"Checksum failed");return out;
}
inline Bytes pack(const Book& b,const CryptoKey& k){
    Bytes plain=serialize(b);Bytes file(std::begin(Magic),std::end(Magic));
    file.push_back(k.active?1:0);put32(file,k.active?k.iterations:0);
    std::array<uint8_t,16> zeroSalt{};auto& salt=k.active?k.salt:zeroSalt;file.insert(file.end(),salt.begin(),salt.end());
    std::array<uint8_t,12> nonce{};if(k.active)randomBytes(nonce.data(),ULONG(nonce.size()));file.insert(file.end(),nonce.begin(),nonce.end());
    put32(file,uint32_t(plain.size()));file.resize(Header+plain.size()+Tag);
    try{
        if(k.active){
            Aes aes(k);BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;BCRYPT_INIT_AUTH_MODE_INFO(info);
            info.pbNonce=nonce.data();info.cbNonce=ULONG(nonce.size());info.pbAuthData=file.data();info.cbAuthData=ULONG(Header);
            info.pbTag=file.data()+Header+plain.size();info.cbTag=ULONG(Tag);ULONG got=0;
            ok(BCryptEncrypt(aes.h,plain.data(),ULONG(plain.size()),&info,nullptr,0,file.data()+Header,ULONG(plain.size()),&got,0),"AES-GCM encryption failed");require(got==plain.size(),"Unexpected encrypted length");
        }else{
            std::copy(plain.begin(),plain.end(),file.begin()+Header);auto hash=digest(file.data(),Header+plain.size());std::copy_n(hash.begin(),Tag,file.begin()+Header+plain.size());
        }
    }catch(...){clearSecret(plain);throw;}
    clearSecret(plain);return file;
}
// Authentication failure is intentionally indistinguishable from ciphertext tampering.
struct AuthenticationError : std::runtime_error {
    AuthenticationError():std::runtime_error("Encrypted notebook authentication failed"){}
};
inline Book unpack(const Bytes& file,const CryptoKey& k){
    auto h=parseHeader(file);Bytes plain(h.length);
    try{
        if(h.encrypted){
            require(k.active&&k.salt==h.salt&&k.iterations==h.iterations,"Password required");
            Aes aes(k);BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;BCRYPT_INIT_AUTH_MODE_INFO(info);
            info.pbNonce=h.nonce.data();info.cbNonce=ULONG(h.nonce.size());info.pbAuthData=(PUCHAR)file.data();info.cbAuthData=ULONG(Header);
            info.pbTag=(PUCHAR)(file.data()+Header+h.length);info.cbTag=ULONG(Tag);ULONG got=0;
            auto rc=BCryptDecrypt(aes.h,(PUCHAR)(file.data()+Header),h.length,&info,nullptr,0,plain.data(),h.length,&got,0);
            // STATUS_AUTH_TAG_MISMATCH (CNG): only this error is eligible for password retry.
            if(rc==static_cast<NTSTATUS>(0xC000A002u))throw AuthenticationError();
            ok(rc,"Unable to decrypt notebook");require(got==h.length,"Invalid decrypted length");
        }else{
            auto hash=digest(file.data(),Header+h.length);require(std::equal(hash.begin(),hash.begin()+Tag,file.begin()+Header+h.length),"File checksum failed");
            std::copy_n(file.begin()+Header,h.length,plain.begin());
        }
        auto b=deserialize(plain);clearSecret(plain);return b;
    }catch(...){clearSecret(plain);throw;}
}
inline constexpr int PasswordAttempts=3;
struct UnlockedBook {Book book;CryptoKey key;};
// The callback returns a password for each attempt, or nullopt to cancel.
template<class PromptPassword>
std::optional<UnlockedBook> unlockEncrypted(const Bytes& file,const HeaderInfo& h,PromptPassword getPassword,int& failed){
    failed=0;
    for(int i=0;i<PasswordAttempts;++i){
        auto pw=getPassword(i);if(!pw)return std::nullopt;
        if(pw->empty()){++failed;continue;}
        CryptoKey k;try{k=derive(*pw,h.salt,h.iterations);}catch(...){clearSecret(*pw);throw;}clearSecret(*pw);
        try{auto book=unpack(file,k);return UnlockedBook{std::move(book),std::move(k)};}
        catch(const AuthenticationError&){++failed;}
    }
    return std::nullopt;
}
struct Handle {HANDLE h=INVALID_HANDLE_VALUE;Handle()=default;explicit Handle(HANDLE x):h(x){}~Handle(){close();}Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;
    Handle(Handle&& o)noexcept:h(std::exchange(o.h,INVALID_HANDLE_VALUE)){}
    Handle& operator=(Handle&& o)noexcept{if(this!=&o){close();h=std::exchange(o.h,INVALID_HANDLE_VALUE);}return *this;}
    void close(){if(h!=INVALID_HANDLE_VALUE){CloseHandle(h);h=INVALID_HANDLE_VALUE;}}
    explicit operator bool()const{return h!=INVALID_HANDLE_VALUE;}
};
inline Handle lockFile(const std::wstring& path){
    Handle h(CreateFileW((path+L".lock").c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr));
    require(bool(h),"File is already in use, or its directory is not writable");return h;
}
inline Bytes readFile(const std::wstring& path){
    Handle h(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));require(bool(h),"Cannot open file");
    LARGE_INTEGER size{};require(GetFileSizeEx(h.h,&size)&&size.QuadPart>=0&&size.QuadPart<=MaxFile+Header+Tag,"File is too large");
    Bytes b(size_t(size.QuadPart));DWORD got=0;require(ReadFile(h.h,b.data(),DWORD(b.size()),&got,nullptr)&&got==b.size(),"Cannot read complete file");return b;
}
inline std::wstring temporaryPath(const std::wstring& path){
    std::array<uint8_t,16> r{};randomBytes(r.data(),ULONG(r.size()));std::wstring s=path+L".tmp-";
    for(auto x:r){s+=L"0123456789abcdef"[x>>4];s+=L"0123456789abcdef"[x&15];}return s;
}
inline bool retryableFileError(DWORD e){
    return e==ERROR_SHARING_VIOLATION||e==ERROR_LOCK_VIOLATION||e==ERROR_ACCESS_DENIED||e==ERROR_USER_MAPPED_FILE;
}
template<class Action> inline DWORD fileOperation(Action&& op){
    // Windows file scanners and sync clients can hold a just-closed file briefly.
    // Bound retries to sharing-related errors; never delete the destination to force a save.
    constexpr DWORD waits[]={25,50,100,200,400,600};
    for(size_t attempt=0;;++attempt){if(op())return ERROR_SUCCESS;auto error=GetLastError();
        if(!retryableFileError(error)||attempt>=std::size(waits))return error;Sleep(waits[attempt]);}
}
inline void requireFileOperation(DWORD code,const char* message){
    if(code!=ERROR_SUCCESS)throw std::runtime_error(std::string(message)+" (Win32 "+std::to_string(code)+")");
}
inline void atomicSave(const std::wstring& path,const Bytes& data,bool backup){
    const auto temp=temporaryPath(path);
    Handle f(CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));require(bool(f),"Cannot create temporary file");
    try{
        DWORD done=0;require(WriteFile(f.h,data.data(),DWORD(data.size()),&done,nullptr)&&done==data.size()&&FlushFileBuffers(f.h),"Cannot write file");f.close();
        // A backup is the previous complete file, not a plaintext staging copy.
        if(backup&&GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES){
            const auto bakTemp=temporaryPath(path+L".bak");
            auto copy=fileOperation([&]{return CopyFileW(path.c_str(),bakTemp.c_str(),TRUE);});
            if(copy!=ERROR_SUCCESS){DeleteFileW(bakTemp.c_str());requireFileOperation(copy,"Cannot create backup");}
            auto replace=fileOperation([&]{return MoveFileExW(bakTemp.c_str(),(path+L".bak").c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);});
            if(replace!=ERROR_SUCCESS){DeleteFileW(bakTemp.c_str());requireFileOperation(replace,"Cannot update backup");}
        }
        auto result=fileOperation([&]{return MoveFileExW(temp.c_str(),path.c_str(),(backup?MOVEFILE_REPLACE_EXISTING:0)|MOVEFILE_WRITE_THROUGH);});
        requireFileOperation(result,"Cannot replace document; original was retained");
    }catch(...){f.close();DeleteFileW(temp.c_str());throw;}
}
}
