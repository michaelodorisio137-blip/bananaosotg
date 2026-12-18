#ifndef N64_PAUSE_MENU_STATE_H
#define N64_PAUSE_MENU_STATE_H

enum qmenu_key { QM_MENU, QM_UP, QM_DOWN, QM_ACCEPT, QM_BACK, QM_LEFT, QM_RIGHT };
enum qmenu_action { QM_NONE, QM_OPEN, QM_REDRAW, QM_RESUME, QM_QUIT, QM_OPTIONS, QM_CHEATS };
struct qmenu { unsigned open, selected, confirm_armed; };

/* A and B activate on release. A held when opening is not a confirm. */
static enum qmenu_action qmenu_event(struct qmenu *s, enum qmenu_key key, unsigned down)
{
    if (key == QM_MENU && down && !s->open) return QM_OPEN;
    if (!s->open) return QM_NONE;
    if (key == QM_MENU) return down ? QM_RESUME : QM_NONE;
    if (key == QM_UP || key == QM_DOWN) {
        const unsigned slot = key == QM_DOWN ? (s->selected<3?s->selected+1:3) :
                                               (s->selected?s->selected-1:0);
        if (!down || s->selected == slot) return QM_NONE;
        s->selected = slot;
        return QM_REDRAW;
    }
    if(key==QM_LEFT || key==QM_RIGHT) return QM_NONE;
    const unsigned button = key == QM_ACCEPT ? 1u : 2u;
    if (down) { s->confirm_armed |= button; return QM_NONE; }
    if (!(s->confirm_armed & button)) return QM_NONE;
    s->confirm_armed = 0;
    return key!=QM_ACCEPT || !s->selected ? QM_RESUME :
        s->selected==1 ? QM_QUIT : s->selected==2 ? QM_OPTIONS : QM_CHEATS;
}

#endif
