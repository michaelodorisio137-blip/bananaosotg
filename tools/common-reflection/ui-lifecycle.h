/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MIKEOS_REFLECTION_LIFECYCLE_H
#define MIKEOS_REFLECTION_LIFECYCLE_H
#include <stdbool.h>
#include <stdint.h>

enum rf_view { RF_CONTROLS, RF_WATER };
enum rf_event { RF_DOWN, RF_MOVE, RF_UP, RF_HD_BUTTON };
struct rf_ui {
    enum rf_view view;
    uint64_t activity_ms, tap_ms, drag_ms;
    int32_t tap_x, tap_y;
    bool tap_valid, swallow, held;
};
static inline bool rf_ui_idle(struct rf_ui *ui,uint64_t ms,bool available){
    if(!available){ui->view=RF_CONTROLS;ui->tap_valid=false;return false;}
    if(ui->view==RF_CONTROLS&&!ui->held&&ms>=ui->activity_ms&&ms-ui->activity_ms>=10000){
        ui->view=RF_WATER;ui->tap_valid=false;return true;
    }
    return false;
}
/* true consumes without forwarding to existing gameplay-menu event handler.
 * Single taps/drag ripple; reveal consumes the full gesture to avoid click-through. */
static inline bool rf_ui_event(struct rf_ui *ui,enum rf_event event,uint64_t ms,int x,int y,bool* ripple){
    *ripple=false;
    if(event==RF_HD_BUTTON){
        ui->activity_ms=ms;ui->view=RF_CONTROLS;ui->tap_valid=false;
        return false;
    }
    if(ui->swallow){
        if(event==RF_UP){ui->swallow=false;ui->held=false;}
        return true;
    }
    if(ui->view==RF_CONTROLS){
        ui->held=event!=RF_UP;ui->activity_ms=ms;return false;
    }
    if(event==RF_DOWN){
        int64_t dx=(int64_t)x-ui->tap_x,dy=(int64_t)y-ui->tap_y;
        if(ui->tap_valid&&ms>=ui->tap_ms&&ms-ui->tap_ms<=350&&dx>=-40&&dx<=40&&dy>=-40&&dy<=40){
            ui->view=RF_CONTROLS;ui->activity_ms=ms;ui->tap_valid=false;ui->swallow=true;
        }else{
            ui->tap_valid=true;ui->tap_ms=ms;ui->tap_x=x;ui->tap_y=y;
            ui->drag_ms=ms;*ripple=true;
        }
    }else if(event==RF_MOVE&&ms>=ui->drag_ms&&ms-ui->drag_ms>=75){ui->drag_ms=ms;*ripple=true;}
    return true;
}
#endif
