#include "identity.h"
#include "storage.h"
#include <3ds.h>
#include <mbedtls/base64.h>
#include <mbedtls/bignum.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/md5.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/rsa.h>
#include <mbedtls/sha256.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdatomic.h>

#define KEY_FILE PULSE_DIR "firetv.key"
static mbedtls_rsa_context rsa;
static mbedtls_ctr_drbg_context rng;
static bool have_ps, initialized;
static atomic_bool cancel;
static char public_key[768],printable[48];

void identity_cancel(bool value) { atomic_store(&cancel,value); }
static int entropy(void *ctx,unsigned char *buf,size_t n) {
    (void)ctx;
    return PS_GenerateRandomBytes(buf,n)==0?0:-1;
}
static int random_bytes(void *ctx,unsigned char *buf,size_t n) {
    if (atomic_load(&cancel)) return -1;
    return mbedtls_ctr_drbg_random(ctx,buf,n);
}
void identity_close(void) {
    if (initialized) {
        mbedtls_rsa_free(&rsa);
        mbedtls_ctr_drbg_free(&rng);
        initialized=false;
    }
    if (have_ps) { psExit(); have_ps=false; }
    printable[0]=public_key[0]=0;
}
const char *identity_public(void) { return public_key; }
const char *identity_fingerprint(void) { return printable; }

/* adb's Android RSAPublicKey is little-endian, including its precomputed
   Montgomery fields. Only this public representation goes over the wire. */
static bool export_public(void) {
    uint8_t blob[524]={0},md[16];
    mbedtls_mpi n,radix,inv,rr;
    mbedtls_mpi_init(&n); mbedtls_mpi_init(&radix);
    mbedtls_mpi_init(&inv); mbedtls_mpi_init(&rr);
    bool ok=false;
    size_t size=0;
    blob[0]=64; blob[520]=1; blob[522]=1; /* 64 32-bit words, e = 65537 */
    if (mbedtls_rsa_export(&rsa,&n,NULL,NULL,NULL,NULL) || mbedtls_mpi_bitlen(&n)!=2048 ||
        mbedtls_mpi_lset(&radix,1) || mbedtls_mpi_shift_l(&radix,32) ||
        mbedtls_mpi_inv_mod(&inv,&n,&radix) || mbedtls_mpi_sub_mpi(&inv,&radix,&inv) ||
        mbedtls_mpi_lset(&rr,1) || mbedtls_mpi_shift_l(&rr,4096) ||
        mbedtls_mpi_mod_mpi(&rr,&rr,&n) ||
        mbedtls_mpi_write_binary_le(&inv,blob+4,4) ||
        mbedtls_mpi_write_binary_le(&n,blob+8,256) ||
        mbedtls_mpi_write_binary_le(&rr,blob+264,256) ||
        mbedtls_base64_encode((unsigned char *)public_key,sizeof public_key-24,&size,blob,sizeof blob) ||
        mbedtls_md5(blob,sizeof blob,md)) goto done;
    memcpy(public_key+size," ctrpulse@3ds",sizeof " ctrpulse@3ds");
    /* MD5 is used only to reproduce the fingerprint shown by Android. */
    for (int i=0;i<16;i++)
        snprintf(printable+3*i,sizeof printable-3*i,i==15?"%02X":"%02X:",md[i]);
    ok=true;
done:
    mbedtls_mpi_free(&n); mbedtls_mpi_free(&radix);
    mbedtls_mpi_free(&inv); mbedtls_mpi_free(&rr);
    return ok;
}

/* Fixed private record: version, P, Q, corruption check. This is private
   material on the SD card. Never log it or include it in a distribution. */
enum { RECORD_SIZE=4+256+32 };
static bool record_valid(const uint8_t record[RECORD_SIZE]) {
    uint8_t digest[32];
    return !memcmp(record,"CPK1",4) && !mbedtls_sha256(record,260,digest,0) &&
           !memcmp(digest,record+260,32);
}
static bool read_key(FILE *fp,uint8_t record[RECORD_SIZE]) {
    bool ok=fread(record,1,RECORD_SIZE,fp)==RECORD_SIZE && fgetc(fp)==EOF && !ferror(fp);
    return fclose(fp)==0 && ok && record_valid(record);
}
static const char *obtain(uint8_t record[RECORD_SIZE]) {
    static const unsigned char exponent[3]={1,0,1};
    FILE *fp=fopen(KEY_FILE,"rb");
    if (fp) {
        if (!read_key(fp,record) || mbedtls_rsa_import_raw(&rsa,NULL,0,record+4,128,
            record+132,128,NULL,0,exponent,3) || mbedtls_rsa_complete(&rsa))
            return "Pairing key unreadable";
    } else {
        if (errno!=ENOENT) return "Cannot read pairing key";
        if (mbedtls_rsa_gen_key(&rsa,random_bytes,&rng,2048,65537))
            return atomic_load(&cancel)?"Cancelled":"Key generation failed";
        memcpy(record,"CPK1",4);
        if (mbedtls_rsa_export_raw(&rsa,NULL,0,record+4,128,record+132,128,NULL,0,NULL,0) ||
            mbedtls_sha256(record,260,record+260,0)) return "Key export failed";
        if (atomic_load(&cancel)) return "Cancelled";
        fp=fopen(KEY_FILE ".tmp","wb");
        if (!fp) return "Cannot save pairing key";
        bool ok=fwrite(record,1,RECORD_SIZE,fp)==RECORD_SIZE && !fflush(fp);
        if (fclose(fp) || !ok) return "Key write failed";
        fp=fopen(KEY_FILE ".tmp","rb");
        if (!fp || !read_key(fp,record) || rename(KEY_FILE ".tmp",KEY_FILE))
            return "Key save check failed";
    }
    if (mbedtls_rsa_check_privkey(&rsa) || !export_public()) return "Invalid pairing key";
    return NULL;
}
const char *identity_open(void) {
    identity_close();
    if (psInit()!=0) return "3DS random service unavailable";
    have_ps=true;
    mbedtls_ctr_drbg_init(&rng);
    mbedtls_rsa_init(&rsa);
    initialized=true;
    const unsigned char tag[]="CTR Pulse 2.2 ADB";
    if (mbedtls_ctr_drbg_seed(&rng,entropy,NULL,tag,sizeof tag-1) ||
        mbedtls_rsa_set_padding(&rsa,MBEDTLS_RSA_PKCS_V15,MBEDTLS_MD_NONE)) {
        identity_close();
        return "Cannot initialize pairing";
    }
    uint8_t record[RECORD_SIZE];
    const char *e=obtain(record);
    mbedtls_platform_zeroize(record,sizeof record);
    if (e) identity_close();
    return e;
}
bool identity_sign(const uint8_t challenge[20],uint8_t signature[256]) {
    /* Legacy Fire OS ADB supplies the 20-byte digest. Do not hash it again. */
    return initialized && public_key[0] &&
        mbedtls_rsa_pkcs1_sign(&rsa,random_bytes,&rng,MBEDTLS_MD_SHA1,20,challenge,signature)==0;
}
