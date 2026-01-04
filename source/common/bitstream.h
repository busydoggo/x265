/*****************************************************************************
 * Copyright (C) 2013-2020 MulticoreWare, Inc
 *
 * Author: Steve Borho <steve@borho.org>
 *         Min Chen <chenm003@163.com>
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

#include <stdint.h>

// 头文件保护宏，防止重复包含
#ifndef X265_BITSTREAM_H
#define X265_BITSTREAM_H 1

// x265 命名空间
namespace X265_NS {
// 私有命名空间（仅供内部使用）

// BitInterface：比特流操作接口的抽象基类
// 设计模式：策略模式，定义统一的比特流操作接口
class BitInterface
{
public:
    // 写入指定比特数的值（核心函数）
    // val: 要写入的值，numBits: 写入的比特数（1-32）
    virtual void     write(uint32_t val, uint32_t numBits)  = 0;

    // 写入一个完整的字节（8位）
    virtual void     writeByte(uint32_t val)                = 0;

    // 重置比特流（清空内容）
    virtual void     resetBits()                            = 0;

    // 获取已写入的总比特数
    virtual uint32_t getNumberOfWrittenBits() const         = 0;

    // 写1比特对齐（用1填充直到字节对齐）
    virtual void     writeAlignOne()                        = 0;

    // 写0比特对齐（用0填充直到字节对齐）
    virtual void     writeAlignZero()                       = 0;

    // 虚析构函数，确保正确释放派生类资源
    virtual ~BitInterface() {}
};

// BitCounter：比特计数器类（仅计数不存储）
// 用途：在编码前估算比特流大小，用于码率控制
class BitCounter : public BitInterface
{
protected:
    uint32_t  m_bitCounter;  // 比特计数器，记录已"写入"的比特数

public:
    // 构造函数：初始化计数器为0
    BitCounter() : m_bitCounter(0) {}

    // 实现write方法：只增加计数，不实际写入数据
    void     write(uint32_t, uint32_t num)  { m_bitCounter += num; }

    // 实现writeByte方法：增加8位计数
    void     writeByte(uint32_t)            { m_bitCounter += 8;   }

    // 重置计数器为0
    void     resetBits()                    { m_bitCounter = 0;    }

    // 返回当前计数值
    uint32_t getNumberOfWrittenBits() const { return m_bitCounter; }

    // 对齐操作：BitCounter不需要实际对齐，空实现
    void     writeAlignOne()                { }
    void     writeAlignZero()               { }
};

// Bitstream：实际的比特流类（存储和操作比特数据）
// 核心功能：实现HEVC/H.265标准中的比特流生成
class Bitstream : public BitInterface
{
public:
    // 构造函数（在实现文件中定义）
    Bitstream();

    // 析构函数：释放分配的缓冲区
    ~Bitstream()                             { X265_FREE(m_fifo); }

    // 重置比特流：清空所有内容和状态
    void resetBits()
    {
        m_partialByteBits = 0;                    // 重置计数
        m_byteOccupancy = 0;                      // 重置计数
        m_partialByte = 0;                        // 清空部分字节
    }

    // 获取已写入的字节数
    uint32_t getNumberOfWrittenBytes() const { return m_byteOccupancy; }

    // 获取已写入的总比特数（字节数×8 + 部分字节中的比特数）
    uint32_t getNumberOfWrittenBits()  const
    {
        return m_byteOccupancy * 8 + m_partialByteBits;
    }

    // 获取底层数据缓冲区的指针（用于后续NAL单元打包）
    const uint8_t* getFIFO() const           { return m_fifo; }

    // 从另一个比特流复制状态（浅拷贝，共享数据）
    void copyBits(Bitstream* stream)
    {
        m_partialByteBits = stream->m_partialByteBits;
        m_byteOccupancy = stream->m_byteOccupancy;
        m_partialByte = stream->m_partialByte;
    }

    // 核心方法：写入指定比特数的值（在实现文件中定义）
    void     write(uint32_t val, uint32_t numBits);

    // 写入一个完整字节（8位）
    void     writeByte(uint32_t val);

    // 用1比特填充直到字节对齐（HEVC标准要求）
    void     writeAlignOne();

    // 用0比特填充直到字节对齐
    void     writeAlignZero();

    // HEVC字节对齐：先写1个1比特，然后用0填充到字节对齐
    void     writeByteAlignment();

private:
    uint8_t *m_fifo;            // FIFO缓冲区指针，存储实际的字节数据
    uint32_t m_byteAlloc;       // 缓冲区分配的总字节数（容量）
    uint32_t m_byteOccupancy;   // 缓冲区当前使用的字节数（有效数据）
    uint32_t m_partialByteBits; // 当前部分字节中已写入的比特数（0-7）
    uint8_t  m_partialByte;     // 当前部分字节（等待凑满8位写入缓冲区）

    // 私有方法：向缓冲区尾部添加一个完整字节
    void     push_back(uint8_t val);
};

// 指数哥伦布编码（Exponential-Golomb）查找表
// 用于快速计算UE（无符号指数哥伦布编码）码字的比特长度
// 表大小：256，对应ue(v)编码中M的值（M = codeNum + 1）
static const uint8_t bitSize[256] =
{
    // 规律：每个长度值重复的次数等于上一个长度值重复次数的2倍
    // 长度1: 重复2次（codeNum=0,1）
    1, 1,
    // 长度3: 重复4次（codeNum=2-5）
    3, 3, 5, 5, 5, 5,
    // 长度7: 重复8次
    7, 7, 7, 7, 7, 7, 7, 7,
    // 长度9: 重复16次
    9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9,
    // 长度11: 重复32次
    11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11,
    11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11,
    // 长度13: 重复64次
    13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13,
    13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13,
    13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13,
    13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13,
    // 长度15: 重复128次
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
};

// UE（无符号指数哥伦布编码）的比特长度计算函数
// 公式：codeNum = val，编码长度 = 2*floor(log2(codeNum+1)) + 1
static inline int bs_size_ue(unsigned int val)
{
    // 使用查找表：bitSize[codeNum + 1]
    return bitSize[val + 1];
}

// 大值UE的比特长度计算函数（优化版本）
static inline int bs_size_ue_big(unsigned int val)
{
    if (val < 255)  // 小值：直接查表
        return bitSize[val + 1];
    else  // 大值：使用两级查表，减少表大小
        return bitSize[(val + 1) >> 8] + 16;
        // 解释：val+1 >> 8 获取高8位，查表得基础长度，加16对应低8位
}

// SE（有符号指数哥伦布编码）的比特长度计算函数
// 有符号到无符号映射：k = 2*|val| - (val <= 0)
static inline int bs_size_se(int val)
{
    // 计算映射后的无符号值
    int tmp = 1 - val * 2;  // tmp = 1 - 2*val

    if (tmp < 0) tmp = val * 2;  // 如果val>0，tmp=2*val
    // 此时tmp = 2*|val| - (val <= 0) ? 1 : 0

    if (tmp < 256)  // 小值：直接查表
        return bitSize[tmp];
    else  // 大值：两级查表
        return bitSize[tmp >> 8] + 16;
}

// 语法元素写入器类
// 封装HEVC标准中各种语法元素的写入操作
class SyntaxElementWriter
{
public:
    BitInterface* m_bitIf;  // 指向比特流接口的指针（多态）

    // 构造函数：初始化比特流接口为NULL
    SyntaxElementWriter() : m_bitIf(NULL) {}

    /* 静默丢弃语法元素的名称（调试信息） */
    // 宏包装，提供与HEVC测试模型（HM）相似的API

    // 写入固定长度码字（定长编码）
    inline void WRITE_CODE(uint32_t code, uint32_t length, const char *) {
        writeCode(code, length);
    }

    // 写入无符号指数哥伦布码（UE）
    inline void WRITE_UVLC(uint32_t code, const char *) {
        writeUvlc(code);
    }

    // 写入有符号指数哥伦布码（SE）
    inline void WRITE_SVLC(int32_t code, const char *) {
        writeSvlc(code);
    }

    // 写入标志位（1比特）
    inline void WRITE_FLAG(bool flag, const char *) {
        writeFlag(flag);
    }

    // 实际写入固定长度码字
    void writeCode(uint32_t code, uint32_t length) {
        m_bitIf->write(code, length);
    }

    // 写入UE码（在实现文件中定义，使用writeCode实现）
    void writeUvlc(uint32_t code);

    // 写入SE码：先转换为UE码，再写入
    void writeSvlc(int32_t code) {
        // SE到UE的映射公式：k = 2*|val| - (val <= 0)
        uint32_t ucode = (code <= 0) ? -code << 1 : (code << 1) - 1;
        writeUvlc(ucode);
    }

    // 写入标志位
    void writeFlag(bool code) {
        m_bitIf->write(code, 1);
    }
};

} // 结束命名空间 X265_NS

#endif // ifndef X265_BITSTREAM_H
