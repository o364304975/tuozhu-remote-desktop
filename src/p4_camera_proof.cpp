#include "p4_cloud_camera.h"
#if defined(BOARD_IS_WS_P4_7B) && defined(P4_CLOUD_CAMERA_EXPERIMENTAL)
#include <mbedtls/base64.h>
#include <mbedtls/pk.h>
#include <mbedtls/rsa.h>
#include <mbedtls/x509_crt.h>
#include <esp_random.h>
#include <sys/time.h>

namespace {
int rng(void*,unsigned char* out,size_t length){esp_fill_random(out,length);return 0;}
}

bool p4CameraBuildProof(const P4CameraAccount& account,String& certId,String& proof,P4CameraResult& result){
  if(!account.appCertificate||!account.appPrivateKey)return false;
  const size_t certLen=strnlen(account.appCertificate,12001),keyLen=strnlen(account.appPrivateKey,8001);
  if(!certLen||certLen>12000||!keyLen||keyLen>8000)return false;
  mbedtls_x509_crt crt;mbedtls_x509_crt_init(&crt);
  mbedtls_pk_context key;mbedtls_pk_init(&key);
  bool good=false;
  do {
    result.cryptoStep=1;
    if((result.cryptoStatus=mbedtls_x509_crt_parse(&crt,reinterpret_cast<const uint8_t*>(account.appCertificate),certLen+1))!=0)break;
    result.cryptoStep=2;
    if((result.cryptoStatus=mbedtls_pk_parse_key(&key,reinterpret_cast<const uint8_t*>(account.appPrivateKey),keyLen+1,nullptr,0,rng,nullptr))!=0)break;
    result.cryptoStep=3;
    if(!mbedtls_pk_can_do(&key,MBEDTLS_PK_RSA)||mbedtls_pk_get_bitlen(&key)!=2048)break;
    result.cryptoStep=4;
    if((result.cryptoStatus=mbedtls_pk_check_pair(&crt.pk,&key,rng,nullptr))!=0)break;
    result.cryptoStep=5;
    char issuer[256];if(mbedtls_x509_dn_gets(issuer,sizeof(issuer),&crt.issuer)<=0)break;
    certId=issuer;certId+=':';
    size_t start=0;while(start+1<crt.serial.len&&crt.serial.p[start]==0)++start;
    if(crt.serial.len-start>32)break;
    for(size_t i=start;i<crt.serial.len;++i){certId+="0123456789abcdef"[crt.serial.p[i]>>4];certId+="0123456789abcdef"[crt.serial.p[i]&15];}
    timeval now;gettimeofday(&now,nullptr);char stamp[24];
    const int length=snprintf(stamp,sizeof(stamp),"%lld",static_cast<long long>(now.tv_sec)*1000+now.tv_usec/1000);
    uint8_t signature[256];
    if(length<=0||length>=int(sizeof(stamp)))break;
    result.cryptoStep=6;
    if((result.cryptoStatus=mbedtls_rsa_rsassa_pkcs1_v15_sign(mbedtls_pk_rsa(key),rng,nullptr,MBEDTLS_MD_NONE,length,reinterpret_cast<const uint8_t*>(stamp),signature))!=0)break;
    uint8_t encoded[345];size_t used=0;
    result.cryptoStep=7;
    // Mbed TLS requires space for its own terminating NUL as well as the
    // 344 base64 bytes of a 256-byte RSA signature.
    if((result.cryptoStatus=mbedtls_base64_encode(encoded,sizeof(encoded),&used,signature,sizeof(signature)))!=0)break;
    encoded[used]=0;proof=reinterpret_cast<const char*>(encoded);good=true;
  }while(false);
  if(good)result.cryptoStep=0;
  mbedtls_pk_free(&key);mbedtls_x509_crt_free(&crt);return good;
}
#endif
