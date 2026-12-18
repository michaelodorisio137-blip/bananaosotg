#include <assert.h>
#include "pause-menu-state.h"
int main(void)
{
    struct qmenu menu={0};
    assert(qmenu_event(&menu,QM_ACCEPT,1)==QM_NONE);
    assert(qmenu_event(&menu,QM_MENU,0)==QM_NONE);
    assert(qmenu_event(&menu,QM_MENU,1)==QM_OPEN);
    /* failed DRM or pause must leave it closed */
    assert(qmenu_event(&menu,QM_ACCEPT,0)==QM_NONE);
    menu.open=1;
    assert(qmenu_event(&menu,QM_ACCEPT,0)==QM_NONE);
    assert(qmenu_event(&menu,QM_ACCEPT,1)==QM_NONE);
    assert(qmenu_event(&menu,QM_ACCEPT,0)==QM_RESUME);
    assert(qmenu_event(&menu,QM_DOWN,1)==QM_REDRAW);

    assert(qmenu_event(&menu,QM_ACCEPT,0)==QM_NONE);
    assert(qmenu_event(&menu,QM_ACCEPT,1)==QM_NONE);
    assert(qmenu_event(&menu,QM_ACCEPT,0)==QM_QUIT);
    assert(qmenu_event(&menu,QM_DOWN,1)==QM_REDRAW);
    assert(qmenu_event(&menu,QM_ACCEPT,1)==QM_NONE);
    assert(qmenu_event(&menu,QM_ACCEPT,0)==QM_OPTIONS);
    assert(qmenu_event(&menu,QM_DOWN,1)==QM_REDRAW);
    assert(qmenu_event(&menu,QM_DOWN,1)==QM_NONE);
    assert(qmenu_event(&menu,QM_ACCEPT,1)==QM_NONE);
    assert(qmenu_event(&menu,QM_ACCEPT,0)==QM_CHEATS);
    assert(qmenu_event(&menu,QM_BACK,1)==QM_NONE);
    assert(qmenu_event(&menu,QM_BACK,0)==QM_RESUME);
    assert(qmenu_event(&menu,QM_MENU,1)==QM_RESUME);
}
