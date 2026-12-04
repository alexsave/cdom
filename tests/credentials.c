/* Passkeys (cdom_credentials.h), driven by tools/credentials.mjs through tests/credentials.html: the harness
 * adds a virtual authenticator (CDP's WebAuthn domain) and clicks the buttons, so every call is made from a
 * real click's handler. Every answer is checked here, in C, and lands in a record of check bits the harness
 * reads by token. The challenges and the user handle are fixed vectors. Also the unit for cd_b64url_encode. */
#include "../src/cdom.h"
#include "../src/cdom_credentials.h"
#define EXPORT(n) __attribute__((export_name(n)))

static const char RP[] = "localhost";
/* SHA-256 of "localhost": the rpIdHash an authenticator writes for RP (a fixed vector: cdom has no SHA-256). */
static const uint8_t RP_HASH[32] = {
    0x49, 0x96, 0x0d, 0xe5, 0x88, 0x0e, 0x8c, 0x68, 0x74, 0x34, 0x17, 0x0f, 0x64, 0x76, 0x60, 0x5b,
    0x8f, 0xe4, 0xae, 0xb9, 0xa2, 0x86, 0x32, 0xc7, 0x99, 0x5c, 0xf3, 0xba, 0x83, 0x1d, 0x97, 0x63,
};
static const uint8_t USER_ID[] = {0x75, 0x31, 0x00, 0xfe, 0x7a, 0x99, 0x01, 0x42};
/* 32 bytes each, 2 past a whole group of 3, so the encoder's tail is in every challenge check. */
static const uint8_t CHALLENGE_MAKE[32] = {
    0xfb, 0xff, 0xbf, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c,
    0x0d, 0x0e, 0x0f, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0xfe,
};
static const uint8_t CHALLENGE_SIGN[32] = {
    0x3e, 0x3f, 0xf0, 0x0f, 0xaa, 0x55, 0xc3, 0x3c, 0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef,
    0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0xfb,
};
static const int32_t ALGS[] = {-7, -8, -257};

/* The check bits of an answer: set when that check passed. */
enum {
    K_DONE = 1 << 0,        /* status DONE */
    K_TYPE = 1 << 1,        /* clientDataJSON's type is webauthn.create or webauthn.get */
    K_CHALLENGE = 1 << 2,   /* clientDataJSON's challenge is the base64url of the one C sent */
    K_RP_HASH = 1 << 3,     /* authenticatorData's first 32 bytes are SHA-256 of the rp id */
    K_FLAGS = 1 << 4,       /* its flags have user present and user verified */
    K_SAME_ID = 1 << 5,     /* create: the attested credential id is rawId; get: rawId is create's */
    K_USER = 1 << 6,        /* get: userHandle is the user id the create gave */
    K_SIGNATURE = 1 << 7,   /* get: a signature (a DER ECDSA one starts 0x30) */
    K_EMPTY = 1 << 8,       /* every field the answer does not carry is empty (0, 0) */
    K_NONE = 1 << 9,        /* create: the attestation format is "none" (CBOR "fmt": "none") */
};
#define RECORDS 16
/* status: the code as it came; named: which of cdom_credentials.h's names it is (0 FAILED, 1 DONE,
 * 2 UNAVAILABLE, 3 CANCELLED, 9 none), so the header and the shim must agree. */
static struct { int32_t status, named; uint32_t calls, checks; } rec[RECORDS];
static uint8_t made_id[256];
static uint32_t made_id_len;

static int same(const uint8_t *a, uint32_t alen, const uint8_t *b, uint32_t blen) {
    if (alen != blen || (alen && (!a || !b))) return 0;
    for (uint32_t i = 0; i < alen; i++) if (a[i] != b[i]) return 0;
    return 1;
}
/* Whether the bytes hold text (len n) anywhere. */
static int holds(const uint8_t *p, uint32_t len, const char *text, uint32_t n) {
    for (uint32_t i = 0; p && i + n <= len; i++) if (same(p + i, n, (const uint8_t *)text, n)) return 1;
    return 0;
}
static uint32_t length(const char *s) {
    uint32_t n = 0;
    while (s[n]) n++;
    return n;
}
static int empty(struct cd_passkey_bytes b) { return b.p == 0 && b.len == 0; }
/* The client data's two fields as the browser writes them ("type":"...", "challenge":"..."), found as
 * text: the server parses them; the test only needs to see they are there. */
