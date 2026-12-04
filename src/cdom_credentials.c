/* cdom_credentials: the passkey imports, the exports that answer them, and base64url
 * (cdom_credentials.h). Separate from cdom.c so an app without them does not carry the exports. */
#include "cdom.h"
#include "cdom_credentials.h"

#define IMPORT(n) __attribute__((import_module("cdom"), import_name(n)))
#define EXPORT(n) __attribute__((export_name(n)))

IMPORT("passkey_create") void j_passkey_create(uint32_t token, const char *rp_id, uint32_t rp_id_len,
    const char *rp_name, uint32_t rp_name_len, const uint8_t *user_id, uint32_t user_id_len,
    const char *user_name, uint32_t user_name_len, const char *user_display, uint32_t user_display_len,
    const uint8_t *challenge, uint32_t challenge_len, const int32_t *algs, uint32_t nalgs, uint32_t timeout_ms);
IMPORT("passkey_get") void j_passkey_get(uint32_t token, const char *rp_id, uint32_t rp_id_len,
    const uint8_t *challenge, uint32_t challenge_len, uint32_t timeout_ms);

static uint32_t length(const char *s) {
    uint32_t n = 0;
    while (s && s[n]) n++;
    return n;
}

void cd_passkey_create(uint32_t token, const struct cd_passkey_create_opts *o) {
    j_passkey_create(token, o->rp_id, length(o->rp_id), o->rp_name, length(o->rp_name),
        o->user_id.p, o->user_id.len, o->user_name, length(o->user_name),
        o->user_display, length(o->user_display), o->challenge.p, o->challenge.len,
        o->algs, o->nalgs, o->timeout_ms);
}
void cd_passkey_get(uint32_t token, const struct cd_passkey_get_opts *o) {
    j_passkey_get(token, o->rp_id, length(o->rp_id), o->challenge.p, o->challenge.len, o->timeout_ms);
}

/* The shim copies each of the credential's buffers into a block of cd_bytes_buf's (a status other than
 * DONE has none: every pointer 0), then calls these, which free them after the hook and the flush. */
__attribute__((weak)) void cd_on_passkey_created(uint32_t, uint32_t, const struct cd_passkey_result *) { }
EXPORT("cd_passkey_created_done") void cd_passkey_created_done(uint32_t token, uint32_t status,
    uint8_t *id, uint32_t id_len, uint8_t *client_data, uint32_t client_data_len,
    uint8_t *attestation, uint32_t attestation_len) {
    struct cd_passkey_result r = {
        .id = {id, id_len},
        .client_data_json = {client_data, client_data_len},
        .attestation_object = {attestation, attestation_len},
    };
    cd_on_passkey_created(token, status, &r);
    cd_flush();
    cd_free(id);
    cd_free(client_data);
    cd_free(attestation);
}
__attribute__((weak)) void cd_on_passkey_asserted(uint32_t, uint32_t, const struct cd_passkey_result *) { }
EXPORT("cd_passkey_asserted_done") void cd_passkey_asserted_done(uint32_t token, uint32_t status,
    uint8_t *id, uint32_t id_len, uint8_t *client_data, uint32_t client_data_len,
    uint8_t *authenticator_data, uint32_t authenticator_data_len, uint8_t *signature, uint32_t signature_len,
    uint8_t *user_handle, uint32_t user_handle_len) {
    struct cd_passkey_result r = {
        .id = {id, id_len},
        .client_data_json = {client_data, client_data_len},
        .authenticator_data = {authenticator_data, authenticator_data_len},
        .signature = {signature, signature_len},
        .user_handle = {user_handle, user_handle_len},
    };
    cd_on_passkey_asserted(token, status, &r);
    cd_flush();
    cd_free(id);
    cd_free(client_data);
    cd_free(authenticator_data);
    cd_free(signature);
    cd_free(user_handle);
}

uint32_t cd_b64url_encode(const uint8_t *p, uint32_t len, char *out, uint32_t cap) {
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    uint64_t need = (uint64_t)len / 3 * 4 + (len % 3 ? len % 3 + 1 : 0);
    if (need + 1 > cap) {
        if (cap) out[0] = 0;
        return 0;
    }
    uint32_t n = 0, i = 0;
    for (; i + 3 <= len; i += 3) {
        uint32_t v = (uint32_t)p[i] << 16 | (uint32_t)p[i + 1] << 8 | p[i + 2];
        out[n++] = digits[v >> 18];
        out[n++] = digits[v >> 12 & 63];
        out[n++] = digits[v >> 6 & 63];
        out[n++] = digits[v & 63];
    }
    if (len - i == 1) {
        uint32_t v = (uint32_t)p[i] << 16;
        out[n++] = digits[v >> 18];
        out[n++] = digits[v >> 12 & 63];
    } else if (len - i == 2) {
        uint32_t v = (uint32_t)p[i] << 16 | (uint32_t)p[i + 1] << 8;
        out[n++] = digits[v >> 18];
        out[n++] = digits[v >> 12 & 63];
        out[n++] = digits[v >> 6 & 63];
    }
    out[n] = 0;
    return n;
}
