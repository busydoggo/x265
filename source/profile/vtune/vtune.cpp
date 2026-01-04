/*****************************************************************************
 * Copyright (C) 2013-2020 MulticoreWare, Inc
 *
 * Authors: Steve Borho <steve@borho.org>
 *
 * 用于 Intel VTune Profiler 性能分析工具。
 * 它允许 x265 编码器在运行时生成详细的性能分析数据，帮助开发者优化编码性能。
 *
 * # 1. 运行热点分析
 * vtune -collect hotspots -result-dir ./results ./x265 input.y4m -o output.hevc
 *
 * # 2. 分析结果
 * # 发现：encodeCTU() 函数占用 60% 的时间
 * # encodeCTU 内部：
 * #   - 运动估计：40%
 * #   - 模式决策：30%
 * #   - 变换量化：20%
 * #   - 熵编码：10%
 *
 * # 运行微架构分析
 * vtune -collect uarch-exploration ./x265
 *
 * # 发现：
 * # 1. IPC（每周期指令数）仅 1.2（较低）
 * # 2. L1 缓存命中率 85%（尚可）
 * # 3. 分支预测错误率 8%（较高）
 * # 4. 向量化指令比例 40%（较低）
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

#include "vtune.h"
#include <stdio.h>

// 匿名命名空间，避免全局命名冲突
namespace {

// 宏技巧：将CPU_EVENT宏定义为字符串生成器
// 为每个事件生成对应的字符串名称
#define CPU_EVENT(x) #x,
const char *stringNames[] =
{
#include "../cpuEvents.h"
};
#undef CPU_EVENT

}

namespace X265_NS {

__itt_domain* domain;                                   // VTune 域指针
__itt_string_handle* taskHandle[NUM_VTUNE_TASKS];       // VTune 任务句柄数组

// 初始化VTune性能分析
void vtuneInit()
{
    // 创建一个VTune域（domain），用于组织相关的性能事件
    // "x265" 是域的标识符，在VTune界面中显示
    domain = __itt_domain_create("x265");

    // 计算字符串数组的长度
    // sizeof(stringNames)：整个数组的字节大小
    // sizeof(const char *)：单个指针的字节大小
    size_t length = sizeof(stringNames) / sizeof(const char *);

    // 为每个性能事件创建字符串句柄
    for (size_t i = 0; i < length; i++)
        taskHandle[i] = __itt_string_handle_create(stringNames[i]);
        // 创建VTune可以识别的字符串句柄，用于标识不同的任务
}

// 设置线程名称，便于在VTune中识别不同的线程
void vtuneSetThreadName(const char *name, int id)
{
    char threadname[128];  // 线程名称缓冲区

    // 格式化线程名称：基础名称 + 线程ID
    // 例如：name="Encoder", id=1 → "Encoder 1"
    snprintf(threadname, sizeof(threadname), "%s %d", name, id);

    // 告诉VTune当前线程的名称
    // 这会在VTune分析器中显示，帮助识别不同线程的活动
    __itt_thread_set_name(threadname);
}

}