static uint32_t client_checks(struct cd_passkey_bytes c, const char *type, const uint8_t *challenge) {
    char want[128] = "\"challenge\":\"";
    uint32_t n = length(want);
    n += cd_b64url_encode(challenge, 32, want + n, sizeof want - n - 1);
    want[n++] = '"';
    uint32_t k = holds(c.p, c.len, type, length(type)) ? K_TYPE : 0;
    return k | (holds(c.p, c.len, want, n) ? K_CHALLENGE : 0);
}
/* authenticatorData: rpIdHash (32), flags (1: UP 0x01, UV 0x04, AT 0x40), signCount (4), then on a create
 * the attested credential data: aaguid (16), the id's length (2, big-endian) and the id. */
static uint32_t auth_checks(const uint8_t *a, uint32_t len) {
    if (len < 37) return 0;
    uint32_t k = same(a, 32, RP_HASH, 32) ? K_RP_HASH : 0;
    return k | ((a[32] & 0x05) == 0x05 ? K_FLAGS : 0);
}
/* attestationObject with attestation "none" is a CBOR map whose authData is a byte string after its key
 * ("hauthData", a 8-byte text), its length one byte after 0x58 or two after 0x59. */
static const uint8_t *att_auth(struct cd_passkey_bytes o, uint32_t *len) {
    for (uint32_t i = 0; o.p && i + 12 <= o.len; i++) {
        if (!same(o.p + i, 9, (const uint8_t *)"hauthData", 9)) continue;
        const uint8_t *q = o.p + i + 9;
        if (q[0] == 0x58) { *len = q[1]; return q + 2; }
        if (q[0] == 0x59) { *len = (uint32_t)q[1] << 8 | q[2]; return q + 3; }
    }
    return 0;
}

static void land(uint32_t token, uint32_t status, uint32_t checks) {
    uint32_t k = token % RECORDS;
    rec[k].status = (int32_t)status;
    rec[k].named = status == CD_PASSKEY_FAILED ? 0 : status == CD_PASSKEY_DONE ? 1
        : status == CD_PASSKEY_UNAVAILABLE ? 2 : status == CD_PASSKEY_CANCELLED ? 3 : 9;
    rec[k].calls++;
    rec[k].checks = checks;
}
void cd_on_passkey_created(uint32_t token, uint32_t status, const struct cd_passkey_result *r) {
    uint32_t k = status == CD_PASSKEY_DONE ? K_DONE : 0;
    k |= client_checks(r->client_data_json, "\"type\":\"webauthn.create\"", CHALLENGE_MAKE);
    if (holds(r->attestation_object.p, r->attestation_object.len, "cfmtdnone", 9)) k |= K_NONE;
    uint32_t alen = 0;
    const uint8_t *a = att_auth(r->attestation_object, &alen);
    if (a && alen >= 55 && a[32] & 0x40) {
        k |= auth_checks(a, alen);
        uint32_t idlen = (uint32_t)a[53] << 8 | a[54];
        if (55 + idlen <= alen && same(a + 55, idlen, r->id.p, r->id.len)) k |= K_SAME_ID;
    }
    if (empty(r->authenticator_data) && empty(r->signature) && empty(r->user_handle)
        && (status == CD_PASSKEY_DONE || (empty(r->id) && empty(r->client_data_json) && empty(r->attestation_object))))
        k |= K_EMPTY;
    if (status == CD_PASSKEY_DONE && r->id.len <= sizeof made_id) {
        __builtin_memcpy(made_id, r->id.p, r->id.len);
        made_id_len = r->id.len;
    }
    land(token, status, k);
}
void cd_on_passkey_asserted(uint32_t token, uint32_t status, const struct cd_passkey_result *r) {
    uint32_t k = status == CD_PASSKEY_DONE ? K_DONE : 0;
    k |= client_checks(r->client_data_json, "\"type\":\"webauthn.get\"", CHALLENGE_SIGN);
    k |= auth_checks(r->authenticator_data.p, r->authenticator_data.len);
    if (made_id_len && same(r->id.p, r->id.len, made_id, made_id_len)) k |= K_SAME_ID;
    if (same(r->user_handle.p, r->user_handle.len, USER_ID, sizeof USER_ID)) k |= K_USER;
    if (r->signature.len >= 8 && r->signature.p[0] == 0x30) k |= K_SIGNATURE;
    if (empty(r->attestation_object)
        && (status == CD_PASSKEY_DONE || (empty(r->id) && empty(r->client_data_json) && empty(r->authenticator_data)
            && empty(r->signature) && empty(r->user_handle))))
        k |= K_EMPTY;
    land(token, status, k);
}

