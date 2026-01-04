/*****************************************************************************
* Copyright (C) 2013-2020 MulticoreWare, Inc
*
* Authors: Steve Borho <steve@borho.org>
*          Min Chen <chenm003@163.com>
*
* This program is free software; you can redistribute it and/or modify
* it under the terms of the GNU General Public License as published by
* the Free Software Foundation; either version 2 of the License, or
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
* GNU General Public License for more details.
*
* You should have received a copy of the GNU General Public License
* along with this program; if not, write to the Free Software
* Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02111, USA.
*
* This program is also available under a commercial proprietary license.
* For more information, contact us at license @ x265.com.
*****************************************************************************/

#include "common.h"
#include "bitstream.h"
#include "nal.h"

using namespace X265_NS;

NALList::NALList()
    : m_numNal(0)                 // NAL单元计数：当前存储的NAL数量, 每个元素是一个 x265_nal 结构体
    , m_buffer(NULL)              // 主缓冲区指针：存储所有NAL的原始数据
    , m_occupancy(0)              // 主缓冲区占用大小：已使用的字节数
    , m_allocSize(0)              // 主缓冲区分配大小：总容量
    , m_extraBuffer(NULL)         // 额外缓冲区指针：用于WPP子流拼接, Wavefront Parallel Processing（波前并行处理）
    , m_extraOccupancy(0)         // 额外缓冲区占用大小
    , m_extraAllocSize(0)         // 额外缓冲区分配大小
    , m_annexB(true)              // Annex B格式标志：true=使用起始码，false=使用长度前缀
{
    // 构造函数体为空，所有初始化在初始化列表中完成
}

/**
 * @brief 从一个NALList对象中获取内容，并重置源对象
 *
 * @param other 另一个NALList对象，内容将被转移到当前对象
 *
 * 这是高效的"移动语义"实现，用于避免不必要的数据拷贝, 只拷贝元数据
 * 参数说明：
 * 注意：此函数会修改other对象的状态，使其变为空
 *       这是一种资源接管的操作，避免了深拷贝，提高性能
 *       适用于需要高效传递NAL单元数据的场景，如
 *       在编码过程中将NAL单元从一个列表转移到另一个列表时
 *       例如：在编码过程中将NAL单元从一个列表转移到另一个列表时
 *       这种操作通常用于优化内存使用和性能，避免不必要的内存分配和拷贝
 */
void NALList::takeContents(NALList& other)
{
    /* 获取其他对象的NAL缓冲区，丢弃我们旧的缓冲区 */

    // 释放当前对象的主缓冲区
    X265_FREE(m_buffer);

    // 接管other对象的主缓冲区
    m_buffer = other.m_buffer;          // 指针转移
    m_allocSize = other.m_allocSize;    // 容量转移
    m_occupancy = other.m_occupancy;    // 使用量转移

    /* 拷贝 NAL 单元信息（浅拷贝，只拷贝元数据） */
    m_numNal = other.m_numNal;  // 拷贝NAL数量

    // 拷贝NAL元数据数组（x265_nal结构体）
    // sizeof(x265_nal) * m_numNal：计算需要拷贝的字节数
    memcpy(m_nal, other.m_nal, sizeof(x265_nal) * m_numNal);

    /* 重置other对象，为其重新分配相同大小的缓冲区 */
    other.m_numNal = 0;      // 重置NAL计数
    other.m_occupancy = 0;   // 重置缓冲区使用量

    // 为other对象重新分配缓冲区（保持相同容量）
    // 这是一个重要的设计：保持other对象可用，但内容是空的
    other.m_buffer = X265_MALLOC(uint8_t, m_allocSize);
}

/**
 * @brief 将比特流序列化为NAL单元
 *
 * @param nalUnitType   NAL单元类型（VPS, SPS, PPS, 切片等）
 * @param bs            编码后的比特流对象
 * @param layerId       层ID（用于可伸缩视频编码）
 * @param temporalID    时间ID（用于时间可伸缩性）
 */
