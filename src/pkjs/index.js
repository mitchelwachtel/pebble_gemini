var Clay = require('@rebble/clay');
var clayConfig = require('./config');
// Handle events ourselves so the API key is never sent to the watch.
var clay = new Clay(clayConfig, null, { autoHandleEvents: false });

var DEFAULT_MODEL = 'gemini-3.5-flash-lite';
var SYSTEM_PROMPT = 'You are answering on a tiny smartwatch screen. Reply in plain text ' +
  'with no markdown, tables, links or emoji. Be brief: under 60 words unless the user ' +
  'asks for detail. Lead with the answer.';
var CHUNK_BYTES = 500;
var MAX_REPLY_BYTES = 2400;
var MAX_HISTORY = 8; // messages (4 exchanges)

var history = [];
var currentId = null;
var currentXhr = null;

function settings() {
  try {
    return JSON.parse(localStorage.getItem('clay-settings')) || {};
  } catch (e) {
    return {};
  }
}

// Strip markdown and characters the watch fonts can't draw.
function clean(text) {
  return text
    .replace(/```[a-z]*\n?/gi, '')
    .replace(/\[([^\]]+)\]\([^)]+\)/g, '$1')
    .replace(/^#{1,6}\s+/gm, '')
    .replace(/^\s*[*+-]\s+/gm, '- ')
    .replace(/\*\*([^*]+)\*\*/g, '$1')
    .replace(/__([^_]+)__/g, '$1')
    .replace(/\*([^*\n]+)\*/g, '$1')
    .replace(/`/g, '')
    .replace(/[\u2018\u2019]/g, "'")
    .replace(/[\u201C\u201D]/g, '"')
    .replace(/[\u2013\u2014]/g, '-')
    .replace(/\u2026/g, '...')
    .replace(/\u202F|\u00A0/g, ' ')
    .replace(/[\uD800-\uDFFF\u2600-\u27BF\uFE0F\u200D]/g, '')
    .replace(/\n{3,}/g, '\n\n')
    .trim();
}

function utf8Length(ch) {
  var code = ch.charCodeAt(0);
  return code < 0x80 ? 1 : code < 0x800 ? 2 : 3;
}

// Split by UTF-8 byte count without cutting a character in half.
function chunk(text) {
  var chunks = [];
  var part = '';
  var partBytes = 0;
  var total = 0;
  for (var i = 0; i < text.length; i++) {
    var n = utf8Length(text[i]);
    if (total + n > MAX_REPLY_BYTES) {
      part += '...';
      break;
    }
    if (partBytes + n > CHUNK_BYTES) {
      chunks.push(part);
      part = '';
      partBytes = 0;
    }
    part += text[i];
    partBytes += n;
    total += n;
  }
  chunks.push(part);
  return chunks;
}

function send(message, id, onDone, attempt) {
  if (id !== currentId) return;
  attempt = attempt || 0;
  Pebble.sendAppMessage(message, onDone || function () {}, function () {
    if (attempt < 3) {
      setTimeout(function () { send(message, id, onDone, attempt + 1); }, 500);
    }
  });
}

function sendReply(id, text) {
  var chunks = chunk(text);
  (function next(i) {
    if (i >= chunks.length) return;
    send({ REQUEST_ID: id, CHUNK: chunks[i], CHUNK_INDEX: i, CHUNK_COUNT: chunks.length },
         id, function () { next(i + 1); });
  })(0);
}

function sendError(id, message) {
  send({ REQUEST_ID: id, ERROR: message }, id);
}

function errorFor(status) {
  if (status === 400) return 'Request rejected. Check your API key in settings.';
  if (status === 401 || status === 403) return 'API key refused. Check it in settings.';
  if (status === 404) return 'Model not found. Pick another in settings.';
  if (status === 429) return 'Gemini rate limit reached. Try again later.';
  if (status >= 500) return 'Gemini is having trouble. Try again.';
  return 'Gemini error ' + status + '.';
}

function ask(id, prompt) {
  var config = settings();
  var key = (config.API_KEY || '').trim();
  if (!key) {
    sendError(id, 'Add your Gemini API key in the app settings on your phone.');
    return;
  }

  var userTurn = { role: 'user', parts: [{ text: prompt }] };
  var body = {
    systemInstruction: {
      parts: [{ text: SYSTEM_PROMPT + ' The current date and time is ' + new Date().toString() + '.' }]
    },
    contents: history.concat([userTurn])
  };
  if (config.SEARCH) body.tools = [{ google_search: {} }];

  var xhr = new XMLHttpRequest();
  currentXhr = xhr;
  xhr.open('POST', 'https://generativelanguage.googleapis.com/v1beta/models/' +
    encodeURIComponent(config.MODEL || DEFAULT_MODEL) + ':generateContent');
  xhr.setRequestHeader('Content-Type', 'application/json');
  xhr.setRequestHeader('x-goog-api-key', key);
  xhr.timeout = 30000;

  xhr.onload = function () {
    if (id !== currentId) return;
    if (xhr.status !== 200) {
      console.log('Gemini HTTP ' + xhr.status + ': ' + xhr.responseText);
      var hint = config.SEARCH && (xhr.status === 400 || xhr.status === 403 || xhr.status === 429)
        ? ' Google Search needs billing; try turning it off.' : '';
      sendError(id, errorFor(xhr.status) + hint);
      return;
    }
    var answer = '';
    try {
      var parts = JSON.parse(xhr.responseText).candidates[0].content.parts;
      answer = parts
        .filter(function (p) { return p.text && !p.thought; })
        .map(function (p) { return p.text; })
        .join('');
    } catch (e) {
      console.log('Unexpected response: ' + xhr.responseText);
    }
    answer = clean(answer);
    if (!answer) {
      sendError(id, 'Gemini returned no answer. Try rephrasing.');
      return;
    }
    history = history.concat([userTurn, { role: 'model', parts: [{ text: answer }] }])
      .slice(-MAX_HISTORY);
    sendReply(id, answer);
  };
  xhr.onerror = function () { sendError(id, 'Network error. Check your phone\'s internet.'); };
  xhr.ontimeout = function () { sendError(id, 'Gemini took too long. Try again.'); };
  xhr.send(JSON.stringify(body));
}

function cancel() {
  currentId = null;
  if (currentXhr) currentXhr.abort();
  currentXhr = null;
}

Pebble.addEventListener('ready', function () {
  console.log('PebbleKit JS ready');
});

Pebble.addEventListener('appmessage', function (e) {
  var msg = e.payload;
  if (msg.RESET) {
    cancel();
    history = [];
  } else if (msg.PROMPT) {
    cancel();
    currentId = msg.REQUEST_ID;
    ask(msg.REQUEST_ID, msg.PROMPT);
  }
});

Pebble.addEventListener('showConfiguration', function () {
  Pebble.openURL(clay.generateUrl());
});

Pebble.addEventListener('webviewclosed', function (e) {
  // getSettings also saves the values to localStorage on the phone.
  if (e && e.response) clay.getSettings(e.response, false);
});
