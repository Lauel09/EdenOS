/* SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.
 * The ASF licenses this file to You under the Apache License, Version 2.0
 * (the "License"); you may not use this file except in compliance with
 * the License.  You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef APR_BASE64_H
#define APR_BASE64_H

#ifndef APU_DECLARE
#define APU_DECLARE(type) type
#endif

#ifdef __cplusplus
extern "C" {
#endif

APU_DECLARE(int) apr_base64_encode_len(int len);
APU_DECLARE(int) apr_base64_encode(char *coded_dst, const char *plain_src, int len_plain_src);
APU_DECLARE(int) apr_base64_encode_binary(char *coded_dst, const unsigned char *plain_src,
                                          int len_plain_src);
APU_DECLARE(int) apr_base64_decode_len(const char *coded_src);
APU_DECLARE(int) apr_base64_decode(char *plain_dst, const char *coded_src);
APU_DECLARE(int) apr_base64_decode_binary(unsigned char *plain_dst, const char *coded_src);

#ifdef __cplusplus
}
#endif

#endif /* !APR_BASE64_H */
