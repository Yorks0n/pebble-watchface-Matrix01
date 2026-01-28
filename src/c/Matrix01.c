#include <pebble.h>
#include <stdlib.h>

typedef struct {
  bool active;
  uint32_t phase;
  uint8_t tail;
  uint16_t offset_ms;
  uint16_t duration_ms;
  uint32_t seed;
} ColAnim;

static Window *s_window;
static Layer *s_canvas_layer;
static AppTimer *s_anim_timer;
static uint64_t s_last_frame_ms;
static bool s_rain_active;
static uint64_t s_rain_end_ms;

static int s_cell_w;
static int s_cell_h;
static int s_cols;
static int s_rows;

static uint8_t *s_time_mask; // 1 = part of time glyph
static uint8_t *s_time_owner; // 0..3 digit index, 0xFF = none
static uint8_t *s_prev_mask;
static uint8_t *s_prev_owner;
static uint8_t *s_transition; // 0 none, 1 fade-out, 2 fade-in
static ColAnim *s_col_anim;
static int s_last_minute = -1;
static uint8_t s_digit_vals[4];
static int s_digit_origin_col[4];
static int s_digit_origin_row[4];
static uint8_t s_prev_digit_vals[4];
static int s_prev_digit_origin_col[4];
static int s_prev_digit_origin_row[4];
static uint8_t s_hour_seed;
static uint8_t s_prev_hour_seed;
static bool s_transition_active;
static uint64_t s_transition_start_ms;

static const uint16_t ANIM_FRAME_MS = 50; // 20 FPS
static const uint16_t ANIM_DURATION_MS = 3000;
static const uint16_t TRANSITION_MS = 500;
static const uint16_t RAIN_RUN_MS = 2000;
static const uint16_t FIRST_RUN_MS = 3000;
static const uint32_t PERSIST_KEY_FIRST_RUN = 1;

static void prv_start_rain(uint16_t duration_ms);

