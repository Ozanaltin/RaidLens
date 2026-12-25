// SPDX-License-Identifier: GPL-2.0-or-later
// Run via viewer_test.py. Execute only the repository script, with a minimal
// simulated DOM and media clock. This does not validate codecs or rendering.
"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const path = require("node:path");
const template = fs.readFileSync(path.join(__dirname,"../review/viewer.html"), "utf8");
const script = template.split("<script>")[1].split("</script>")[0];
const payload = fs.readFileSync(0,"utf8");

class Control {
    value = "";
    children = [];
    listeners = {};
    append(...nodes) { this.children.push(...nodes); }
    add(node) { this.append(node); }
    remove() {}
    replaceChildren() { this.children = []; }
    setAttribute(name, value) { this[name] = value; }
    removeAttribute(name) { delete this[name]; }
    getBoundingClientRect() { return {top:0, bottom:0}; }
    addEventListener(event, fn) { this.listeners[event] = fn; }
    pause() { this.paused = true; }
    load() { this.currentSrc = this.src; this.currentTime = 0; this.readyState = 0; }
    click() { assert.ok(!this.disabled); this.onclick(); }
}
const ui = {};
for (const match of template.matchAll(/ id="(\w+)"/g)) ui[match[1]] = new Control();
ui.data.textContent = payload;
const revoked = [];
let files = 0;
vm.runInNewContext(script, {
    document: {getElementById: id => ui[id], createElement: () => new Control()},
    Option: Control, setTimeout,
    URL: {createObjectURL: () => "blob:" + ++files, revokeObjectURL: url => revoked.push(url)}
});
function filter(id,value) {
    ui[id].value = value;
    ui.filters.oninput();
}
function videoFile() {
    ui.file.onchange({target:{files:[{name:"same.webm"}]}});
    Object.assign(ui.video,{videoWidth:320,duration:90,readyState:3});
    ui.video.listeners.loadeddata();
}

assert.equal(ui.count.textContent,"1 of 55 attempts");
assert.match(ui.facts.textContent,/Unknown/);
assert.equal(ui.timeline.children.filter(n => n.className === "row").length,50);
ui.more.click();
assert.equal(ui.count.textContent,"51 of 55 attempts");
ui.prev.click();
assert.equal(ui.range.textContent,"1–50");
filter("result","ambiguous");
assert.equal(ui.count.textContent,"1 of 2 attempts");
videoFile();
assert.equal(ui.actions.hidden,true);
ui.mark.onclick();
assert.equal(ui.jump.disabled,true);

filter("result","Kill");
assert.equal(ui.count.textContent,"1 of 1 attempt");
assert.match(ui.facts.textContent,/23:59:59.500.*00:11/);
assert.equal(ui.actions.hidden,false);
ui.mark.click(); // 0 is a valid position
assert.equal(ui.jump.disabled,false);
filter("result","");
filter("minimum","20");
filter("mode","Mythic+");
assert.equal(ui.count.textContent,"1 of 1 attempt");
assert.match(ui.modeLabel.textContent,/Mythic\+20/);
assert.equal(ui.jump.disabled,true);
ui.video.currentTime = 12.375;
ui.video.seeking = true;
ui.mark.onclick();
assert.equal(ui.jump.disabled,true);
ui.video.seeking = false;
ui.video.listeners.seeked();
ui.mark.click();
assert.match(ui.status.textContent,/00:12.375/);
ui.video.currentTime = 55;
filter("query","missing");
assert.equal(ui.actions.hidden,true);
assert.equal(ui.title.textContent,"No matching attempts");
filter("query","DuNGEon +20");
assert.equal(ui.video.currentTime,55);
ui.jump.click();
assert.equal(ui.video.currentTime,12.375);
filter("mode","");
filter("query","kill");
ui.jump.click();
assert.equal(ui.video.currentTime,0);
ui.remove.click();
assert.equal(ui.jump.disabled,true);
filter("query","+20");
assert.equal(ui.jump.disabled,false);
videoFile();
assert.deepEqual(revoked,["blob:1"]);
assert.equal(ui.jump.disabled,true);
ui.video.error = {};
ui.video.listeners.error();
assert.match(ui.status.textContent,/Cannot play/);
assert.equal(ui.actions.hidden,true);
ui.close.click();
assert.deepEqual(revoked,["blob:1","blob:2"]);
assert.equal(ui.video.hidden,true);
