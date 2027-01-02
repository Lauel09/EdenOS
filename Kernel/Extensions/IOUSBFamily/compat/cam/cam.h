/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * The parts of CAM that umass.c uses, served by glue/eden_usb_scsi.c.
 */
#ifndef EDEN_CAM_H
#define EDEN_CAM_H

#define	CAM_CDB_POINTER		0x01
#define	CAM_DIR_IN		0x40
#define	CAM_DIR_OUT		0x80
#define	CAM_DIR_NONE		0xc0
#define	CAM_DIR_MASK		0xc0

#define	CAM_REQ_INPROG		0x00
#define	CAM_REQ_CMP		0x01
#define	CAM_REQ_CMP_ERR		0x04
#define	CAM_SEL_TIMEOUT		0x0a
#define	CAM_SCSI_STATUS_ERROR	0x0c
#define	CAM_SCSI_BUSY		0x0f
#define	CAM_AUTOSENSE_FAIL	0x10
#define	CAM_FUNC_NOTAVAIL	0x3a
#define	CAM_STATUS_MASK		0x3f
#define	CAM_DEV_QFRZN		0x40
#define	CAM_AUTOSNS_VALID	0x80
#define	CAM_SIM_QUEUED		0x200
#define	CAM_SUCCESS		0
#define	CAM_MAX_CDBLEN		16

#define	TRUE			1
/* Largest transfer of one command (cpi->maxio). */
#define	maxphys			(128 * 1024)

typedef int cam_status;

#define	XPT_NOOP		0x00
#define	XPT_SCSI_IO		0x01
#define	XPT_PATH_INQ		0x04
#define	XPT_GET_TRAN_SETTINGS	0x17
#define	XPT_SET_TRAN_SETTINGS	0x18
#define	XPT_CALC_GEOMETRY	0x19
#define	XPT_RESET_DEV		0x14

#define	SIM_IDLEN		16
#define	HBA_IDLEN		16
#define	DEV_IDLEN		16
#define	IOCDBLEN		16
#define	PIM_NO_6_BYTE		0x08
#define	PROTO_SCSI		1
#define	XPORT_USB		3

#endif
