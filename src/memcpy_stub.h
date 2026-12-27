/* SPDX-License-Identifier: GPL-2.0 */
/*
 * memcpy_stub.h - 内联 local_memcpy，保证仓库内源码可独立编译 / 复现。
 *
 * 历史手工构建中 local_memcpy 由未入库的 memcpy_stub.c（stub 对象）提供；
 * src/oc136b-v3.0.c 调用了 local_memcpy，若仓库内只有源码而没有实现，
 * 链接时 local_memcpy 会成为未解析符号，v3.0 二进制无法从仓库复现。
 * 因此这里直接用 static inline 的逐字节拷贝循环实现，不引入新的 KO 未定义符号。
 */
#ifndef OC136B_MEMCPY_STUB_H
#define OC136B_MEMCPY_STUB_H

#include <linux/types.h>

static inline void *local_memcpy(void *dst, const void *src, size_t n)
{
	u8 *d = (u8 *)dst;
	const u8 *s = (const u8 *)src;
	size_t i;

	for (i = 0; i < n; i++)
		d[i] = s[i];
	return dst;
}

#endif /* OC136B_MEMCPY_STUB_H */
