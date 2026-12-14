/* List connected DRM outputs and active CRTCs without changing modes. */
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <glob.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

int main(void) {
    glob_t g = {0};
    if (glob("/dev/dri/card[0-9]*", 0, NULL, &g)) {
        fputs("No DRM card found\n", stderr);
        return 1;
    }
    int found = 0;
    for (size_t i = 0; i < g.gl_pathc; ++i) {
        int fd = open(g.gl_pathv[i], O_RDONLY | O_CLOEXEC);
        if (fd < 0) continue;
        drmModeRes *r = drmModeGetResources(fd);
        if (r) {
            for (int j = 0; j < r->count_connectors; ++j) {
                drmModeConnector *c = drmModeGetConnector(fd, r->connectors[j]);
                if (!c) continue;
                if (c->connection == DRM_MODE_CONNECTED && c->encoder_id) {
                    drmModeEncoder *e = drmModeGetEncoder(fd, c->encoder_id);
                    if (e && e->crtc_id) {
                        drmModeCrtc *crt = drmModeGetCrtc(fd, e->crtc_id);
                        if (crt && crt->mode_valid) {
                            printf("%s %s-%u CRTC=%u %ux%u\n", g.gl_pathv[i],
                                drmModeGetConnectorTypeName(c->connector_type),
                                c->connector_type_id, crt->crtc_id,
                                crt->mode.hdisplay, crt->mode.vdisplay);
                            found = 1;
                        }
                        if (crt) drmModeFreeCrtc(crt);
                    }
                    if (e) drmModeFreeEncoder(e);
                }
                drmModeFreeConnector(c);
            }
            drmModeFreeResources(r);
        }
        close(fd);
    }
    globfree(&g);
    if (!found) fputs("No active DRM connector found\n", stderr);
    return found ? 0 : 1;
}
