// SPDX-License-Identifier: MPL-2.0
int c28_interposed_target(void);
int c28_int_call(void){ return c28_interposed_target(); }
