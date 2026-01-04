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

#ifndef VTUNE_H
#define VTUNE_H

// 包含Intel VTune的性能分析API头文件
// ITT = Instrumentation and Tracing Technology（插桩和追踪技术）
#include "ittnotify.h"

namespace X265_NS {

// 宏技巧：将CPU_EVENT宏定义为枚举项生成器
// 这样可以通过包含同一个文件来生成枚举和字符串
#define CPU_EVENT(x) x,

enum VTuneTasksEnum
{
#include "../cpuEvents.h"
    NUM_VTUNE_TASKS         // 枚举项总数，用于数组大小
};
#undef CPU_EVENT

extern __itt_domain* domain;
extern __itt_string_handle* taskHandle[NUM_VTUNE_TASKS];

// VTune范围事件类 - RAII（资源获取即初始化）设计模式
struct VTuneScopeEvent
{
    // 构造函数：开始一个VTune任务
    // 参数 e：VTuneTasksEnum 枚举值，表示要测量的任务类型
    VTuneScopeEvent(int e) { __itt_task_begin(domain, __itt_null, __itt_null, taskHandle[e]); }
    ~VTuneScopeEvent()     { __itt_task_end(domain); }
};

void vtuneInit();                                       // 初始化VTune
void vtuneSetThreadName(const char *name, int id);      // 设置线程名称，便于VTune识别

}

#endif
