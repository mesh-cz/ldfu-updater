// Run with node --test tools/test_sources.mjs in updater/.
import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import vm from "node:vm";

const html = readFileSync(new URL("../web/index.html", import.meta.url), "utf8");
const part = (start, end) => html.slice(html.indexOf(start), html.indexOf(end, html.indexOf(start)));
const primary = "https://www.ldfu.eu", mirror = "https://ldfu-eu.pages.dev";
function setup(fetch, site = "ldfu") {
  const help = {};
  return vm.runInNewContext(part("const SITES =", "const siteText =") +
    part("async function fetchFile(", "// the address of a file") +
    "({fetchFile,siteJson,site})", {
      fetchBytes: fetch, TextDecoder, info: {site}, lang: "cs", $: () => help
    });
}

test("unavailable domain, localized help and legacy manifest", async () => {
  const api = setup(async url => {
    if (url.startsWith(primary)) throw Error("offline");
    return new TextEncoder().encode(JSON.stringify({version:"1.2.0", boards:[]}));
  });
  assert.equal(api.site().help("cs"), mirror + "/cz/docs/");
  assert.equal((await api.siteJson("/files/updater/updater.json")).base, mirror);
  assert.equal(setup(null, "cz").site().help("cs"), "https://tools.meshcore.cz/ldfu/napoveda");
});

test("same file after a transport failure, never switch on returned bytes", async () => {
  const calls = [], path = "/files/updater/1.2.0/file.bin";
  const api = setup(async url => {
    calls.push(url);
    if (url.startsWith(primary)) throw Error("timeout");
    return [1];
  });
  await api.fetchFile(primary + path);
  assert.deepEqual(calls, [primary + path, mirror + path]);
  const down = setup(async () => { throw Error("offline"); });
  assert.equal(await down.siteJson(path), null);
  await assert.rejects(down.fetchFile(primary + path));
  let attempts = 0;
  await setup(async () => { attempts++; return []; }).fetchFile(primary + path);
  assert.equal(attempts, 1);
});