void NALList::serialize(NalUnitType nalUnitType, const Bitstream& bs, int layerId, uint8_t temporalID)
{
    // Annex B（附录B）是 MPEG-2 Transport Stream（传输流） 和 MPEG-4 系统
    // 标准中定义的一种字节流格式（Byte Stream Format）。
    // ITU-T H.264/AVC Annex B（针对H.264）
    // ITU-T H.265/HEVC Annex B（针对H.265）
    //
    // Annex B 定义了两种起始码：
    // 1. 4字节起始码：0x00 0x00 0x00 0x01
    // 2. 3字节起始码：     0x00 0x00 0x01
    //
    // 使用规则：
    // - 第一个NAL单元：必须使用4字节起始码
    // - 后续NAL单元：可以使用3字节起始码（节省1字节）
    // - 流开头：通常使用4字节起始码
    // - 参数集（VPS/SPS/PPS）：通常使用4字节起始码
    static const char startCodePrefix[] = { 0, 0, 0, 1 };

    // 获取比特流的有效载荷大小（字节数）
    uint32_t payloadSize = bs.getNumberOfWrittenBytes();

    // 获取比特流的原始数据指针
    const uint8_t* bpayload = bs.getFIFO();

    // 如果比特流缓冲区为空，直接返回
    if (!bpayload)
        return;

    // 计算所需的总缓冲区大小（预估）
    // 包括：起始码 + NAL头 + 有效载荷 + 转义字节 + 额外数据
    uint32_t nextSize = m_occupancy                 // 已使用空间
                      + sizeof(startCodePrefix)     // 起始码大小（4字节）
                      + 2                           // NAL头部大小（2字节）
                      + payloadSize                 // 原始有效载荷
                      + (payloadSize >> 1)          // 预估的转义字节（最多每2字节插入1个0x03）
                      + m_extraOccupancy;           // 额外缓冲区中的数据

    // 检查当前缓冲区是否足够，不够则重新分配
    if (nextSize > m_allocSize)
    {
        // 申请新的缓冲区
        uint8_t *temp = X265_MALLOC(uint8_t, nextSize);
        if (temp)  // 分配成功
        {
            // 拷贝现有数据到新缓冲区
            memcpy(temp, m_buffer, m_occupancy);

            /* 修复现有的有效载荷指针（重要！） */
            // 因为移动了缓冲区，所有指向旧缓冲区的指针都需要更新
            for (uint32_t i = 0; i < m_numNal; i++)
                m_nal[i].payload = temp + (m_nal[i].payload - m_buffer);
                // 计算新指针 = 新基地址 + 旧偏移量

            // 释放旧缓冲区
            X265_FREE(m_buffer);

            // 更新缓冲区指针和容量
            m_buffer = temp;
            m_allocSize = nextSize;
        }
        else  // 分配失败
        {
            x265_log(NULL, X265_LOG_ERROR, "Unable to realloc access unit buffer\n");
            return;
        }
    }

    // 计算写入位置：缓冲区当前使用位置的末尾
    uint8_t *out = m_buffer + m_occupancy;
    uint32_t bytes = 0;  // 当前NAL已写入的字节数

    // 根据格式选择不同的前缀写入方式
    if (!m_annexB)  // 使用长度前缀格式（如MP4格式）
    {
        // 不需要写入起始码
        // 先预留4字节空间，稍后写入NAL长度
        bytes += 4;
    }
    // 这是第一个NAL单元，或者是关键参数集
    else if (!m_numNal ||
             nalUnitType == NAL_UNIT_VPS ||       // 视频参数集
             nalUnitType == NAL_UNIT_SPS ||       // 序列参数集
             nalUnitType == NAL_UNIT_PPS ||       // 图像参数集
             nalUnitType == NAL_UNIT_UNSPECIFIED) // 未指定类型
    {
        // 写入完整的4字节起始码
        memcpy(out, startCodePrefix, 4);
        bytes += 4;
    }
    // Annex B格式的非第一个NAL单元
    else
    {
        // 使用3字节起始码：0x00 0x00 0x01
        // 这样可以节省1字节，同时仍能唯一标识NAL边界
        memcpy(out, startCodePrefix + 1, 3);
        bytes += 3;
    }

    // 写入16位 (2 字节) 的NAL头部（HEVC标准规定）
    // NAL头部结构：
    // | forbidden_zero_bit (1) | nal_unit_type (6) | nuh_reserved_zero_6bits (6) | nuh_temporal_id_plus1 (3) |

    // 第一个字节：7位NAL类型 + 1位禁止位（始终为0）
    out[bytes++] = (uint8_t)nalUnitType << 1;  // 左移1位，低7位为类型，最高位为0

    // 第二个字节：3位层ID + 3位时间ID + 2位保留（全0）
    out[bytes++] = (uint8_t)((layerId << 3) | (temporalID));

    // 把有效载荷写入NAL单元，同时执行字节流防竞争处理
    for (uint32_t i = 0; i < payloadSize; i++)
    {
        /* 执行字节流防竞争（byte stream conformance）处理 */
        // HEVC标准7.4.1节规定，在NAL单元内，以下三字节序列不能在字节对齐位置出现：
        //  0x000000, 0x000001, 0x000002
        // 原因：这些序列可能被误认为是起始码

        // 检查是否可能形成禁止的三字节序列
        // 条件：当前位置已写入至少2字节，且最近两字节都是0x00，
        // 当前要写入的字节<=0x02，且NAL类型不是UNSPECIFIED
        if (i > 2 &&                         // 确保有足够的上下文
            !out[bytes - 2] &&               // 前第2字节是0x00
            !out[bytes - 3] &&               // 前第3字节是0x00
            out[bytes - 1] <= 0x03 &&        // 前第1字节是0x00-0x03
            nalUnitType != NAL_UNIT_UNSPECIFIED)  // UNSPECIFIED类型不需要防竞争
        {
            /* 注入0x03字节以防止模拟起始码 */
            // 技巧：将当前要写入的字节后移，在前面插入0x03
            out[bytes] = out[bytes - 1];    // 保存当前字节
            out[bytes - 1] = 0x03;          // 插入防竞争字节
            bytes++;                        // 增加写入计数
        }

        // 写入原始比特流的一个字节
        out[bytes++] = bpayload[i];
    }

    // 断言检查：确保实际写入的字节数不超过预估的最大值
    X265_CHECK(bytes <= 4 + 2 + payloadSize + (payloadSize >> 1), "NAL buffer overflow\n");

    // 如果有额外的缓冲区数据（来自WPP子流），追加到当前NAL
    if (m_extraOccupancy)
    {
        /* 这些字节是由serializeSubstreams函数转义处理的 */
        memcpy(out + bytes, m_extraBuffer, m_extraOccupancy);
        bytes += m_extraOccupancy;
        m_extraOccupancy = 0;  // 清空额外缓冲区
    }

    // 处理RBSP尾部规则（HEVC标准7.4.1.1节）
    // 当RBSP数据的最后一个字节是0x00时（仅当RBSP以cabac_zero_word结束时），
    // 必须在数据末尾追加一个0x03字节
    if (!out[bytes - 1])  // 检查最后一个字节是否为0x00
        out[bytes++] = 0x03;

    // 如果是长度前缀格式，现在写入NAL长度
    if (!m_annexB)
    {
        uint32_t dataSize = bytes - 4;  // 减去预留的4字节长度字段
        // 以大端字节序写入长度
        out[0] = (uint8_t)(dataSize >> 24);  // 最高有效字节
        out[1] = (uint8_t)(dataSize >> 16);
        out[2] = (uint8_t)(dataSize >> 8);
        out[3] = (uint8_t)dataSize;          // 最低有效字节
    }

    // 更新缓冲区的总使用量
    m_occupancy += bytes;

    // 断言检查：确保NAL计数不超过最大限制
    X265_CHECK(m_numNal < (uint32_t)MAX_NAL_UNITS, "NAL count overflow\n");

    // 存储NAL单元的元数据
    x265_nal& nal = m_nal[m_numNal++];  // 获取引用并递增计数
    nal.type = nalUnitType;             // NAL类型
    nal.sizeBytes = bytes;              // 整个NAL的大小（包括前缀）
    nal.payload = out;                  // 指向NAL数据的指针
}

