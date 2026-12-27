# Ask Gemini for Pebble

Speak a question to your Pebble, read Gemini's answer on the watch.

    watch (dictation) -> phone (PebbleKit JS) -> Gemini API -> phone -> watch

## Status
The phone-side code passes tests against a fake watch and fake Gemini, and the C code
type-checks against a stand-in header. It has NOT been built with the real Pebble SDK,
run in an emulator, or sent a real Gemini request.

## Build in the browser (CloudPebble)
1. Open https://developer.repebble.com/sdk/cloud/ and go to CloudPebble.
2. Import this zip.
3. Check that `@rebble/clay` (^1.1.0) is listed under Dependencies.
4. Build, then install to your watch through the Pebble phone app.

## Or build locally (Mac, Linux, WSL)
    uv tool install pebble-tool --python 3.13
    pebble sdk install latest
    npm install
    pebble build
    pebble install --phone <phone IP>

## Set up
1. Create a key at https://aistudio.google.com
2. In the Pebble phone app, open Ask Gemini's settings, paste the key and save.

## Controls
- Opening the app starts listening
- SELECT: ask again (follow-ups keep context)
- Hold SELECT: new chat
- UP / DOWN: scroll

## Notes
- Works on all microphone models (Time, Time Round, Pebble 2, Pebble 2 Duo, Time 2, Round 2).
- Free-tier Gemini prompts may be used by Google to improve its products.
- The API key is stored on your phone and is not sent to the watch.
- Replies are capped at about 2,400 bytes.

## Tests
    node test/test_js.js
    gcc -std=c99 -Wall -Werror -fsyntax-only -Itest src/c/main.c
