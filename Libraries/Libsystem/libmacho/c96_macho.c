/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * C96: fileset-entry load command byte swap, exported by Apple's libmacho.
 * Behaviour pinned by a host probe: every field is swapped unconditionally
 * (cmd, cmdsize, vmaddr, fileoff, entry_id.offset, reserved).
 */
#include <stdint.h>
#include <libkern/OSByteOrder.h>

#ifndef LC_FILESET_ENTRY
#define LC_FILESET_ENTRY (0x35 | 0x80000000)
union lc_str_c96 {
	uint32_t offset;
};
struct fileset_entry_command {
	uint32_t cmd;
	uint32_t cmdsize;
	uint64_t vmaddr;
	uint64_t fileoff;
	union lc_str_c96 entry_id;
	uint32_t reserved;
};
#endif

void
swap_fileset_entry_command(struct fileset_entry_command *cmd, int target_byte_sex)
{
	(void)target_byte_sex;
	cmd->cmd = OSSwapInt32(cmd->cmd);
	cmd->cmdsize = OSSwapInt32(cmd->cmdsize);
	cmd->vmaddr = OSSwapInt64(cmd->vmaddr);
	cmd->fileoff = OSSwapInt64(cmd->fileoff);
	cmd->entry_id.offset = OSSwapInt32(cmd->entry_id.offset);
	cmd->reserved = OSSwapInt32(cmd->reserved);
}