static const uint8_t DIGITS[10][7] = {
  {0x1F,0x11,0x11,0x11,0x11,0x11,0x1F}, // 0
  {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // 1
  {0x1F,0x01,0x01,0x1F,0x10,0x10,0x1F}, // 2
  {0x1F,0x01,0x01,0x0F,0x01,0x01,0x1F}, // 3
  {0x11,0x11,0x11,0x1F,0x01,0x01,0x01}, // 4
  {0x1F,0x10,0x10,0x1F,0x01,0x01,0x1F}, // 5
  {0x1F,0x10,0x10,0x1F,0x11,0x11,0x1F}, // 6
  {0x1F,0x01,0x01,0x01,0x01,0x01,0x01}, // 7
  {0x1F,0x11,0x11,0x1F,0x11,0x11,0x1F}, // 8
  {0x1F,0x11,0x11,0x1F,0x01,0x01,0x1F}, // 9
};

static const uint8_t GLYPHS_5X6[52][6] = {
  {0x0E,0x11,0x11,0x1F,0x11,0x11}, // A
  {0x1E,0x11,0x1E,0x11,0x11,0x1E}, // B
  {0x0E,0x11,0x10,0x10,0x11,0x0E}, // C
  {0x1E,0x11,0x11,0x11,0x11,0x1E}, // D
  {0x1F,0x10,0x1E,0x10,0x10,0x1F}, // E
  {0x1F,0x10,0x1E,0x10,0x10,0x10}, // F
  {0x0E,0x11,0x10,0x13,0x11,0x0E}, // G
  {0x11,0x11,0x1F,0x11,0x11,0x11}, // H
  {0x0E,0x04,0x04,0x04,0x04,0x0E}, // I
  {0x01,0x01,0x01,0x01,0x11,0x0E}, // J
  {0x11,0x12,0x1C,0x12,0x11,0x11}, // K
  {0x10,0x10,0x10,0x10,0x10,0x1F}, // L
  {0x11,0x1B,0x15,0x11,0x11,0x11}, // M
  {0x11,0x19,0x15,0x13,0x11,0x11}, // N
  {0x0E,0x11,0x11,0x11,0x11,0x0E}, // O
  {0x1E,0x11,0x11,0x1E,0x10,0x10}, // P
  {0x0E,0x11,0x11,0x11,0x15,0x0E}, // Q
  {0x1E,0x11,0x11,0x1E,0x12,0x11}, // R
  {0x0F,0x10,0x0E,0x01,0x11,0x0E}, // S
  {0x1F,0x04,0x04,0x04,0x04,0x04}, // T
  {0x11,0x11,0x11,0x11,0x11,0x0E}, // U
  {0x11,0x11,0x11,0x11,0x0A,0x04}, // V
  {0x11,0x11,0x11,0x15,0x1B,0x11}, // W
  {0x11,0x0A,0x04,0x04,0x0A,0x11}, // X
  {0x11,0x11,0x0A,0x04,0x04,0x04}, // Y
  {0x1F,0x02,0x04,0x08,0x10,0x1F}, // Z
  {0x0E,0x11,0x11,0x1F,0x11,0x11}, // a
  {0x1E,0x11,0x1E,0x11,0x11,0x1E}, // b
  {0x0E,0x11,0x10,0x10,0x11,0x0E}, // c
  {0x1E,0x11,0x11,0x11,0x11,0x1E}, // d
  {0x1F,0x10,0x1E,0x10,0x10,0x1F}, // e
  {0x1F,0x10,0x1E,0x10,0x10,0x10}, // f
  {0x0E,0x11,0x10,0x13,0x11,0x0E}, // g
  {0x11,0x11,0x1F,0x11,0x11,0x11}, // h
  {0x0E,0x04,0x04,0x04,0x04,0x0E}, // i
  {0x01,0x01,0x01,0x01,0x11,0x0E}, // j
  {0x11,0x12,0x1C,0x12,0x11,0x11}, // k
  {0x10,0x10,0x10,0x10,0x10,0x1F}, // l
  {0x11,0x1B,0x15,0x11,0x11,0x11}, // m
  {0x11,0x19,0x15,0x13,0x11,0x11}, // n
  {0x0E,0x11,0x11,0x11,0x11,0x0E}, // o
  {0x1E,0x11,0x11,0x1E,0x10,0x10}, // p
  {0x0E,0x11,0x11,0x11,0x15,0x0E}, // q
  {0x1E,0x11,0x11,0x1E,0x12,0x11}, // r
  {0x0F,0x10,0x0E,0x01,0x11,0x0E}, // s
  {0x1F,0x04,0x04,0x04,0x04,0x04}, // t
  {0x11,0x11,0x11,0x11,0x11,0x0E}, // u
  {0x11,0x11,0x11,0x11,0x0A,0x04}, // v
  {0x11,0x11,0x11,0x15,0x1B,0x11}, // w
  {0x11,0x0A,0x04,0x04,0x0A,0x11}, // x
  {0x11,0x11,0x0A,0x04,0x04,0x04}, // y
  {0x1F,0x02,0x04,0x08,0x10,0x1F}, // z
};

static void prv_anim_timer_callback(void *context);

static inline int mask_idx(int x, int y) {
  return y * s_cols + x;
}

static void prv_choose_cell_size(GRect bounds) {
  if(bounds.size.w >= 200 && bounds.size.h >= 228) {
    s_cell_w = 8;
    s_cell_h = 12;
  } else if(bounds.size.w >= 180 && bounds.size.h >= 180) {
    s_cell_w = 9;
    s_cell_h = 9;
  } else if(bounds.size.w >= 144 && bounds.size.h >= 168) {
    s_cell_w = 6;
    s_cell_h = 7;
  } else {
    s_cell_w = 10;
    s_cell_h = 10;
  }
}

static void prv_clear_mask(void) {
  if(!s_time_mask) {
    return;
  }
  memset(s_time_mask, 0, s_cols * s_rows);
  if(s_time_owner) {
    memset(s_time_owner, 0xFF, s_cols * s_rows);
  }
}

static void prv_set_mask_cell(int x, int y, uint8_t owner) {
  if(x < 0 || y < 0 || x >= s_cols || y >= s_rows) {
    return;
  }
  s_time_mask[mask_idx(x, y)] = 1;
  if(s_time_owner) {
    s_time_owner[mask_idx(x, y)] = owner;
  }
}

static void prv_draw_digit(int digit, int col_start, int row_start, uint8_t owner) {
  if(digit < 0 || digit > 9) {
    return;
  }
  for(int r = 0; r < 7; r++) {
    uint8_t row = DIGITS[digit][r];
    for(int c = 0; c < 5; c++) {
      if(row & (1 << (4 - c))) {
        prv_set_mask_cell(col_start + c, row_start + r, owner);
      }
    }
  }
}

static void prv_build_time_mask(struct tm *t) {
  prv_clear_mask();

  char buf[5];
  if(clock_is_24h_style()) {
    strftime(buf, sizeof(buf), "%H%M", t);
  } else {
    strftime(buf, sizeof(buf), "%I%M", t);
  }
  s_hour_seed = (uint8_t)t->tm_hour;
  s_digit_vals[0] = (uint8_t)(buf[0] - '0');
  s_digit_vals[1] = (uint8_t)(buf[1] - '0');
  s_digit_vals[2] = (uint8_t)(buf[2] - '0');
  s_digit_vals[3] = (uint8_t)(buf[3] - '0');

  const int line_cols = 5 + 1 + 5;
  const int line_rows = 7;
  const int gap_rows = 2;
  const int total_rows = line_rows * 2 + gap_rows;
  int start_col = (s_cols - line_cols) / 2;
  int start_row = (s_rows - total_rows) / 2;
  if(start_col < 0) {
    start_col = 0;
  }
  if(start_row < 0) {
    start_row = 0;
  }

  int col = start_col;
  s_digit_origin_col[0] = col;
  s_digit_origin_row[0] = start_row;
  prv_draw_digit(s_digit_vals[0], col, start_row, 0);
  col += 6;
  s_digit_origin_col[1] = col;
  s_digit_origin_row[1] = start_row;
  prv_draw_digit(s_digit_vals[1], col, start_row, 1);

  col = start_col;
  int row2 = start_row + line_rows + gap_rows;
  s_digit_origin_col[2] = col;
  s_digit_origin_row[2] = row2;
  prv_draw_digit(s_digit_vals[2], col, row2, 2);
  col += 6;
  s_digit_origin_col[3] = col;
  s_digit_origin_row[3] = row2;
  prv_draw_digit(s_digit_vals[3], col, row2, 3);
}

static void prv_start_animation_for_mask(void) {
  if(!s_col_anim) {
    return;
  }
  for(int x = 0; x < s_cols; x++) {
    s_col_anim[x].active = true;
    s_col_anim[x].tail = (rand() % 5) + 8; // 8..12
    s_col_anim[x].offset_ms = (uint16_t)(rand() % 500);
    s_col_anim[x].duration_ms = (uint16_t)(2200 + (rand() % 1800)); // 2.2s..4.0s
    s_col_anim[x].phase = (uint32_t)(s_col_anim[x].offset_ms % s_col_anim[x].duration_ms);
    s_col_anim[x].seed = (uint32_t)rand();
  }
}

static bool prv_any_active_anim(void) {
  for(int x = 0; x < s_cols; x++) {
    if(s_col_anim[x].active) {
      return true;
    }
  }
  return false;
}

static void prv_update_time(bool force_animate) {
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  if(!t) {
    return;
  }

  bool minute_changed = (s_last_minute != t->tm_min);
  s_last_minute = t->tm_min;

  prv_build_time_mask(t);

  if(minute_changed && force_animate) {
    prv_start_animation_for_mask();
    if(!s_anim_timer && prv_any_active_anim()) {
      s_anim_timer = app_timer_register(ANIM_FRAME_MS, prv_anim_timer_callback, NULL);
    }
  }
  layer_mark_dirty(s_canvas_layer);
}

static void prv_anim_timer_callback(void *context) {
  s_anim_timer = NULL;
  time_t now;
  uint16_t ms;
  time_ms(&now, &ms);
  uint64_t now_ms = ((uint64_t)now * 1000u) + ms;
  uint32_t delta_ms = 0;
  if(now_ms > s_last_frame_ms) {
    uint64_t diff = now_ms - s_last_frame_ms;
    if(diff > 1000) {
      diff = ANIM_FRAME_MS;
    }
    delta_ms = (uint32_t)diff;
  }
  s_last_frame_ms = now_ms;

  if(s_rain_active && now_ms >= s_rain_end_ms) {
    s_rain_active = false;
  }
  if(s_rain_active) {
    for(int x = 0; x < s_cols; x++) {
      if(!s_col_anim[x].active) {
        continue;
      }
      uint32_t duration = s_col_anim[x].duration_ms;
      if(duration == 0) {
        duration = 1;
      }
      s_col_anim[x].phase = (s_col_anim[x].phase + delta_ms) % duration;
    }
  }
  if(s_transition_active) {
    if(now_ms - s_transition_start_ms >= TRANSITION_MS) {
      s_transition_active = false;
      if(s_transition) {
        memset(s_transition, 0, s_cols * s_rows);
      }
    }
  }
  layer_mark_dirty(s_canvas_layer);
  if(s_rain_active || s_transition_active) {
    s_anim_timer = app_timer_register(ANIM_FRAME_MS, prv_anim_timer_callback, NULL);
  }
}

static void prv_start_rain(uint16_t duration_ms) {
  time_t now;
  uint16_t ms;
  time_ms(&now, &ms);
  uint64_t now_ms = ((uint64_t)now * 1000u) + ms;
  s_last_frame_ms = now_ms;
  s_rain_active = true;
  s_rain_end_ms = now_ms + duration_ms;
  if(!s_anim_timer) {
    s_anim_timer = app_timer_register(ANIM_FRAME_MS, prv_anim_timer_callback, NULL);
  }
}

static void prv_tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  bool minute_changed = (s_last_minute != tick_time->tm_min);
  if(minute_changed) {
    if(s_prev_mask && s_time_mask) {
      memcpy(s_prev_mask, s_time_mask, s_cols * s_rows);
    }
    if(s_prev_owner && s_time_owner) {
      memcpy(s_prev_owner, s_time_owner, s_cols * s_rows);
    }
    memcpy(s_prev_digit_vals, s_digit_vals, sizeof(s_digit_vals));
    memcpy(s_prev_digit_origin_col, s_digit_origin_col, sizeof(s_digit_origin_col));
    memcpy(s_prev_digit_origin_row, s_digit_origin_row, sizeof(s_digit_origin_row));
    s_prev_hour_seed = s_hour_seed;

    prv_build_time_mask(tick_time);

    if(s_transition) {
      for(int y = 0; y < s_rows; y++) {
        for(int x = 0; x < s_cols; x++) {
          int idx = mask_idx(x, y);
          uint8_t prev = s_prev_mask ? s_prev_mask[idx] : 0;
          uint8_t cur = s_time_mask ? s_time_mask[idx] : 0;
          if(prev && !cur) {
            s_transition[idx] = 1;
          } else if(!prev && cur) {
            s_transition[idx] = 2;
          } else {
            s_transition[idx] = 0;
          }
        }
      }
      time_t now;
      uint16_t ms;
      time_ms(&now, &ms);
      s_transition_start_ms = ((uint64_t)now * 1000u) + ms;
      s_transition_active = true;
    }

    prv_start_rain(RAIN_RUN_MS);

    layer_mark_dirty(s_canvas_layer);
  }
}

