static __thread int tls_lib = 9;

int tlv_get(void) { return tls_lib; }
void tlv_set(int v) { tls_lib = v; }
void *tlv_addr(void) { return &tls_lib; }
