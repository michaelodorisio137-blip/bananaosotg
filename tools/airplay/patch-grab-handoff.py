import sys,pathlib
root=pathlib.Path(sys.argv[1])
def replace(p,a,b):
    f=root/p;s=f.read_text()
    assert s.count(a)==1,(p,a)
    f.write_text(s.replace(a,b))
replace('libavutil/hwcontext_drm.c','    version = drmGetVersion(hwctx->fd);','''    /* Opening a primary node during a frontend handoff may implicitly give
     * this read-only consumer master. Never retain it. */
    if (drmIsMaster(hwctx->fd) && drmDropMaster(hwctx->fd) != 0) {
        int err = errno;
        close(hwctx->fd);
        return AVERROR(err);
    }
    version = drmGetVersion(hwctx->fd);''')
replace('libavdevice/kmsgrab.c','    if (!plane->fb_id) {','''    if (ctx->source_crtc > 0 && plane->crtc_id != ctx->source_crtc) {
        err = AVERROR(EIO);
        goto fail;
    }
    if (!plane->fb_id) {''')
# Release only GEM handles created for GETFB2, exported DMA-BUF fd retains memory.
replace('libavdevice/kmsgrab.c','    drmModeFreeFB2(fb);\n    return err;','''    for (int n = 0; n < 4; n++) {
        if (!fb->handles[n]) continue;
        int unique = 1;
        for (int j = 0; j < n; j++)
            if (fb->handles[j] == fb->handles[n]) unique = 0;
        if (unique) { struct drm_gem_close close_req = { .handle = fb->handles[n] }; drmIoctl(ctx->hwctx->fd, DRM_IOCTL_GEM_CLOSE, &close_req); }
    }
    drmModeFreeFB2(fb);
    return err;''')
replace('libavdevice/kmsgrab.c','    drmModeFreeFB(fb);\n    return err;','''    if (fb && fb->handle) { struct drm_gem_close close_req = { .handle = fb->handle }; drmIoctl(ctx->hwctx->fd, DRM_IOCTL_GEM_CLOSE, &close_req); }
    drmModeFreeFB(fb);
    return err;''')