static void prv_draw_glyph(GContext *ctx, int x, int y, GColor color, uint8_t glyph) {
  const int glyph_w = 5;
  const int glyph_h = 6;
  int ox = x * s_cell_w + (s_cell_w - glyph_w) / 2;
  int oy = y * s_cell_h + (s_cell_h - glyph_h) / 2;
  if(ox < 0) {
    ox = x * s_cell_w;
  }
  if(oy < 0) {
    oy = y * s_cell_h;
  }
  graphics_context_set_fill_color(ctx, color);
  const uint8_t *rows = GLYPHS_5X6[glyph % 52];
  for(int r = 0; r < glyph_h; r++) {
    uint8_t row = rows[r];
    for(int c = 0; c < glyph_w; c++) {
      if(row & (1 << (4 - c))) {
        graphics_fill_rect(ctx, GRect(ox + c, oy + r, 1, 1), 0, GCornerNone);
      }
    }
  }
}

static void prv_canvas_update(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);

  if(!s_time_mask || !s_col_anim) {
    return;
  }

  // draw locked time (inactive columns)
  for(int y = 0; y < s_rows; y++) {
    for(int x = 0; x < s_cols; x++) {
      if(!s_time_mask[mask_idx(x, y)] || s_col_anim[x].active) {
        continue;
      }
      uint8_t owner = s_time_owner ? s_time_owner[mask_idx(x, y)] : 0xFF;
      if(owner == 0xFF) {
        continue;
      }
      int local_x = x - s_digit_origin_col[owner];
      int local_y = y - s_digit_origin_row[owner];
      uint8_t glyph = (uint8_t)((s_hour_seed * 97u + owner * 131u +
                                 (uint32_t)(local_x * 17) + (uint32_t)(local_y * 23)) % 52);
      prv_draw_glyph(ctx, x, y, GColorWhite, glyph);
    }
  }

  time_t now;
  uint16_t ms;
  time_ms(&now, &ms);
  uint64_t now_ms = ((uint64_t)now * 1000u) + ms;

  // draw animated columns (tail + head), freeze when rain inactive
  for(int x = 0; x < s_cols; x++) {
    if(!s_col_anim[x].active) {
      continue;
    }
    int tail = s_col_anim[x].tail;
    uint32_t duration = s_col_anim[x].duration_ms ? s_col_anim[x].duration_ms : 1;
    uint32_t phase = s_col_anim[x].phase % duration;
    int head_y = (int)((phase * (uint64_t)(s_rows + tail)) / duration);
    for(int y = 0; y < s_rows; y++) {
      uint8_t glyph = (uint8_t)((s_col_anim[x].seed + (uint32_t)(y * 37) + (phase / 120)) % 52);
      if(y == head_y) {
        if(y >= 0 && y < s_rows) {
          prv_draw_glyph(ctx, x, y, GColorInchworm, glyph);
        }
      } else if(y < head_y && y >= head_y - tail) {
#ifdef PBL_COLOR
        int dist = head_y - y;
        GColor c = GColorDarkGreen;
        if(dist == 1 || dist == 2) {
          c = GColorGreen;
        } else if(dist == 3 || dist == 4 || dist == 5) {
          c = GColorIslamicGreen;
        }
        prv_draw_glyph(ctx, x, y, c, glyph);
#else
        if(((x + y) & 1) == 0) {
          prv_draw_glyph(ctx, x, y, GColorWhite, glyph);
        }
#endif
      }
    }
  }

  // lock time mask on top
  for(int y = 0; y < s_rows; y++) {
    for(int x = 0; x < s_cols; x++) {
      if(s_time_mask[mask_idx(x, y)]) {
        uint8_t owner = s_time_owner ? s_time_owner[mask_idx(x, y)] : 0xFF;
        if(owner == 0xFF) {
          continue;
        }
        int local_x = x - s_digit_origin_col[owner];
        int local_y = y - s_digit_origin_row[owner];
        uint8_t glyph = (uint8_t)((s_hour_seed * 97u + owner * 131u +
                                   (uint32_t)(local_x * 17) + (uint32_t)(local_y * 23)) % 52);
        prv_draw_glyph(ctx, x, y, GColorWhite, glyph);
      }
    }
  }

  if(s_transition_active && s_transition) {
    uint64_t t_elapsed = (now_ms > s_transition_start_ms) ? (now_ms - s_transition_start_ms) : 0;
    if(t_elapsed > TRANSITION_MS) {
      t_elapsed = TRANSITION_MS;
    }
    for(int y = 0; y < s_rows; y++) {
      for(int x = 0; x < s_cols; x++) {
        int idx = mask_idx(x, y);
        uint8_t tr = s_transition[idx];
        if(tr == 0) {
          continue;
        }
        GColor c = GColorBlack;
        if(tr == 1) {
          if(t_elapsed < 150) {
            c = GColorWhite;
          } else if(t_elapsed < 300) {
            c = GColorBlack;
          } else if(t_elapsed < 450) {
            c = GColorWhite;
          } else {
            uint64_t fade = t_elapsed - 450;
            uint32_t step = (uint32_t)((fade * 4) / (TRANSITION_MS - 450));
            if(step == 0) {
              c = GColorInchworm;
            } else if(step == 1) {
              c = GColorIslamicGreen;
            } else if(step == 2) {
              c = GColorDarkGreen;
            } else {
              c = GColorBlack;
            }
          }
          uint8_t owner = s_prev_owner ? s_prev_owner[idx] : 0xFF;
          if(owner == 0xFF) {
            continue;
          }
          int local_x = x - s_prev_digit_origin_col[owner];
          int local_y = y - s_prev_digit_origin_row[owner];
          uint8_t glyph = (uint8_t)((s_prev_hour_seed * 97u + owner * 131u +
                                     (uint32_t)(local_x * 17) + (uint32_t)(local_y * 23)) % 52);
          prv_draw_glyph(ctx, x, y, c, glyph);
        } else if(tr == 2) {
          uint32_t step = (uint32_t)((t_elapsed * 3) / TRANSITION_MS);
          if(step == 0) {
            c = GColorDarkGreen;
          } else if(step == 1) {
            c = GColorIslamicGreen;
          } else if(step == 2) {
            c = GColorInchworm;
          } else {
            c = GColorWhite;
          }
          uint8_t owner = s_time_owner ? s_time_owner[idx] : 0xFF;
          if(owner == 0xFF) {
            continue;
          }
          int local_x = x - s_digit_origin_col[owner];
          int local_y = y - s_digit_origin_row[owner];
          uint8_t glyph = (uint8_t)((s_hour_seed * 97u + owner * 131u +
                                     (uint32_t)(local_x * 17) + (uint32_t)(local_y * 23)) % 52);
          prv_draw_glyph(ctx, x, y, c, glyph);
        }
      }
    }
  }
}

