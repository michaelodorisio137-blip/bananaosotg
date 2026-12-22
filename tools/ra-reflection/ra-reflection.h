/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MIKEOS_RA_REFLECTION_H
#define MIKEOS_RA_REFLECTION_H
struct gbm_device;
struct ra_reflection;
/* Only called on the frontend GLES context, immediately before eglSwapBuffers. */
void ra_reflection_capture(struct ra_reflection **state, struct gbm_device *gbm,
                           unsigned width, unsigned height);
void ra_reflection_destroy(struct ra_reflection **state);
#endif
