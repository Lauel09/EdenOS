/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * SCSI commands and data from SPC-4 and SBC-3.
 */
#ifndef EDEN_SCSI_ALL_H
#define EDEN_SCSI_ALL_H

#define	TEST_UNIT_READY		0x00
#define	REZERO_UNIT		0x01
#define	REQUEST_SENSE		0x03
#define	FORMAT_UNIT		0x04
#define	INQUIRY			0x12
#define	START_STOP_UNIT		0x1b
#define	SEND_DIAGNOSTIC		0x1d
#define	PREVENT_ALLOW		0x1e
#define	READ_FORMAT_CAPACITIES	0x23
#define	READ_CAPACITY		0x25
#define	READ_10			0x28
#define	POSITION_TO_ELEMENT	0x2b
#define	WRITE_AND_VERIFY	0x2e
#define	VERIFY			0x2f
#define	VERIFY_10		0x2f
#define	WRITE_BUFFER		0x3b
#define	READ_BUFFER		0x3c
#define	SSS_START		0x01
#define	MODE_SELECT_10		0x55
#define	WRITE_10		0x2a
#define	SYNCHRONIZE_CACHE	0x35
#define	MODE_SENSE_10		0x5a
#define	READ_16			0x88
#define	WRITE_16		0x8a
#define	SERVICE_ACTION_IN_16	0x9e
#define	READ_12			0xa8
#define	WRITE_12		0xaa

#define	SCSI_REV_2		2
#define	SCSI_STATUS_OK		0x00
#define	SCSI_STATUS_CHECK_COND	0x02

#define	SI_EVPD			0x01
#define	SHORT_INQUIRY_LENGTH	36
#define	SVPD_SUPPORTED_PAGE_LIST 0x00
#define	SVPD_SUPPORTED_PAGES_SIZE 251
#define	SVPD_UNIT_SERIAL_NUMBER	0x80

#define	SSD_KEY_NO_SENSE	0x00
#define	SSD_KEY_NOT_READY	0x02
#define	SSD_KEY_ILLEGAL_REQUEST	0x05
#define	SSD_KEY_UNIT_ATTENTION	0x06
#define	SSD_KEY_DATA_PROTECT	0x07
#define	SSD_TYPE_NONE		0
#define	SSD_ELEM_NONE		0

struct scsi_sense {
	uint8_t	opcode, byte2, unused[2], length, control;
};

struct scsi_test_unit_ready {
	uint8_t	opcode, byte2, unused[3], control;
};

struct scsi_inquiry_data {
	uint8_t	device, dev_qual2, version, response_format;
	uint8_t	additional_length, spc3_flags, spc2_flags, flags;
	char	vendor[8], product[16], revision[4];
};

struct scsi_read_capacity_data {
	uint8_t	addr[4], length[4];
};

struct scsi_vpd_supported_page_list {
	uint8_t	device, page_code, reserved, length;
	uint8_t	list[SVPD_SUPPORTED_PAGES_SIZE];
};

struct scsi_vpd_unit_serial_number {
	uint8_t	device, page_code, reserved, length;
	uint8_t	serial_num[251];
};

/* Fixed (0x70, 0x71) or descriptor (0x72, 0x73) format sense data. */
struct scsi_sense_data {
	uint8_t	error_code;
	uint8_t	bytes[251];
};

static inline uint32_t
scsi_4btoul(const uint8_t *b)
{
	return ((uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 |
	    (uint32_t)b[2] << 8 | b[3]);
}

static inline void
scsi_ulto4b(uint32_t v, uint8_t *b)
{
	b[0] = v >> 24;
	b[1] = v >> 16;
	b[2] = v >> 8;
	b[3] = v;
}

/* The sense key, or -1 when "len" bytes do not hold one. */
int	scsi_get_sense_key(const struct scsi_sense_data *, int len,
	    int show_errors);
void	scsi_set_sense_data(struct scsi_sense_data *, int format,
	    int current_error, int sense_key, int asc, int ascq, int extra);

#endif
