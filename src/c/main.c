#include <pebble.h>

#define PROMPT_SIZE    512
#define REPLY_SIZE     2600
#define SCREEN_SIZE    (PROMPT_SIZE + REPLY_SIZE + 8)
#define INBOX_SIZE     1024
#define OUTBOX_SIZE    640
#define TIMEOUT_MS     45000
#define RETRY_MS       800
#define MAX_RETRIES    3
#define MARGIN         4

static Window *s_window;
static ScrollLayer *s_scroll;
static TextLayer *s_text;
static DictationSession *s_dictation;
static AppTimer *s_timeout_timer;
static AppTimer *s_retry_timer;

static char s_prompt[PROMPT_SIZE];
static char s_reply[REPLY_SIZE];
static char s_screen[SCREEN_SIZE];
static int32_t s_request_id;
static int s_next_chunk;
static int s_retries;
static bool s_waiting;
static bool s_reset_pending;

static void send_pending(void);

// ---------- Screen ----------

static void show_text(const char *text) {
  if (text != s_screen) {
    snprintf(s_screen, sizeof(s_screen), "%s", text);
  }
  GRect bounds = layer_get_bounds(window_get_root_layer(s_window));
  int width = bounds.size.w - 2 * MARGIN;

  // Start tall so the whole string lays out, then shrink to fit.
  layer_set_frame(text_layer_get_layer(s_text), GRect(MARGIN, 0, width, 8000));
  text_layer_set_text(s_text, s_screen);
#if defined(PBL_ROUND)
  text_layer_enable_screen_text_flow_and_paging(s_text, MARGIN);
#endif
  GSize size = text_layer_get_content_size(s_text);
  layer_set_frame(text_layer_get_layer(s_text), GRect(MARGIN, 0, width, size.h + 8));
  scroll_layer_set_content_size(s_scroll, GSize(bounds.size.w, size.h + 16));
  scroll_layer_set_content_offset(s_scroll, GPointZero, false);
}

// ---------- Timers ----------

static void cancel_timers(void) {
  if (s_timeout_timer) {
    app_timer_cancel(s_timeout_timer);
    s_timeout_timer = NULL;
  }
  if (s_retry_timer) {
    app_timer_cancel(s_retry_timer);
    s_retry_timer = NULL;
  }
}

static void fail(const char *message) {
  cancel_timers();
  s_waiting = false;
  snprintf(s_screen, sizeof(s_screen), "%s\n\nPress SELECT to try again.", message);
  show_text(s_screen);
  vibes_double_pulse();
}

static void timeout_callback(void *data) {
  s_timeout_timer = NULL;
  fail("No response. Check the phone connection.");
}

static void arm_timeout(void) {
  if (s_timeout_timer) {
    app_timer_cancel(s_timeout_timer);
  }
  s_timeout_timer = app_timer_register(TIMEOUT_MS, timeout_callback, NULL);
}

// ---------- Sending ----------

static void retry_callback(void *data) {
  s_retry_timer = NULL;
  send_pending();
}

static void schedule_retry(void) {
  if (s_retry_timer) {
    return;
  }
  if (++s_retries > MAX_RETRIES) {
    fail("Couldn't reach the phone.");
    return;
  }
  s_retry_timer = app_timer_register(RETRY_MS, retry_callback, NULL);
}

static void send_pending(void) {
  DictionaryIterator *out;
  if (app_message_outbox_begin(&out) != APP_MSG_OK) {
    schedule_retry();
    return;
  }
  if (s_reset_pending) {
    dict_write_uint8(out, MESSAGE_KEY_RESET, 1);
  } else {
    dict_write_int32(out, MESSAGE_KEY_REQUEST_ID, s_request_id);
    dict_write_cstring(out, MESSAGE_KEY_PROMPT, s_prompt);
  }
  if (app_message_outbox_send() != APP_MSG_OK) {
    schedule_retry();
  }
}

static void outbox_sent(DictionaryIterator *iter, void *context) {
  s_retries = 0;
  if (dict_find(iter, MESSAGE_KEY_RESET)) {
    s_reset_pending = false;
    if (s_retry_timer) {
      app_timer_cancel(s_retry_timer);
      s_retry_timer = NULL;
    }
    // A question asked while the reset was in flight goes next.
    if (s_waiting) {
      send_pending();
    }
  }
}

static void outbox_failed(DictionaryIterator *iter, AppMessageResult reason, void *context) {
  if (s_waiting || s_reset_pending) {
    schedule_retry();
  }
}

// ---------- Receiving ----------

