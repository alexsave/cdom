// Runs tests/out/credentials.html (tests/credentials.c) in headless Chrome, served from localhost (a secure
// context), with a virtual authenticator from CDP's WebAuthn domain (ctap2, internal, resident keys, user
// verification). Every call is made from a real click (Input.dispatchMouseEvent) on the page's buttons, and
// every answer is checked in C: the page's records hold a status and the bits of the checks that passed.
// Then the failures: an rp id that is not the page's host (FAILED), user verification failing and no
// authenticator at all (CANCELLED, Chrome's NotAllowedError), and no WebAuthn (UNAVAILABLE). Exit 1 on any failure.
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { launch, sleep } from './cdp.mjs';
const top = path.resolve(path.dirname(new URL(import.meta.url).pathname), '..');
const root = path.join(top, 'tests/out');
const types = { '.html': 'text/html', '.wasm': 'application/wasm', '.js': 'text/javascript' };
const srv = http.createServer((q, r) => { const f = path.join(root, q.url.split(/[?#]/)[0]);
    fs.readFile(f, (e, b) => { if (e) { r.writeHead(404); r.end(); return; } r.writeHead(200, { 'content-type': types[path.extname(f)] }); r.end(b); }); }).listen(0, '127.0.0.1');
await new Promise((r) => srv.on('listening', r));
const S = { FAILED: 0, DONE: 1, UNAVAILABLE: 2, CANCELLED: 3 };
// tests/credentials.c's check bits.
const K = { DONE: 1, TYPE: 2, CHALLENGE: 4, RP_HASH: 8, FLAGS: 16, SAME_ID: 32, USER: 64, SIGNATURE: 128, EMPTY: 256, NONE: 512 };
const names = (bits) => Object.keys(K).filter((k) => bits & K[k]).join(' ');
const CREATED = K.DONE | K.TYPE | K.CHALLENGE | K.RP_HASH | K.FLAGS | K.SAME_ID | K.EMPTY | K.NONE;
const ASSERTED = K.DONE | K.TYPE | K.CHALLENGE | K.RP_HASH | K.FLAGS | K.SAME_ID | K.USER | K.SIGNATURE | K.EMPTY;
const USER_ID = Buffer.from([0x75, 0x31, 0x00, 0xfe, 0x7a, 0x99, 0x01, 0x42]).toString('base64');

const b = await launch();
let fails = 0;
const ok = (c, m, why = '') => { if (!c) { fails++; console.log('FAIL', m + (why ? ': ' + why : '')); } else console.log('ok  ', m); };
const E = b.evaluate;
// status as it came, and named: which of cdom_credentials.h's CD_PASSKEY_* it equals (S's numbering, 9 none).
const rec = async (t) => { const [status, calls, checks, named] = await E(`[0, 1, 2, 3].map((f) => X.rec(${t}, f))`);
    return { status: status === named ? status : `${status} named ${named}`, calls, checks, names: names(checks) }; };
// Clicks the button and waits for the answer to the token that click asked with.
const click = async (id, ms = 15000) => {
    const { x, y } = await E(`(() => { const r = document.getElementById('${id}').getBoundingClientRect(); return { x: r.x + r.width / 2, y: r.y + r.height / 2 }; })()`);
    for (const type of ['mousePressed', 'mouseReleased']) await b.send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 });
    const t = await E('X.last_token()');
    for (let i = 0; i < ms / 25 && (await E(`X.rec(${t}, 0)`)) === -1; i++) await sleep(25);
    return rec(t);
};
try {
    await b.send('Page.navigate', { url: `http://localhost:${srv.address().port}/credentials.html` });
    for (let i = 0; i < 100 && !(await E('!!window.READY')); i++) await sleep(50);
    ok(await E('!!window.READY && isSecureContext'), 'the page started, in a secure context (localhost)');
    const unit = await E('X.b64_unit()');
    ok(unit === 0, 'cd_b64url_encode: RFC 4648\'s vectors in the url alphabet without padding, - and _, and the room check', `failed cases (bits) ${unit.toString(2)}`);

    // What the shim asks for, as the page's own wrapper of the browser's create and get records it: Chrome's virtual
    // authenticator refuses a discoverable get without user verification whatever userVerification says, so the
    // ask itself is checked.
    await E(`window.ASKED = []; for (const m of ['create', 'get']) { const f = CredentialsContainer.prototype[m];
        CredentialsContainer.prototype[m] = function (o) { const p = o.publicKey, s = p.authenticatorSelection;
            ASKED.push(m === 'create' ? [m, s.userVerification, s.residentKey, p.attestation, p.pubKeyCredParams.map((c) => c.alg)].join(' ')
              : [m, p.userVerification, p.allowCredentials ? 'allow' : 'discoverable', p.timeout].join(' '));
            return f.call(this, o); }; }`);
    const en = await b.send('WebAuthn.enable', { enableUI: false });
    ok(!en.error, 'the WebAuthn domain is there', JSON.stringify(en.error));
    const { result: { authenticatorId } } = await b.send('WebAuthn.addVirtualAuthenticator', { options:
        { protocol: 'ctap2', transport: 'internal', hasResidentKey: true, hasUserVerification: true, isUserVerified: true, automaticPresenceSimulation: true } });

    const made = await click('make');
    ok(made.status === S.DONE && made.checks === CREATED && made.calls === 1,
      'create: DONE once; clientDataJSON webauthn.create with the base64url challenge; attestation none; the attested rpIdHash, UP and UV, and credential id equal to rawId', JSON.stringify(made));
    const held = (await b.send('WebAuthn.getCredentials', { authenticatorId })).result.credentials;
    ok(held.length === 1 && held[0].isResidentCredential && held[0].rpId === 'localhost' && held[0].userHandle === USER_ID
      && held[0].userName === 'ada@example.com' && held[0].userDisplayName === 'Ada \u00c9',
      'the authenticator holds one discoverable credential for localhost, with the user id, name and display name C sent',
      JSON.stringify(held.map((c) => [c.rpId, c.isResidentCredential, c.userHandle, c.userName, c.userDisplayName])));

    const signed = await click('sign');
    ok(signed.status === S.DONE && signed.checks === ASSERTED && signed.calls === 1,
      'get: DONE once; the same credential id; webauthn.get with the base64url challenge (C wiped it as the call returned); rpIdHash = SHA-256("localhost"); userHandle = user_id; a signature',
      JSON.stringify(signed));

    const asked = await E('ASKED.slice()');
    ok(asked.join() === 'create required required none -7,-8,-257,get required discoverable 60000',
      'the asks: create with user verification and a resident key required, attestation none, the algorithms in C\'s order; get with user verification required, no allowCredentials, the timeout', JSON.stringify(asked));
    const wrong = await click('wrong');
    ok(wrong.status === S.FAILED && wrong.checks === K.EMPTY && wrong.calls === 1, 'create with an rp id not the page\'s host: FAILED (SecurityError), every field empty', JSON.stringify(wrong));

    await b.send('WebAuthn.setUserVerified', { authenticatorId, isUserVerified: false });
    const unverified = await click('sign');
    ok(unverified.status === S.CANCELLED && unverified.checks === K.EMPTY && unverified.calls === 1,
      'get with user verification failing: CANCELLED (NotAllowedError), every field empty', JSON.stringify(unverified));

    // An authenticator that cannot verify the user, holding the same credential: user verification is
    // required, so both ceremonies refuse (with "preferred" they would succeed).
    await b.send('WebAuthn.removeVirtualAuthenticator', { authenticatorId });
    const { result: { authenticatorId: noUv } } = await b.send('WebAuthn.addVirtualAuthenticator', { options:
        { protocol: 'ctap2', transport: 'internal', hasResidentKey: true, hasUserVerification: false, automaticPresenceSimulation: true } });
    await b.send('WebAuthn.addCredential', { authenticatorId: noUv, credential: held[0] });
    const noUvGet = await click('sign');
    ok(noUvGet.status === S.CANCELLED && noUvGet.checks === K.EMPTY && noUvGet.calls === 1,
      'get on an authenticator without user verification: CANCELLED (NotAllowedError), every field empty', JSON.stringify(noUvGet));
    const noUvMake = await click('make');
    ok(noUvMake.status === S.CANCELLED && noUvMake.checks === K.EMPTY && noUvMake.calls === 1,
      'create on an authenticator without user verification: CANCELLED (NotAllowedError), every field empty', JSON.stringify(noUvMake));
    await b.send('WebAuthn.removeVirtualAuthenticator', { authenticatorId: noUv });
    await E('X.set_sign_timeout(1000)');
    const none = await click('sign');
    ok(none.status === S.CANCELLED && none.checks === K.EMPTY && none.calls === 1,
      'get with no authenticator: CANCELLED when the 1 s timeout passes (NotAllowedError), every field empty', JSON.stringify(none));

    await E('window.HAD = Object.getOwnPropertyDescriptor(Navigator.prototype, "credentials"); Object.defineProperty(Navigator.prototype, "credentials", { get: () => undefined, configurable: true })');
    const bare = await click('make', 3000);
    ok(bare.status === S.UNAVAILABLE && bare.checks === K.EMPTY && bare.calls === 1, 'no navigator.credentials: UNAVAILABLE at once, every field empty', JSON.stringify(bare));
    await E('Object.defineProperty(Navigator.prototype, "credentials", HAD); delete window.PublicKeyCredential');
    const nopkc = await click('sign', 3000);
    ok(nopkc.status === S.UNAVAILABLE && nopkc.checks === K.EMPTY && nopkc.calls === 1, 'no PublicKeyCredential: UNAVAILABLE at once, every field empty', JSON.stringify(nopkc));
    ok(b.exceptions.length === 0, 'no page exception', b.exceptions.join('; '));
} catch (e) {
    fails++;
    console.log('FAIL', e.stack || e);
} finally {
    await b.close();
    srv.close();
}
console.log(fails ? `${fails} failed` : 'all passed');
process.exit(fails ? 1 : 0);
