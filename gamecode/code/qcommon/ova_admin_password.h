#ifndef OVA_ADMIN_PASSWORD_H
#define OVA_ADMIN_PASSWORD_H

#define OVA_ADMIN_NONCE_BYTES 16
#define OVA_ADMIN_PROOF_BYTES 32

static ID_INLINE qboolean OVA_AdminHexToken(const char *text, unsigned int bytes) {
    unsigned int i;
    for (i = 0; i < bytes * 2; ++i) {
        char c = text[i];
        if ((c < '0' || c > '9') && (c < 'a' || c > 'f')) return qfalse;
    }
    return !text[i];
}

static ID_INLINE void OVA_AdminWipe(void *data, unsigned int bytes) {
    volatile byte *out = data;
    while (bytes--) *out++ = 0;
}
#endif
