/* cdom_credentials: passkeys (WebAuthn): a new credential made by the browser's authenticator
 * (navigator.credentials.create), and a sign-in with one (navigator.credentials.get). Link
 * src/cdom_credentials.c to use it. Both answer by token, always from the event loop, even when the
 * answer is known at once (a browser without the API).
 *
 * Both need a user gesture: call them while handling a click, a tap or a key (from cd_on_event,
 * which runs inside the browser's own event handler), not from a timer, a frame, a network answer
 * or cd_start. A browser that wants one and finds none refuses with a NotAllowedError
 * (CD_PASSKEY_CANCELLED); Safari does, Chrome lets a call outside a gesture through.
 * Both need a secure context: a page from https, or from localhost; elsewhere the browser has no
 * navigator.credentials and the answer is CD_PASSKEY_UNAVAILABLE.
 * rp_id is a host name (example.com, login.example.com, localhost): the page's own host or a
 * registrable suffix of it, never an IP address (the browser refuses one, CD_PASSKEY_FAILED).
 *
 * Every credential is discoverable (residentKey "required"), every ceremony asks for user
 * verification ("required"), and a create asks for no attestation ("none"). A get names no
 * credentials: the authenticator offers the ones it holds for rp_id.
 *
 * The answer's bytes are the browser's, unparsed: the server checks them (WebAuthn L3, 7.1 and 7.2).
 * cd_b64url_encode writes them in the form a form field or a URL carries. */
#ifndef CDOM_CREDENTIALS_H
#define CDOM_CREDENTIALS_H
#include <stdint.h>

/* The answers. FAILED: the browser refused for any other reason (an rp_id that is not the page's
 * host or a suffix of it, or an IP; a credential the authenticator already holds for this user, an
 * InvalidStateError; no algorithm it supports). DONE: the result holds the credential. UNAVAILABLE:
 * this browser has no WebAuthn (no navigator.credentials, no PublicKeyCredential, or not a secure
 * context), so the app offers another way to sign in. CANCELLED: the browser's NotAllowedError: the
 * user closed the prompt, the timeout passed, user verification failed, or no gesture. */
#define CD_PASSKEY_FAILED 0
#define CD_PASSKEY_DONE 1
#define CD_PASSKEY_UNAVAILABLE 2
#define CD_PASSKEY_CANCELLED 3

/* A byte string: len bytes at p (p may be 0 when len is 0). */
struct cd_passkey_bytes {
    const uint8_t *p;
    uint32_t len;
};

/* Every string is UTF-8 and NUL-terminated; every buffer is read during the call. */
struct cd_passkey_create_opts {
    const char *rp_id;          /* the relying party's host name */
    const char *rp_name;        /* its name, shown in the prompt */
    struct cd_passkey_bytes user_id; /* the account's handle, 1 to 64 bytes, never personal data */
    const char *user_name;      /* the account's name (an email, a login) */
    const char *user_display;   /* the name shown to the user */
    struct cd_passkey_bytes challenge; /* the server's challenge, at least 16 random bytes */
    const int32_t *algs;        /* the COSE algorithms in order of preference (-7 ES256, -8 EdDSA, -257 RS256) */
    uint32_t nalgs;
    uint32_t timeout_ms;        /* a hint to the browser; 0 leaves it out */
};

struct cd_passkey_get_opts {
    const char *rp_id;
    struct cd_passkey_bytes challenge;
    uint32_t timeout_ms;
};

/* The credential, its bytes valid only until the hook returns (copy what is kept). id is the rawId.
 * A create fills attestation_object and leaves the rest empty; a get fills authenticator_data,
 * signature and user_handle (the user_id the create gave) and leaves attestation_object empty.
 * Any answer but DONE has every field empty. */
struct cd_passkey_result {
    struct cd_passkey_bytes id;
    struct cd_passkey_bytes client_data_json;
    struct cd_passkey_bytes attestation_object;
    struct cd_passkey_bytes authenticator_data;
    struct cd_passkey_bytes signature;
    struct cd_passkey_bytes user_handle;
};

/* Makes a new passkey for o's user at o's relying party; the answer is
 * cd_on_passkey_created(token, status, result): DONE, CANCELLED, FAILED or UNAVAILABLE. */
void cd_passkey_create(uint32_t token, const struct cd_passkey_create_opts *o);

/* Signs o's challenge with a passkey the user picks; the answer is
 * cd_on_passkey_asserted(token, status, result): DONE, CANCELLED, FAILED or UNAVAILABLE. */
void cd_passkey_get(uint32_t token, const struct cd_passkey_get_opts *o);

/* The app's hooks (empty weak defaults in cdom_credentials.c). */
void cd_on_passkey_created(uint32_t token, uint32_t status, const struct cd_passkey_result *r);
void cd_on_passkey_asserted(uint32_t token, uint32_t status, const struct cd_passkey_result *r);

/* base64url (RFC 4648, section 5) of len bytes at p, without padding, into out with a NUL after it.
 * Returns the encoded length (4 characters for every 3 bytes, 2 or 3 for a last 1 or 2), or 0 and an
 * empty out when cap cannot hold it and its NUL (cap 0: nothing written). */
uint32_t cd_b64url_encode(const uint8_t *p, uint32_t len, char *out, uint32_t cap);
#endif
