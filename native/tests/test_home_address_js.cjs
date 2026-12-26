#!/usr/bin/env node
// Checks how the home page turns typed text into a URL. No browser needed.
"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const path = require("node:path");

const html = fs.readFileSync(path.join(__dirname, "../../installer/www/inicio.html"), "utf8");
const source = html.match(/function target\(value\)\{[\s\S]*?\n\}/);
assert(source, "home page must define target(value)");
const target = vm.runInNewContext("(" + source[0] + ")", {encodeURIComponent});
const search = text => "https://lite.duckduckgo.com/lite/?q=" + encodeURIComponent(text);

for (const [typed, expected] of [
  ["https://a.test/x", "https://a.test/x"],
  ["file:///storage/a.html", "file:///storage/a.html"],
  ["about:blank", "about:blank"],
  ["wikipedia.org", "https://wikipedia.org"],
  ["pt.m.wikipedia.org/wiki/Fogo?x=1", "https://pt.m.wikipedia.org/wiki/Fogo?x=1"],
  ["site.com:8443/a", "https://site.com:8443/a"],
  ["192.168.0.1", "http://192.168.0.1"],
  ["192.168.0.1:8080/admin", "http://192.168.0.1:8080/admin"],
  ["localhost:8000", "http://localhost:8000"],
  ["fogo", search("fogo")],
  ["receita de bolo", search("receita de bolo")],
  ["3.14", search("3.14")],
  ["ana@site.com", search("ana@site.com")],
  ["fim...", search("fim...")],
  ["javascript:alert(1)", search("javascript:alert(1)")],
]) assert.equal(target(typed), expected, typed);
console.log("HOME_ADDRESS=PASS");
