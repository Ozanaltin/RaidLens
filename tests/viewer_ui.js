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
    click() { assert.ok(!this.disabled); return this.onclick(); }
}
const {webcrypto, createHash} = require("node:crypto");
const blobs = new Map(), revoked = [];
let files = 0;
function page(data=payload, crypto=webcrypto) {
    const controls = {};
    for (const [,id,attrs] of template.matchAll(/ id="(\w+)"([^>]*)>/g)) {
        controls[id] = new Control();
        controls[id].hidden = /\bhidden\b/.test(attrs);
    }
    controls.data.textContent = data;
    vm.runInNewContext(script, {
        document: {getElementById: id => controls[id], createElement: () => new Control()},
        Option: Control, setTimeout, crypto, Blob, TextEncoder,
        URL: {
            createObjectURL(blob) {
                const url = "blob:" + ++files;
                blobs.set(url,blob);
                return url;
            },
            revokeObjectURL(url) { revoked.push(url); blobs.delete(url); }
        }
    });
    return controls;
}
let ui = page();
function filter(id,value) {
    ui[id].value = value;
    ui.filters.oninput();
}
function videoFile(file={name:"same.webm"}) {
    ui.file.onchange({target:{files:[file]}});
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

// Real Blob slicing and Web Crypto, with a synthetic recording and simulated
// playback. No test depends on the browser remembering the previous page.
function restore(blob) {
    return ui.sidecar.onchange({target:{files:[blob]}});
}
async function resumeTests() {
    const block = 4*1024*1024;
    const bytes = Buffer.alloc(2*block+11, 7);
    bytes[1] = 5;
    const file = Object.assign(new Blob([bytes]), {name:"same.webm"});
    ui = page();
    videoFile(file);
    ui.mark.click();
    filter("query","+20");
    ui.video.currentTime = 12.375;
    ui.mark.click();
    const preparing = ui.prepare.click();
    assert.ok(ui.mark.disabled && ui.remove.disabled);
    await preparing;
    assert.equal(ui.download.hidden,false);
    const link = ui.download.href;
    const saved = blobs.get(link);
    const data = JSON.parse(await saved.text());
    const snapshot = JSON.parse(payload);
    assert.deepEqual(Object.keys(data),["format","review","bytes","marks","checksum"]);
    assert.deepEqual(data.marks,[[0,0],[54,12.375]]);
    assert.equal(data.review,snapshot.review_id);
    // Independent check of block order, final partial block and metadata.
    const digest = b => createHash("sha256").update(b).digest();
    const meta = ["RaidLens-marks-1", snapshot.review_id, bytes.length, data.marks,
                  [snapshot.rows[0].attempt_id,snapshot.rows[54].attempt_id]];
    const expected = digest(Buffer.concat([digest(JSON.stringify(meta)),
        digest(bytes.subarray(0,block)),digest(bytes.subarray(block,2*block)),
        digest(bytes.subarray(2*block))]));
    assert.equal(data.checksum,expected.toString("hex"));
    ui.remove.click();
    assert.ok(ui.download.hidden && !blobs.has(link));
    await restore(saved);
    assert.equal(ui.total.textContent,"1 mark"); // never merge or replace edits
    assert.ok(ui.jump.disabled);

    ui = page();
    videoFile(Object.assign(new Blob([bytes]),{name:"renamed.webm"}));
    ui.video.currentTime = 45;
    await restore(saved);
    assert.equal(ui.total.textContent,"2 marks");
    assert.equal(ui.video.currentTime,45);
    ui.marked.checked = true;
    ui.marked.onchange();
    assert.equal(ui.count.textContent,"1 of 2 attempts");
    ui.jump.click();
    assert.equal(ui.video.currentTime,0);
    ui.next.click();
    ui.jump.click();
    assert.equal(ui.video.currentTime,12.375);
    ui.remove.click();
    assert.equal(ui.count.textContent,"1 of 1 attempt");
    ui.remove.click();
    assert.equal(ui.marked.checked,false);
    assert.equal(ui.count.textContent,"1 of 55 attempts");

    async function reject(blob,reason) {
        await restore(blob);
        assert.match(ui.progress.textContent,reason);
        assert.equal(ui.total.textContent,"0 marks");
        assert.ok(ui.jump.disabled && !ui.restore.hidden);
    }
    for (const index of [0,block+10,bytes.length-1]) {
        bytes[index] ^= 1;
        videoFile(Object.assign(new Blob([bytes]),{name:file.name}));
        await reject(saved,/changed/);
        bytes[index] ^= 1;
    }
    videoFile(file.slice(0,-1));
    await reject(saved,/size/);
    videoFile(file);
    const edit = changes => new Blob([JSON.stringify({...data,...changes})]);
    await reject(edit({review:"other"}),/Different review/);
    await reject(edit({marks:[[0,0],[54,13]]}),/changed/);
    for (const pair of [[0,1],[49,2],[55,1],[-1,1],["1",1],[54,90],[54,-1],[54,null],[54]]) {
        await reject(edit({marks:[[0,0],pair]}),/Invalid/);
    }
    await reject(new Blob(["{"]),/Could not verify/);
    await reject(new Blob([Buffer.alloc(1024*1024+1)]),/Invalid/);
    videoFile({size:file.size,slice:() => new Blob([])});
    await reject(saved,/Could not verify/);

    // Pause a slice read. An old request must not publish into a later job.
    for (const replace of [true,false]) {
        let release, started;
        const reading = new Promise(resolve => { started = resolve; });
        videoFile({size:file.size,slice:() => ({arrayBuffer:() => new Promise(resolve => {
            release = resolve;
            started();
        })})});
        const old = restore(saved);
        await reading;
        if (replace) videoFile(file);
        else ui.cancel.click();
        release(new ArrayBuffer(block));
        await old;
        assert.equal(ui.total.textContent,"0 marks");
        assert.equal(ui.progress.textContent,replace ? "" : "Cancelled. Marks unchanged.");
    }
    videoFile(file);
    ui.mark.click();
    const interrupted = ui.prepare.click();
    ui.close.click();
    await interrupted;
    assert.ok(ui.download.hidden && ui.resume.hidden);
    ui = page(payload,null);
    videoFile(file);
    await reject(saved,/cannot verify/);
    ui.mark.click();
    assert.ok(!ui.jump.disabled);
}
// Node can exit with an unresolved Promise if no tasks remain.
process.exitCode = 1;
resumeTests().then(() => { process.exitCode = 0; }, error => console.error(error));
