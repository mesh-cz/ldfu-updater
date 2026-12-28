// Run with node --test tools/test_token.mjs in updater/.
// "New token": asks first only when the token shown was already copied (a repeater may wait for it).
import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import vm from "node:vm";

const html = readFileSync(new URL("../web/index.html", import.meta.url), "utf8");
const part = (start, end) => html.slice(html.indexOf(start), html.indexOf(end, html.indexOf(start)));

function page({ copied = false, answer = false, old = false } = {}) {
  const els = {}, asked = [];
  const $ = (id) => els[id] || (els[id] = {
    id, value: "", textContent: "", disabled: false,
    classList: { toggle() {} }, addEventListener() {},
  });
  const store = {};
  const ctx = {
    $, asked, info: null, lang: "cs", LOCALE: {}, updTok: null, tokens: new Map(), F_TOKEN: 1,
    t: (k, ...a) => `${k}(${a.join(",")})`, confirm: (q) => (asked.push(q), answer),
    crypto: globalThis.crypto, Date, JSON, setTimeout() {}, document: { activeElement: null },
    localStorage: { getItem: (k) => store[k] ?? null, setItem: (k, v) => { store[k] = v; }, removeItem: (k) => { delete store[k]; } },
    renderReps() {}, tokOn: () => false, send() {}, getSelection() {}, el: () => ({ setAttribute() {}, style: {}, select() {}, remove() {} }),
  };
  if (copied) store["ldfu.cmd"] = JSON.stringify({ token: "A9C82CDD450DBAEF", freq: "869.525", at: Date.now() - (old ? 25 * 3600e3 : 60e3) });
  vm.runInNewContext(part("const CMD_KEY", "// ---- update ----") +
    "renderCmd(); globalThis.draft = () => cmdDraft;", ctx);
  return { els, asked, ctx, token: () => ctx.draft().token };
}

test("token not copied yet: new token at once, no question", () => {
  const p = page();
  const before = p.token();
  p.els.cmdNew.onclick();
  assert.equal(p.asked.length, 0);
  assert.notEqual(p.token(), before);
  assert.match(p.token(), /^[0-9A-F]{16}$/);
});

test("token copied: asks, No keeps it, Yes makes a new one", () => {
  const no = page({ copied: true, answer: false });
  assert.equal(no.token(), "A9C82CDD450DBAEF");
  no.els.cmdNew.onclick();
  assert.equal(no.asked.length, 1);
  assert.match(no.asked[0], /^cmdNewQ\(A9C82CDD450DBAEF,/);
  assert.equal(no.token(), "A9C82CDD450DBAEF");
  assert.match(no.els.cmdLine.textContent, /A9C82CDD450DBAEF$/);

  const yes = page({ copied: true, answer: true });
  yes.els.cmdNew.onclick();
  assert.equal(yes.asked.length, 1);
  assert.notEqual(yes.token(), "A9C82CDD450DBAEF");
  yes.els.cmdNew.onclick();   // the new token is not copied yet: no second question
  assert.equal(yes.asked.length, 1);
});

test("copied token older than 24 h: no question", () => {
  const p = page({ copied: true, old: true });
  p.els.cmdNew.onclick();
  assert.equal(p.asked.length, 0);
});

test("every language has the question", () => {
  assert.equal(html.split("\n    cmdNewQ:").length - 1, 5);
});
