#pragma once
#include <stdbool.h>

enum { HF_GRID_COLUMNS=24, HF_GRID_ROWS=8, HF_GRID_WIDTH=864, HF_GRID_HEIGHT=240 };
typedef struct { int x1,y1,x2,y2; } hf_grid_line_t;
/* Interior shared boundaries only; outer frame is drawn once. */
bool hf_grid_boundary(unsigned index,hf_grid_line_t *line);
bool hf_grid_hour(unsigned hour,hf_grid_line_t *area);
/* Local plot pixels. Preserve both outputs on invalid/null arguments. */
bool hf_grid_pick(int x,int y,unsigned *band,unsigned *hour);
typedef enum { HF_GRID_BAND_PREV, HF_GRID_BAND_NEXT, HF_GRID_HOUR_PREV, HF_GRID_HOUR_NEXT } hf_grid_step_t;
/* Wrap within eight bands/24 hours; preserve outputs on invalid arguments. */
bool hf_grid_step(unsigned band,unsigned hour,hf_grid_step_t step,unsigned *next_band,unsigned *next_hour);