static void inbox_received(DictionaryIterator *iter, void *context) {
  Tuple *id = dict_find(iter, MESSAGE_KEY_REQUEST_ID);
  if (!s_waiting || !id || id->value->int32 != s_request_id) {
    return;  // stale or unexpected reply
  }

  Tuple *error = dict_find(iter, MESSAGE_KEY_ERROR);
  if (error) {
    fail(error->value->cstring);
    return;
  }

  Tuple *chunk = dict_find(iter, MESSAGE_KEY_CHUNK);
  Tuple *index = dict_find(iter, MESSAGE_KEY_CHUNK_INDEX);
  Tuple *count = dict_find(iter, MESSAGE_KEY_CHUNK_COUNT);
  if (!chunk || !index || !count || index->value->int32 != s_next_chunk) {
    return;
  }

  size_t used = strlen(s_reply);
  snprintf(s_reply + used, sizeof(s_reply) - used, "%s", chunk->value->cstring);
  s_next_chunk++;

  if (s_next_chunk < count->value->int32) {
    arm_timeout();
    return;
  }

  cancel_timers();
  s_waiting = false;
  snprintf(s_screen, sizeof(s_screen), "> %s\n\n%s", s_prompt, s_reply);
  show_text(s_screen);
  vibes_short_pulse();
  light_enable_interaction();
}

// ---------- Dictation ----------

static void ask(const char *prompt) {
  cancel_timers();
  snprintf(s_prompt, sizeof(s_prompt), "%s", prompt);
  s_reply[0] = '\0';
  s_next_chunk = 0;
  s_retries = 0;
  s_request_id++;
  s_waiting = true;

  snprintf(s_screen, sizeof(s_screen), "> %s\n\nThinking...", s_prompt);
  show_text(s_screen);
  arm_timeout();
  send_pending();
}

static void dictation_callback(DictationSession *session, DictationSessionStatus status,
                               char *transcription, void *context) {
  if (status == DictationSessionStatusSuccess) {
    ask(transcription);
  } else if (status != DictationSessionStatusFailureTranscriptionRejected) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Dictation failed: %d", (int)status);
  }
}

static void start_dictation(void) {
#if defined(PBL_MICROPHONE)
  // Created on demand: creation fails while the phone is disconnected.
  if (!s_dictation) {
    s_dictation = dictation_session_create(PROMPT_SIZE, dictation_callback, NULL);
  }
  if (s_dictation) {
    dictation_session_start(s_dictation);
  } else {
    show_text("Dictation isn't available. Check that your phone is connected.");
  }
#else
  show_text("This watch has no microphone.");
#endif
}

static void auto_start(void *data) {
  start_dictation();
}

// ---------- Buttons ----------

static void select_click(ClickRecognizerRef recognizer, void *context) {
  start_dictation();
}

static void select_long_click(ClickRecognizerRef recognizer, void *context) {
  cancel_timers();
  s_waiting = false;
  s_retries = 0;
  s_reset_pending = true;
  show_text("New chat.\n\nPress SELECT to ask.");
  vibes_short_pulse();
  send_pending();
}

static void click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
  window_long_click_subscribe(BUTTON_ID_SELECT, 600, select_long_click, NULL);
}

// ---------- Window ----------

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  s_scroll = scroll_layer_create(bounds);
  scroll_layer_set_callbacks(s_scroll, (ScrollLayerCallbacks) {
    .click_config_provider = click_config,
  });
  scroll_layer_set_click_config_onto_window(s_scroll, window);
#if defined(PBL_ROUND)
  scroll_layer_set_paging(s_scroll, true);
#endif

  s_text = text_layer_create(GRect(MARGIN, 0, bounds.size.w - 2 * MARGIN, 8000));
  text_layer_set_font(s_text, fonts_get_system_font(
      bounds.size.w >= 200 ? FONT_KEY_GOTHIC_28 : FONT_KEY_GOTHIC_24));
  text_layer_set_text_alignment(s_text, PBL_IF_ROUND_ELSE(GTextAlignmentCenter,
                                                          GTextAlignmentLeft));
  scroll_layer_add_child(s_scroll, text_layer_get_layer(s_text));
  layer_add_child(root, scroll_layer_get_layer(s_scroll));

  show_text("Press SELECT to ask Gemini.\n\nHold SELECT for a new chat.");
}

static void window_unload(Window *window) {
  text_layer_destroy(s_text);
  scroll_layer_destroy(s_scroll);
}

static void init(void) {
  s_request_id = (int32_t)time(NULL);

  app_message_register_inbox_received(inbox_received);
  app_message_register_outbox_sent(outbox_sent);
  app_message_register_outbox_failed(outbox_failed);
  app_message_open(INBOX_SIZE, OUTBOX_SIZE);

  s_window = window_create();
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload,
  });
  window_stack_push(s_window, true);

  // Go straight to listening on launch.
  app_timer_register(500, auto_start, NULL);
}

static void deinit(void) {
  cancel_timers();
#if defined(PBL_MICROPHONE)
  if (s_dictation) {
    dictation_session_destroy(s_dictation);
  }
#endif
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
