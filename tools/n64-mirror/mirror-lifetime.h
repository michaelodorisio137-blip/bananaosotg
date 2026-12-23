/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "ui-lifecycle.h"
/* Normal short-start behavior unchanged. N64's leased process may contain
 * a slow IPL startup, two sequential producers, or core context recreation.
 * A real transport or GPU import error remains fatal, not this timer. */
static inline bool rf_first_expired(bool resilient,int state,double elapsed_ms){
    return !resilient && state==0 && elapsed_ms>1000.;
}
static inline bool rf_source_expired(bool resilient,uint64_t ms,uint64_t last){
    return !resilient && last && ms>last && ms-last>1000;
}
static inline void rf_ready_hud_idle(struct rf_ui *ui,bool resilient,bool drawn,uint64_t ms){
    if(resilient&&!drawn){ui->activity_ms=ms;ui->view=RF_CONTROLS;}
    rf_ui_idle(ui,ms,true);
}
