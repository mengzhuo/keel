/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

/* Deliberately uses the initial-exec TLS model.  A dlopen()ed module of this
   shape is rejected by musl (and keel) because the static offset is invalid
   in threads that already exist. */
__thread int ie_tls = 7;

int ie_tls_get(void) { return ie_tls; }
