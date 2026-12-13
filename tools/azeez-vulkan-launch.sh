#!/bin/sh
# Explicit opt-in to Mesa's non-conformant Bifrost Vulkan driver.
# Never forces an application's rendering API or changes persistent settings.
export PAN_I_WANT_A_BROKEN_VULKAN_DRIVER=1
case "${1:-status}" in
  status|test) exec /usr/libexec/banana/azeez-vulkan-probe ;;
  run) shift; [ "$#" -gt 0 ] || exit 2; exec "$@" ;;
  *) echo "Usage: azeez-vulkan status | test | run COMMAND [ARGS...]" >&2; exit 2 ;;
esac
