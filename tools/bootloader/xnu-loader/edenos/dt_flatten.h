// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// Bounds-checked device tree flattening. The includer provides DeviceTreeNode,
// DeviceTreeNodeProperty, DT_MAX_NAME and the UEFI integer types.
// Host test: ../../test/booter_kext_test.c.
#ifndef EDENOS_DT_FLATTEN_H
#define EDENOS_DT_FLATTEN_H

// bytes the flattened tree takes
static inline UINTN dt_flat_need(const DeviceTreeNode *node) {
  UINTN n = 2 * sizeof(UINT32);
  for (UINT32 i = 0; i < node->nProperties; i++)
    n += DT_MAX_NAME + sizeof(UINT32) + (((UINTN)node->properties[i]->length + 3) & ~(UINTN)3);
  for (UINT32 i = 0; i < node->nChildren; i++)
    n += dt_flat_need(node->children[i]);
  return n;
}

static inline void dt_put(UINT8 *dst, const void *src, UINTN n) {
  for (UINTN i = 0; i < n; i++)
    dst[i] = src ? ((const UINT8 *)src)[i] : 0;
}

// writes node at buf + *off; 0, without writing past cap, if it does not fit
static inline int dt_flatten_bounded(const DeviceTreeNode *node, UINT8 *buf, UINTN cap, UINTN *off) {
  if (*off > cap || cap - *off < 2 * sizeof(UINT32))
    return 0;
  dt_put(buf + *off, &node->nProperties, sizeof(UINT32));
  dt_put(buf + *off + sizeof(UINT32), &node->nChildren, sizeof(UINT32));
  *off += 2 * sizeof(UINT32);

  for (UINT32 i = 0; i < node->nProperties; i++) {
    const DeviceTreeNodeProperty *p = node->properties[i];
    UINTN padded = ((UINTN)p->length + 3) & ~(UINTN)3;
    UINTN head = DT_MAX_NAME + sizeof(UINT32);
    if (cap - *off < head || cap - *off - head < padded)
      return 0;
    dt_put(buf + *off, p->name, DT_MAX_NAME);
    dt_put(buf + *off + DT_MAX_NAME, &p->length, sizeof(UINT32));
    *off += head;
    dt_put(buf + *off, p->value, p->length);
    dt_put(buf + *off + p->length, 0, padded - p->length);
    *off += padded;
  }

  for (UINT32 i = 0; i < node->nChildren; i++)
    if (!dt_flatten_bounded(node->children[i], buf, cap, off))
      return 0;
  return 1;
}

#endif
