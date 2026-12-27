// Minimal stand-in for the SDK header, for type-checking only. Not a real build.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
typedef struct Window Window; typedef struct Layer Layer; typedef struct ScrollLayer ScrollLayer;
typedef struct TextLayer TextLayer; typedef struct DictationSession DictationSession;
typedef struct AppTimer AppTimer; typedef struct DictionaryIterator DictionaryIterator;
typedef struct { int16_t x, y; } GPoint; typedef struct { int16_t w, h; } GSize;
typedef struct { GPoint origin; GSize size; } GRect;
#define GRect(x,y,w,h) ((GRect){{(x),(y)},{(w),(h)}})
#define GSize(w,h) ((GSize){(w),(h)})
#define GPointZero ((GPoint){0,0})
#define PBL_MICROPHONE 1
#ifdef PBL_ROUND
#define PBL_IF_ROUND_ELSE(a,b) (a)
#else
#define PBL_IF_ROUND_ELSE(a,b) (b)
#endif
typedef enum { GTextAlignmentLeft, GTextAlignmentCenter } GTextAlignment;
typedef const void *GFont; typedef void *ClickRecognizerRef;
typedef enum { BUTTON_ID_SELECT = 2 } ButtonId;
typedef void (*ClickHandler)(ClickRecognizerRef, void *); typedef void (*ClickConfigProvider)(void *);
typedef struct { ClickConfigProvider click_config_provider; } ScrollLayerCallbacks;
typedef struct { void (*load)(Window *); void (*unload)(Window *); } WindowHandlers;
typedef enum { DictationSessionStatusSuccess, DictationSessionStatusFailureTranscriptionRejected } DictationSessionStatus;
typedef void (*DictationSessionStatusCallback)(DictationSession *, DictationSessionStatus, char *, void *);
typedef enum { APP_MSG_OK } AppMessageResult;
typedef union { int32_t int32; char cstring[1]; } TupleValue; typedef struct { TupleValue *value; } Tuple;
enum { MESSAGE_KEY_REQUEST_ID, MESSAGE_KEY_PROMPT, MESSAGE_KEY_RESET, MESSAGE_KEY_CHUNK,
       MESSAGE_KEY_CHUNK_INDEX, MESSAGE_KEY_CHUNK_COUNT, MESSAGE_KEY_ERROR };
#define APP_LOG(level, ...) printf(__VA_ARGS__)
#define FONT_KEY_GOTHIC_24 "24"
#define FONT_KEY_GOTHIC_28 "28"
GRect layer_get_bounds(const Layer *); void layer_set_frame(Layer *, GRect); void layer_add_child(Layer *, Layer *);
Window *window_create(void); void window_destroy(Window *); Layer *window_get_root_layer(const Window *);
void window_set_window_handlers(Window *, WindowHandlers); void window_stack_push(Window *, bool);
void window_single_click_subscribe(ButtonId, ClickHandler);
void window_long_click_subscribe(ButtonId, uint16_t, ClickHandler, ClickHandler);
TextLayer *text_layer_create(GRect); void text_layer_destroy(TextLayer *); Layer *text_layer_get_layer(TextLayer *);
void text_layer_set_text(TextLayer *, const char *); void text_layer_set_font(TextLayer *, GFont);
void text_layer_set_text_alignment(TextLayer *, GTextAlignment);
GSize text_layer_get_content_size(TextLayer *); void text_layer_enable_screen_text_flow_and_paging(TextLayer *, uint8_t);
GFont fonts_get_system_font(const char *);
ScrollLayer *scroll_layer_create(GRect); void scroll_layer_destroy(ScrollLayer *); Layer *scroll_layer_get_layer(const ScrollLayer *);
void scroll_layer_add_child(ScrollLayer *, Layer *); void scroll_layer_set_click_config_onto_window(ScrollLayer *, Window *);
void scroll_layer_set_callbacks(ScrollLayer *, ScrollLayerCallbacks); void scroll_layer_set_content_size(ScrollLayer *, GSize);
void scroll_layer_set_content_offset(ScrollLayer *, GPoint, bool); void scroll_layer_set_paging(ScrollLayer *, bool);
AppTimer *app_timer_register(uint32_t, void (*)(void *), void *); void app_timer_cancel(AppTimer *);
void vibes_short_pulse(void); void vibes_double_pulse(void); void light_enable_interaction(void);
AppMessageResult app_message_outbox_begin(DictionaryIterator **); AppMessageResult app_message_outbox_send(void);
void app_message_register_inbox_received(void (*)(DictionaryIterator *, void *));
void app_message_register_outbox_sent(void (*)(DictionaryIterator *, void *));
void app_message_register_outbox_failed(void (*)(DictionaryIterator *, AppMessageResult, void *));
AppMessageResult app_message_open(uint32_t, uint32_t);
int dict_write_uint8(DictionaryIterator *, uint32_t, uint8_t); int dict_write_int32(DictionaryIterator *, uint32_t, int32_t);
int dict_write_cstring(DictionaryIterator *, uint32_t, const char *); Tuple *dict_find(const DictionaryIterator *, uint32_t);
DictationSession *dictation_session_create(uint32_t, DictationSessionStatusCallback, void *);
void dictation_session_destroy(DictationSession *); DictationSessionStatus dictation_session_start(DictationSession *);
void app_event_loop(void);
