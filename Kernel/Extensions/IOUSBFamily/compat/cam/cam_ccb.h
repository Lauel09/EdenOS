/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * Command blocks of the CAM shim; only the fields umass.c reads or writes.
 */
#ifndef EDEN_CAM_CCB_H
#define EDEN_CAM_CCB_H

#include <cam/cam.h>
#include <cam/scsi/scsi_all.h>

struct cam_path;
union ccb;

struct ccb_hdr {
	uint32_t func_code;
	uint32_t status;
	uint32_t flags;
	uint32_t timeout;		/* milliseconds */
	int	target_id;
	uint64_t target_lun;
	int	path;
	void   *done_arg;		/* for the submitter of the command */
};

struct ccb_scsiio {
	struct ccb_hdr ccb_h;
	union {
		uint8_t *cdb_ptr;
		uint8_t cdb_bytes[IOCDBLEN];
	} cdb_io;
	uint8_t	cdb_len;
	uint8_t	*data_ptr;
	uint32_t dxfer_len;
	uint32_t resid;
	uint8_t	scsi_status;
	struct scsi_sense_data sense_data;
	uint8_t	sense_len;
	uint8_t	sense_resid;
};

struct ccb_pathinq {
	struct ccb_hdr ccb_h;
	uint8_t	version_num, hba_inquiry, target_sprt, hba_misc;
	uint16_t hba_eng_cnt;
	int	max_target, max_lun, initiator_id;
	char	sim_vid[SIM_IDLEN], hba_vid[HBA_IDLEN], dev_name[DEV_IDLEN];
	uint32_t unit_number, bus_id, base_transfer_speed, maxio;
	int	protocol, protocol_version, transport, transport_version;
};

struct ccb_trans_settings {
	struct ccb_hdr ccb_h;
	int	protocol, protocol_version, transport, transport_version;
	struct { uint32_t valid; } xport_specific;
};

struct ccb_calc_geometry {
	struct ccb_hdr ccb_h;
};

union ccb {
	struct ccb_hdr ccb_h;
	struct ccb_scsiio csio;
	struct ccb_pathinq cpi;
	struct ccb_trans_settings cts;
	struct ccb_calc_geometry ccg;
};

void	xpt_done(union ccb *);
#define	xpt_freeze_devq(path, count) ((void)(count))
/* Block devices have no cylinder geometry here. */
#define	cam_calc_geometry(ccg, extended) ((void)((ccg)->ccb_h.status = CAM_REQ_CMP))

#endif
