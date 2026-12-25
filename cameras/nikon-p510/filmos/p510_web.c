/* What the page needs besides the film OS's own browser port (ml-dev/filmos/web/web.c) */
#include <emscripten.h>
#include <stdlib.h>
#include <string.h>
#include "fos.h"

char *web_model_buf(void);

EMSCRIPTEN_KEEPALIVE void p510_init(void) {
    setenv("FOS_CARD", "/card/", 1);
    setenv("FOS_FONT", "/card/ML/DATA/" FOS_FONT_FILE, 1);
    setenv("FOS_FILMS", "/card/ML/DATA/" FOS_FILM_FILE, 1);
    strcpy(web_model_buf(), "Nikon Coolpix P510");
    fos_port_set(FS_SIZE, FOS_SIZE_L);
    fos_port_set(FS_EXP, 0);                    /* 36 */
}
EMSCRIPTEN_KEEPALIVE const char *p510_film_name(int film) { return film >= 0 && film < fos_nfilms ? fos_films[film].name : ""; }
