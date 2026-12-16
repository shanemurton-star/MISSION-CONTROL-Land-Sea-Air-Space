#include "hf_grid_layout.h"

bool hf_grid_boundary(unsigned index,hf_grid_line_t *line)
{
    if(!line || index>=HF_GRID_COLUMNS+HF_GRID_ROWS-2) return false;
    if(index<HF_GRID_COLUMNS-1) {
        int x=(int)(index+1)*(HF_GRID_WIDTH/HF_GRID_COLUMNS);
        *line=(hf_grid_line_t){x,0,x,HF_GRID_HEIGHT-1};
    } else {
        int y=(int)(index-(HF_GRID_COLUMNS-1)+1)*(HF_GRID_HEIGHT/HF_GRID_ROWS);
        *line=(hf_grid_line_t){0,y,HF_GRID_WIDTH-1,y};
    }
    return true;
}

bool hf_grid_hour(unsigned hour,hf_grid_line_t *area)
{
    if(!area || hour>=HF_GRID_COLUMNS) return false;
    int x=(int)hour*(HF_GRID_WIDTH/HF_GRID_COLUMNS);
    *area=(hf_grid_line_t){x,0,x+HF_GRID_WIDTH/HF_GRID_COLUMNS-1,HF_GRID_HEIGHT-1};
    return true;
}

bool hf_grid_pick(int x,int y,unsigned *band,unsigned *hour)
{
    if(!band || !hour || band==hour || x<0 || y<0 || x>=HF_GRID_WIDTH || y>=HF_GRID_HEIGHT) return false;
    *band=(unsigned)y/(HF_GRID_HEIGHT/HF_GRID_ROWS);
    *hour=(unsigned)x/(HF_GRID_WIDTH/HF_GRID_COLUMNS);
    return true;
}

bool hf_grid_step(unsigned band,unsigned hour,hf_grid_step_t step,unsigned *next_band,unsigned *next_hour)
{
    if(!next_band || !next_hour || next_band==next_hour || band>=HF_GRID_ROWS ||
       hour>=HF_GRID_COLUMNS || step<HF_GRID_BAND_PREV || step>HF_GRID_HOUR_NEXT) return false;
    switch(step) {
    case HF_GRID_BAND_PREV: band=(band+HF_GRID_ROWS-1)%HF_GRID_ROWS; break;
    case HF_GRID_BAND_NEXT: band=(band+1)%HF_GRID_ROWS; break;
    case HF_GRID_HOUR_PREV: hour=(hour+HF_GRID_COLUMNS-1)%HF_GRID_COLUMNS; break;
    case HF_GRID_HOUR_NEXT: hour=(hour+1)%HF_GRID_COLUMNS; break;
    }
    *next_band=band; *next_hour=hour; return true;
}
