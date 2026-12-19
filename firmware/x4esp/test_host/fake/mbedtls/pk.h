// Nur die benutzten Deklarationen; gelinkt wird die echte mbedTLS 3.6 des PCs (gleiche Version wie auf dem Board)
#pragma once
#include <cstddef>
typedef struct { void *a, *b; unsigned char rest[512]; } mbedtls_pk_context;
typedef int mbedtls_md_type_t;
#define MBEDTLS_MD_SHA256 9
extern "C" {
void mbedtls_pk_init(mbedtls_pk_context *);
void mbedtls_pk_free(mbedtls_pk_context *);
int mbedtls_pk_parse_public_key(mbedtls_pk_context *, const unsigned char *, size_t);
int mbedtls_pk_verify(mbedtls_pk_context *, mbedtls_md_type_t, const unsigned char *, size_t, const unsigned char *, size_t);
}
