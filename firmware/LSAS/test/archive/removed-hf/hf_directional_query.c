#include "hf_directional_query.h"
bool hf_directional_net_gain(const hf_directional_antenna_t *antenna,FILE *file,
    double frequency,double bearing,double elevation,uint16_t loss,double *out)
{
    double gross;
    if(!out || loss>200 || !hf_directional_antenna_gain(antenna,file,frequency,bearing,elevation,&gross)) return false;
    *out=gross-loss/10.0;return true;
}
bool hf_directional_pair_gain(void *context,bool rx,double frequency,double bearing,double elevation,double *out)
{
    const hf_directional_pair_t *pair=context;
    if(!pair) return false;
    return hf_directional_net_gain(rx?pair->rx:pair->tx,rx?pair->rx_file:pair->tx_file,
        frequency,bearing,elevation,rx?pair->rx_loss_tenths:pair->tx_loss_tenths,out);
}
