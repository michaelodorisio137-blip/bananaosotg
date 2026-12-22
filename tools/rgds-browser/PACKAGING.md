# MikeOS native browser runtime (staging)

This is an installer checklist, not a deployable OTA. Build the browser with the
pinned RG DS SDK. Preserve WebKit's sandbox build option and require a candidate
kernel with user, PID and network namespaces and seccomp filtering. Install
matching kernel modules. Never substitute a root executable or disable the
sandbox. The launcher checks namespace availability as the dedicated user.

Install the executable at /usr/bin/rgds-browser and this launcher at
/usr/libexec/banana/run-rgds-browser (0755, root-owned). Include bwrap,
setpriv, unshare, dbus-run-session, CA certificates and the named DejaVu font.
Reserve a non-login mikeweb user/group; give only the necessary board-specific
graphics and touch device permissions, not global write access. Confirm /data
and /run meet the launcher's root ownership and directory mode requirements.
Only mikeweb should be allowed to read its browser data directories.

Audit the combined staged rootfs with:
```
python3 tools/rgds-browser/audit-runtime.py "$ROOTFS" usr/bin/rgds-browser \
    "$WEB_PROCESS_ELF" "$NETWORK_PROCESS_ELF" "$GPU_PROCESS_ELF"
```
Use paths relative to the rootfs and omit subprocess types absent in the pinned
build. Include WebKit subprocesses at their compiled install paths, GIO TLS
modules, certificate roots, GL/DRM drivers, font and related data. The audit
checks ELF loader and DT_NEEDED edges, not dynamically discovered plugins.

On device, exercise the actual menu's display release and reacquisition, both
panels, touch, successful HTTPS navigation with JavaScript and images, invalid
certificate refusal, ad blocking and exit. Confirm WebKit subprocess sandbox
and seccomp active (not only that unshare succeeds); check native dependencies,
boot/resume and representative unchanged firmware features. Do not install or
publish until verified.

Local launcher syntax and non-root refusal, wrong architecture rejection, and
rootfs traversal rejection passed. Physical and native runtime tests pending.
