# SPDX-License-Identifier: MPL-2.0
# Guest-line normalisations applied by C77-gate before diffing against the host golden.
# darwin: host current_version is 1.0.0; ours is 10.15.0 - already >= host, so no host
# binary can require more. The district has no C77 change (its scoped rebuild is blocked
# by the libsystem_trace-owned SDK os/log.h, which does not compile standalone).
s/^VER darwin current=10\.15\.0 /VER darwin current=1.0.0 /
# pthread: the macOS runtime hides _pthread_jit_write_with_callback_np from dlsym even
# though the SDK .tbd lists it; our dylib exports it, so the MISSING line is absent and
# only the ok count differs.
/^SYM pthread _pthread_jit_write_with_callback_np MISSING$/d
s/^EXPORTS pthread ok=209 total=209$/EXPORTS pthread ok=208 total=209/