static void prv_focus_handler(bool in_focus) {
  if(in_focus) {
    prv_start_rain(RAIN_RUN_MS);
  }
}

static void prv_accel_tap_handler(AccelAxisType axis, int32_t direction) {
  (void)axis;
  (void)direction;
  prv_start_rain(RAIN_RUN_MS);
}

static void prv_window_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(window_layer);

  prv_choose_cell_size(bounds);
  s_cols = bounds.size.w / s_cell_w;
  s_rows = bounds.size.h / s_cell_h;

  s_time_mask = malloc(s_cols * s_rows);
  s_time_owner = malloc(s_cols * s_rows);
  s_prev_mask = malloc(s_cols * s_rows);
  s_prev_owner = malloc(s_cols * s_rows);
  s_transition = malloc(s_cols * s_rows);
  s_col_anim = malloc(sizeof(ColAnim) * s_cols);
  if(s_time_mask) {
    memset(s_time_mask, 0, s_cols * s_rows);
  }
  if(s_time_owner) {
    memset(s_time_owner, 0xFF, s_cols * s_rows);
  }
  if(s_prev_mask) {
    memset(s_prev_mask, 0, s_cols * s_rows);
  }
  if(s_prev_owner) {
    memset(s_prev_owner, 0xFF, s_cols * s_rows);
  }
  if(s_transition) {
    memset(s_transition, 0, s_cols * s_rows);
  }
  if(s_col_anim) {
    memset(s_col_anim, 0, sizeof(ColAnim) * s_cols);
  }

  s_canvas_layer = layer_create(bounds);
  layer_set_update_proc(s_canvas_layer, prv_canvas_update);
  layer_add_child(window_layer, s_canvas_layer);

  s_last_minute = -1;
  prv_update_time(false);
  if(s_prev_mask && s_time_mask) {
    memcpy(s_prev_mask, s_time_mask, s_cols * s_rows);
  }
  if(s_prev_owner && s_time_owner) {
    memcpy(s_prev_owner, s_time_owner, s_cols * s_rows);
  }
  memcpy(s_prev_digit_vals, s_digit_vals, sizeof(s_digit_vals));
  memcpy(s_prev_digit_origin_col, s_digit_origin_col, sizeof(s_digit_origin_col));
  memcpy(s_prev_digit_origin_row, s_digit_origin_row, sizeof(s_digit_origin_row));
  s_prev_hour_seed = s_hour_seed;
  s_transition_active = false;
  prv_start_animation_for_mask();
  s_rain_active = false;

  if(!persist_exists(PERSIST_KEY_FIRST_RUN) || !persist_read_bool(PERSIST_KEY_FIRST_RUN)) {
    persist_write_bool(PERSIST_KEY_FIRST_RUN, true);
    prv_start_rain(FIRST_RUN_MS);
  }
}

static void prv_window_unload(Window *window) {
  if(s_anim_timer) {
    app_timer_cancel(s_anim_timer);
    s_anim_timer = NULL;
  }
  layer_destroy(s_canvas_layer);
  s_canvas_layer = NULL;

  free(s_time_mask);
  s_time_mask = NULL;
  free(s_time_owner);
  s_time_owner = NULL;
  free(s_prev_mask);
  s_prev_mask = NULL;
  free(s_prev_owner);
  s_prev_owner = NULL;
  free(s_transition);
  s_transition = NULL;
  free(s_col_anim);
  s_col_anim = NULL;
}

static void prv_init(void) {
  srand((unsigned int)time(NULL));
  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = prv_window_load,
    .unload = prv_window_unload,
  });

  tick_timer_service_subscribe(MINUTE_UNIT, prv_tick_handler);
  app_focus_service_subscribe(prv_focus_handler);
  accel_tap_service_subscribe(prv_accel_tap_handler);

  window_stack_push(s_window, true);
}

static void prv_deinit(void) {
  accel_tap_service_unsubscribe();
  app_focus_service_unsubscribe();
  tick_timer_service_unsubscribe();
  window_destroy(s_window);
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
