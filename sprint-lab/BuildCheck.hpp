// SPDX-License-Identifier: GPL-3.0-only
// From Blacklist Sprint Lab 2.13
#pragma once
constexpr char knownHash[]="c6b9f330fac1412f19f32a6fd86edb4c66291a6902611e9433b9b0ea659eb4bc";
bool hashOK(const wchar_t* path) {
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(file==INVALID_HANDLE_VALUE) return false;
    BCRYPT_ALG_HANDLE alg=nullptr;
    BCRYPT_HASH_HANDLE hash=nullptr;
    unsigned char buf[32768],out[32];
    bool ok=BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0 &&
            BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)>=0;
    while(ok) {
        DWORD n=0;
        if(!ReadFile(file,buf,sizeof(buf),&n,nullptr)) {ok=false;break;}
        if(!n) break;
        ok=BCryptHashData(hash,buf,n,0)>=0;
    }
    if(ok) ok=BCryptFinishHash(hash,out,sizeof(out),0)>=0;
    if(hash) BCryptDestroyHash(hash);
    if(alg) BCryptCloseAlgorithmProvider(alg,0);
    CloseHandle(file);
    if(!ok) return false;
    const char hex[]="0123456789abcdef";
    for(unsigned i=0;i<sizeof(out);++i)
        if(knownHash[i*2]!=hex[out[i]>>4] || knownHash[i*2+1]!=hex[out[i]&15]) return false;
    return true;
}
