/*****************************************************************************
* Copyright (C) 2013-2020 MulticoreWare, Inc
*
* Authors: Steve Borho <steve@borho.org>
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

#ifndef X265_NAL_H
#define X265_NAL_H

#include "common.h"
#include "x265.h"

namespace X265_NS {
// private namespace

class Bitstream;

// NALList类：用于管理和存储HEVC/H.265编码器中的NAL（网络抽象层）单元
// 这个类封装了NAL单元的存储、序列化和格式转换功能
class NALList
{
public:
    // 根据不同的编码特性配置NAL单元的最大数量限制
    // 条件编译：当启用多视图(MULTIVIEW)或Alpha通道(ALPHA)功能时
    #if ENABLE_MULTIVIEW || ENABLE_ALPHA
        // 多视图或Alpha编码需要更多NAL单元，因为：
        // 1. 多视图编码：每个视图可能需要独立的VPS、SPS、PPS、切片等NAL
        // 2. Alpha通道：可能需要额外的SEI或用户数据NAL
        static const int MAX_NAL_UNITS = 32;  // 最大32个NAL单元
    #else
        // 标准单视图编码：通常一个访问单元包含：
        // - 1个VPS（视频参数集）
        // - 1个SPS（序列参数集）
        // - 1个PPS（图像参数集）
        // - 若干切片（通常1-10个）
        // - 可选SEI（补充增强信息）
        // - 可选AUD（访问单元分隔符）
        static const int MAX_NAL_UNITS = 16;  // 最大16个NAL单元
    #endif

public:
    // ==================== 成员变量声明 ====================

    // 1. NAL单元元数据数组 - 固定大小的数组，存储每个NAL的描述信息
    // x265_nal结构体通常包含以下字段：
    //   - type: NAL单元类型（VPS、SPS、PPS、切片等）
    //   - sizeBytes: NAL单元总大小（包括起始码/长度前缀）
    //   - payload: 指向NAL原始数据的指针
    x265_nal    m_nal[MAX_NAL_UNITS];

    // 2. 当前存储的NAL单元数量 - 实际使用的m_nal数组元素个数
    // 范围：0 到 MAX_NAL_UNITS
    uint32_t    m_numNal;

    // 3. 主数据缓冲区 - 存储所有NAL单元的原始字节数据
    // 这是一个连续的字节数组，包含：
    //   - Annex B起始码 或 长度前缀
    //   - NAL头部（2字节）
    //   - RBSP（原始字节序列载荷）数据
    //   - 防竞争插入的0x03字节
    uint8_t*    m_buffer;

    // 4. 主缓冲区占用大小 - 当前已使用的字节数
    // 这是m_buffer中有效数据的总长度
    uint32_t    m_occupancy;

    // 5. 主缓冲区分配大小 - 总共分配的内存字节数
    // 通常大于或等于m_occupancy，用于避免频繁重新分配
    uint32_t    m_allocSize;

    // 6. 额外数据缓冲区 - 专门用于存储WPP（波前并行处理）子流数据
    // 在HEVC的WPP模式中，每个CTU行独立编码，需要先拼接这些子流
    // 然后再将它们添加到主NAL中
    uint8_t*    m_extraBuffer;

    // 7. 额外缓冲区占用大小 - 当前已使用的字节数
    uint32_t    m_extraOccupancy;

    // 8. 额外缓冲区分配大小 - 总共分配的内存字节数
    uint32_t    m_extraAllocSize;

    // 9. Annex B格式标志 - 控制输出格式
    // true: 使用Annex B格式（起始码：0x000001或0x00000001）
    // false: 使用长度前缀格式（4字节NAL长度 + NAL数据）
    // 应用场景：
    //   - Annex B: MPEG-2 TS传输流、原始HEVC流文件
    //   - 长度前缀: MP4、MOV等ISO BMFF容器格式
    bool        m_annexB;

    // ==================== 成员函数声明 ====================

    // 1. 构造函数 - 初始化所有成员变量
    // 在实现文件中定义，初始化所有指针为NULL，计数器为0
    NALList();

    // 2. 析构函数 - 释放分配的内存
    // 内联实现，确保正确释放所有动态分配的内存
    // X265_FREE是x265内部的内存释放宏，封装了平台特定的释放函数
    ~NALList() {
        X265_FREE(m_buffer);       // 释放主缓冲区
        X265_FREE(m_extraBuffer);  // 释放额外缓冲区
        // 注意：m_nal是固定大小数组，在栈上分配，不需要手动释放
    }

    // 3. 内容转移函数 - 高效的"移动语义"实现
    // 将另一个NALList对象的内容"移动"到当前对象
    // 参数：other - 源NALList对象（内容将被清空但保持可用状态）
    // 特性：
    //   - 避免深度拷贝大数据
    //   - 适合在编码管道中传递数据
    //   - 保持other对象可用（重新分配相同大小的空缓冲区）
    void takeContents(NALList& other);

    // 4. 序列化函数 - 核心功能，将比特流打包成NAL单元
    // 参数说明：
    //   nalUnitType: NAL单元类型枚举（VPS=32, SPS=33, PPS=34, 切片等）
    //   bs: 编码后的比特流对象，包含压缩后的视频数据
    //   layerId: 层标识符（默认为0），用于可伸缩视频编码（SVC）
    //   temporalID: 时间层ID（默认为1），用于时间可伸缩性
    //   时间ID范围：0-6，值越小表示越基础的时间层
    void serialize(NalUnitType      nalUnitType,
                   const Bitstream& bs,
                   int              layerId = 0,
                   uint8_t          temporalID = 1);

    // 5. 子流序列化函数 - 专门处理WPP（波前并行处理）子流
    // 参数说明：
    //   streamSizeBytes: 输出数组，存储每个子流的大小（字节数）
    //   streamCount: 子流数量（通常等于CTU行数）
    //   streams: 子流比特流对象数组
    // 返回值：最大的子流大小（字节数），用于后续处理
    // 功能：将多个WPP子流拼接成一个完整切片，并进行防竞争处理
    uint32_t serializeSubstreams(uint32_t        *streamSizeBytes,
                                 uint32_t         streamCount,
                                 const Bitstream *streams);
};

}

#endif // ifndef X265_NAL_H
