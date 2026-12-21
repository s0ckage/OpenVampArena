#include "../../gamecode/code/qcommon/ova_admin_password.h"
#include "../thirdparty/bearssl/dec32be.c"
#include "../thirdparty/bearssl/enc32be.c"
#include "../thirdparty/bearssl/sha2small.c"
#include "../thirdparty/bearssl/hmac.c"

void Com_AdminPasswordProof( const char *password, size_t length, const char *nonce, char *proof ) {
	static const char domain[] = "OVA admin panel v1";
	static const char hex[] = "0123456789abcdef";
	br_hmac_key_context key;
	br_hmac_context hmac;
	byte digest[OVA_ADMIN_PROOF_BYTES];
	unsigned int i;

	br_hmac_key_init( &key, &br_sha256_vtable, password, length );
	br_hmac_init( &hmac, &key, 0 );
	br_hmac_update( &hmac, domain, sizeof( domain ) );
	br_hmac_update( &hmac, nonce, OVA_ADMIN_NONCE_BYTES * 2 );
	br_hmac_out( &hmac, digest );
	for ( i = 0; i < sizeof( digest ); ++i ) {
		proof[i * 2] = hex[digest[i] >> 4];
		proof[i * 2 + 1] = hex[digest[i] & 15];
	}
	proof[sizeof( digest ) * 2] = 0;
	OVA_AdminWipe( digest, sizeof( digest ) );
	OVA_AdminWipe( &hmac, sizeof( hmac ) );
	OVA_AdminWipe( &key, sizeof( key ) );
}
