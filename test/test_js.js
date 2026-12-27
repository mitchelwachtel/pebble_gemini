// Runs the phone-side code against a fake watch and a fake Gemini. No network.
const assert = require('assert');
const Module = require('module');

const handlers = {}, sent = [], requests = [];
let store = {};
global.localStorage = { getItem: k => store[k] || null };
global.Pebble = {
  addEventListener: (n, f) => { handlers[n] = f; },
  sendAppMessage: (m, ok) => { sent.push(m); setImmediate(ok); },
  openURL: () => {}
};
let reply = { status: 200, text: '' };
global.XMLHttpRequest = function () {
  this.headers = {};
  this.open = (m, url) => { this.url = url; };
  this.setRequestHeader = (k, v) => { this.headers[k] = v; };
  this.abort = () => {};
  this.send = body => {
    this.body = JSON.parse(body);
    requests.push(this);
    this.status = reply.status;
    this.responseText = JSON.stringify({ candidates: [{ content: { parts: [{ text: reply.text }] } }] });
    setImmediate(() => this.onload());
  };
};
const load = Module._load;
Module._load = function (name, ...rest) {
  if (name === '@rebble/clay') return function () { this.getSettings = () => {}; };
  return load.call(this, name, ...rest);
};
require('../src/pkjs/index.js');

const ask = async (id, prompt) => {
  sent.length = 0;
  handlers.appmessage({ payload: { REQUEST_ID: id, PROMPT: prompt } });
  for (let i = 0; i < 50; i++) await new Promise(r => setImmediate(r));
};

(async () => {
  await ask(1, 'hi');
  assert.match(sent[0].ERROR, /API key/);

  store['clay-settings'] = JSON.stringify({ API_KEY: 'test-key' });
  reply.text = '**Hello** \u2014 it\u2019s me \u{1F600}';
  await ask(2, 'hi');
  assert.strictEqual(sent[0].CHUNK, "Hello - it's me");
  assert.strictEqual(requests[0].headers['x-goog-api-key'], 'test-key');
  assert.ok(!requests[0].url.includes('test-key'));

  reply.text = '\u00e9'.repeat(3000);
  await ask(3, 'long');
  assert.ok(sent.length > 1);
  sent.forEach((m, i) => {
    assert.strictEqual(m.CHUNK_INDEX, i);
    assert.ok(Buffer.byteLength(m.CHUNK) <= 503);
  });
  assert.ok(Buffer.byteLength(sent.map(m => m.CHUNK).join('')) < 2600);
  assert.strictEqual(requests[1].body.contents.length, 3); // history + new turn

  handlers.appmessage({ payload: { RESET: 1 } });
  reply = { status: 429, text: '' };
  await ask(4, 'again');
  assert.match(sent[0].ERROR, /rate limit/);
  assert.strictEqual(requests[2].body.contents.length, 1);
  console.log('All phone-side tests passed');
})().catch(e => { console.error(e); process.exit(1); });
