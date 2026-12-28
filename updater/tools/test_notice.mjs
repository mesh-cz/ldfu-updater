// Run with node --test tools/test_notice.mjs in updater/.
// A newer updater on the site: arrow on the Settings tab, notice on the Update tab, outlined card.
import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import vm from "node:vm";

const html = readFileSync(new URL("../web/index.html", import.meta.url), "utf8");
const part = (start, end) => html.slice(html.indexOf(start), html.indexOf(end, html.indexOf(start)));

function page({ ver = "1.1.0", site = "1.2.2", own = false, board = "xiao_s3_wio" } = {}) {
  const els = {};
  const $ = (id) => els[id] || (els[id] = {
    id, hidden: false, textContent: "", className: "", disabled: false,
    cls: new Set(), classList: { toggle(c, on) { on ? els[id].cls.add(c) : els[id].cls.delete(c); } },
  });
  const ctx = {
    $, own, info: { ver, board },
    otaTools: { state: "ok", base: "", data: { version: site, boards: [{ id: board, files: { app: {} } }] } },
    UPDATERS: { xiao_s3_wio: "XIAO" }, busy: () => false, loadOtaTools() {},
    t: (k, ...a) => `${k}(${a.join(",")})`, showTab() {}, window: {}, document: {},
  };
  vm.runInNewContext(part("function verKey(", "// the file must be") +
    part("function renderOta()", "// ---- update history ----") + "renderOta();", ctx);
  return els;
}

test("newer updater on the site: arrow, notice, outlined card, primary button", () => {
  const e = page();
  assert.equal(e.bSettings.textContent, "↑");
  assert.equal(e.updNew.hidden, false);
  assert.equal(e.updNewText.textContent, "updNew(1.2.2,1.1.0)");
  assert.ok(e.otaSec.cls.has("new"));
  assert.equal(e.otaToolsGo.hidden, false);
  assert.equal(e.otaToolsGo.className, "");
});

test("same or older version, a test build, or the updater's own Wi-Fi: nothing", () => {
  for (const o of [{ ver: "1.2.2" }, { ver: "1.2.2rc.1", site: "1.2.1" }, { own: true }, { board: "heltec_v4", ver: "1.2.2" }]) {
    const e = page(o);
    assert.equal(e.bSettings.textContent, "", JSON.stringify(o));
    assert.equal(e.updNew.hidden, true, JSON.stringify(o));
    assert.ok(!e.otaSec.cls.has("new"), JSON.stringify(o));
  }
  assert.equal(page({ ver: "1.2.2" }).otaToolsGo.className, "sec");
});

test("every language has the notice texts", () => {
  for (const k of ["updNew:", "updNewGo:"]) assert.equal(html.split("\n    " + k).length - 1, 5, k);
});
