// SPDX-License-Identifier: MPL-2.0
#include <stdint.h>
#include <stddef.h>

struct ccder_blob_range {
	const uint8_t *begin;
	const uint8_t *end;
};
typedef struct ccder_blob_range ccder_blob_t;

#define CCDER_TAG_CLASS_MASK 0xC0
#define CCDER_TAG_CONSTRUCTED 0x20
#define CCDER_TAG_NUMBER_MASK 0x1F
#define CCDER_SEQUENCE_PACKED ((size_t)0x20 << 56 | 0x10)

static int
decode_tag_impl(ccder_blob_t *blob, size_t *tag_out)
{
	const uint8_t *p = blob->begin;
	if (p >= blob->end)
		return 0;
	uint8_t first = *p++;
	size_t number = first & CCDER_TAG_NUMBER_MASK;
	if (number == CCDER_TAG_NUMBER_MASK) {
		number = 0;
		for (;;) {
			if (p >= blob->end)
				return 0;
			uint8_t b = *p++;
			number = (number << 7) | (b & 0x7F);
			if ((b & 0x80) == 0)
				break;
		}
	}
	*tag_out = ((size_t)(first & 0xE0) << 56) | number;
	blob->begin = p;
	return 1;
}

static int
decode_len_impl(ccder_blob_t *blob, size_t *len_out)
{
	const uint8_t *p = blob->begin;
	size_t remaining = (size_t)(blob->end - p);
	*len_out = 0;
	if (remaining == 0)
		return 0;
	uint8_t first = *p;
	size_t len, header;
	if (first < 0x80) {
		len = first;
		header = 1;
	} else if (first == 0x80) {
		return 0;
	} else {
		size_t nbytes = first & 0x7F;
		if (nbytes > sizeof(size_t) || remaining < 1 + nbytes)
			return 0;
		len = 0;
		for (size_t i = 0; i < nbytes; i++)
			len = (len << 8) | p[1 + i];
		header = 1 + nbytes;
	}
	if (len > remaining - header)
		return 0;
	*len_out = len;
	blob->begin = p + header;
	return 1;
}

size_t
ccder_blob_decode_len(ccder_blob_t *blob, size_t *len_out)
{
	return (size_t)decode_len_impl(blob, len_out);
}

size_t
ccder_blob_decode_tag(ccder_blob_t *blob, size_t *tag_out)
{
	return (size_t)decode_tag_impl(blob, tag_out);
}

size_t
ccder_blob_decode_tl(ccder_blob_t *blob, size_t expected_tag, size_t *len_out)
{
	size_t tag;
	*len_out = 0;
	if (!decode_tag_impl(blob, &tag))
		return 0;
	if (tag != expected_tag)
		return 0;
	return (size_t)decode_len_impl(blob, len_out);
}

size_t
ccder_blob_decode_range(ccder_blob_t *blob, size_t expected_tag,
    ccder_blob_t *value_out)
{
	size_t tag, len;
	if (!decode_tag_impl(blob, &tag))
		return 0;
	if (tag != expected_tag)
		return 0;
	if (!decode_len_impl(blob, &len))
		return 0;
	value_out->begin = blob->begin;
	value_out->end = blob->begin + len;
	blob->begin = value_out->end;
	return 1;
}

size_t
ccder_blob_decode_sequence_tl(ccder_blob_t *blob, ccder_blob_t *value_out)
{
	return ccder_blob_decode_range(blob, CCDER_SEQUENCE_PACKED, value_out);
}