/* concatenate and escape WPP sub-streams, return escaped row lengths.
 * These streams will be appended to the next serialized NAL */
// 函数功能：拼接并转义WPP（波前并行处理）子流
// 返回：最大子流长度（字节数）
uint32_t NALList::serializeSubstreams(uint32_t* streamSizeBytes, uint32_t streamCount, const Bitstream* streams)
{
    // 计算所需缓冲区大小
    uint32_t maxStreamSize = 0;  // 最大子流大小
    uint32_t estSize = 0;        // 预估总大小

    for (uint32_t s = 0; s < streamCount; s++)
        estSize += streams[s].getNumberOfWrittenBytes();  // 原始大小

    estSize += estSize >> 1;  // 加上转义字节的预估（最多每2字节插入1个0x03）

    // 检查并重新分配额外缓冲区
    if (estSize > m_extraAllocSize)
    {
      uint8_t *temp = (uint8_t *)x265_malloc(sizeof(uint8_t) * (estSize));
      if (temp) {
        X265_FREE(m_extraBuffer);
        m_extraBuffer = temp;
        m_extraAllocSize = estSize;
      } else {
        x265_log(NULL, X265_LOG_ERROR,
                 "Unable to realloc WPP substream concatenation buffer\n");
        return 0;
      }
    }

    // 开始拼接和转义处理
    uint32_t bytes = 0;           // 已处理的字节数
    uint8_t *out = m_extraBuffer; // 输出指针

    for (uint32_t s = 0; s < streamCount; s++)
    {
        const Bitstream& stream = streams[s];
        uint32_t inSize = stream.getNumberOfWrittenBytes();
        const uint8_t *inBytes = stream.getFIFO();
        uint32_t prevBufSize = bytes;  // 记录处理前的字节数

        if (inBytes)  // 如果子流有数据
        {
            for (uint32_t i = 0; i < inSize; i++)
            {
                // 防竞争处理（与主serialize函数类似但更简单）
                // 检查是否可能形成禁止的三字节序列
                if (bytes >= 2 &&                    // 已写入至少2字节
                    !out[bytes - 2] &&              // 前第2字节是0x00
                    !out[bytes - 1] &&              // 前第1字节是0x00
                    inBytes[i] <= 0x03)             // 当前字节<=0x03
                {
                    /* 注入0x03字节防止模拟起始码 */
                    out[bytes++] = 3;  // 插入转义字节
                }

                // 写入原始字节
                out[bytes++] = inBytes[i];
            }
        }

        // 记录每个子流的大小（除了最后一个）
        if (s < streamCount - 1)
        {
            streamSizeBytes[s] = bytes - prevBufSize;  // 计算子流大小
            if (streamSizeBytes[s] > maxStreamSize)
                maxStreamSize = streamSizeBytes[s];  // 更新最大值
        }
    }

    // 更新额外缓冲区的使用量
    m_extraOccupancy = bytes;

    // 返回最大子流大小（用于后续处理）
    return maxStreamSize;
}