/* The buttons: make (a passkey for RP), sign (a sign-in at RP), wrong (a passkey for a host that is not the
 * page's). Each click asks with the next token. */
static cd_id make, sign, wrong;
static uint32_t next_token = 1, sign_timeout = 60000;
EXPORT("set_sign_timeout") void set_sign_timeout(uint32_t ms) { sign_timeout = ms; }
EXPORT("last_token") uint32_t last_token(void) { return next_token - 1; }
EXPORT("rec") int32_t rec_field(uint32_t token, uint32_t f) {
    uint32_t k = token % RECORDS;
    return f == 0 ? rec[k].status : f == 1 ? (int32_t)rec[k].calls : f == 2 ? (int32_t)rec[k].checks : rec[k].named;
}
static void button(cd_id *id, const char *name) {
    cd_open("button");
    cd_attr("id", name);
    cd_listen(*id = cd_id_new(), CD_EV_CLICK);
    cd_text(name);
    cd_close();
}
void cd_main(void) {
    for (int i = 0; i < RECORDS; i++) rec[i].status = -1;
    button(&make, "make");
    button(&sign, "sign");
    button(&wrong, "wrong");
}
void cd_on_event(const cd_event_rec *e) {
    if (e->type != CD_EV_CLICK) return;
    uint32_t token = next_token++;
    if (e->id == (int32_t)make || e->id == (int32_t)wrong) {
        struct cd_passkey_create_opts o = {
            .rp_id = e->id == (int32_t)make ? RP : "example.com",
            .rp_name = "cdom test",
            .user_id = {USER_ID, sizeof USER_ID},
            .user_name = "ada@example.com",
            .user_display = "Ada \xc3\x89",
            .challenge = {CHALLENGE_MAKE, sizeof CHALLENGE_MAKE},
            .algs = ALGS,
            .nalgs = sizeof ALGS / sizeof ALGS[0],
            .timeout_ms = 60000,
        };
        cd_passkey_create(token, &o);
    } else if (e->id == (int32_t)sign) {
        uint8_t challenge[32]; /* on the stack, scribbled over as the call returns: read during the call */
        __builtin_memcpy(challenge, CHALLENGE_SIGN, 32);
        struct cd_passkey_get_opts o = {.rp_id = RP, .challenge = {challenge, 32}, .timeout_ms = sign_timeout};
        cd_passkey_get(token, &o);
        __builtin_memset(challenge, 0, 32);
    }
}

/* cd_b64url_encode against RFC 4648's vectors (section 10, in the url alphabet without padding), the
 * alphabet's two url characters, and the room check: a bit per case, set when it failed. */
EXPORT("b64_unit") uint32_t b64_unit(void) {
    static const char *in[] = {"", "f", "fo", "foo", "foob", "fooba", "foobar", "\xfb\xff\xbf", "\xfb\xef"};
    static const char *out[] = {"", "Zg", "Zm8", "Zm9v", "Zm9vYg", "Zm9vYmE", "Zm9vYmFy", "-_-_", "--8"};
    uint32_t failed = 0, n = sizeof in / sizeof in[0];
    char buf[16];
    for (uint32_t i = 0; i < n; i++) {
        __builtin_memset(buf, '#', sizeof buf);
        uint32_t want = length(out[i]);
        uint32_t got = cd_b64url_encode((const uint8_t *)in[i], length(in[i]), buf, sizeof buf);
        if (got != want || !same((const uint8_t *)buf, want + 1, (const uint8_t *)out[i], want + 1)) failed |= 1u << i;
    }
    /* "foo" needs 4 and its NUL: a cap of 5 holds it, a cap of 4 gives 0 and an empty out, 0 writes nothing. */
    __builtin_memset(buf, '#', sizeof buf);
    if (cd_b64url_encode((const uint8_t *)"foo", 3, buf, 5) != 4 || buf[4] != 0) failed |= 1u << n;
    __builtin_memset(buf, '#', sizeof buf);
    if (cd_b64url_encode((const uint8_t *)"foo", 3, buf, 4) != 0 || buf[0] != 0 || buf[1] != '#') failed |= 1u << (n + 1);
    __builtin_memset(buf, '#', sizeof buf);
    if (cd_b64url_encode((const uint8_t *)"f", 1, buf, 0) != 0 || buf[0] != '#') failed |= 1u << (n + 2);
    return failed;
}
