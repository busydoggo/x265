/*****************************************************************************
 * Copyright (C) 2013-2020 MulticoreWare, Inc
 *
 * Authors: Steve Borho <steve@borho.org>
 *
 * PPA = Performance Primitives and Analysis（性能原语与分析）
 * PPA 是一个跨平台的性能分析库，专门为多媒体编解码器（如 x265）提供：
 *
 * 性能计数：精确测量代码执行时间
 * CPU 监控：监控 CPU 使用率、频率、功耗
 * 平台分析：分析系统级性能瓶颈
 * 硬件加速：提供优化的底层计算函数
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

// PPA（性能原语与分析）库的初始化代码
// 该文件负责动态加载PPA库并进行初始化

// 如果编译时定义了ENABLE_PPA宏，则启用PPA功能
// cmake ../source -DENABLE_PPA=ON
#if defined(ENABLE_PPA)

// 包含PPA库的头文件，定义了PPA的接口和数据结构
#include "ppa.h"
// 标准库头文件，提供动态内存管理和退出函数
#include <stdlib.h>

// 宏定义：将CPU事件和分组转换为字符串对
// x: CPU事件名称，y: 分组名称
// 示例：PPA_REGISTER_CPU_EVENT2GROUP(encodeCTU, EncodeGroup) -> "encodeCTU", "EncodeGroup",
#define PPA_REGISTER_CPU_EVENT2GROUP(x, y) #x, #y,

// 宏定义：为没有分组的CPU事件生成字符串对
// 示例：CPU_EVENT(frameRead) -> "frameRead", "NoGroup",
#define CPU_EVENT(x) PPA_REGISTER_CPU_EVENT2GROUP(x, NoGroup)

// 全局字符串数组，存储所有CPU事件及其分组的名称
// 这个数组将被传递给PPA库进行注册
const char *PPACpuAndGroup[] =
{
    // 包含cpuEvents.h文件，该文件定义了所有CPU事件
    // 使用宏展开生成事件-分组对
#include "../cpuEvents.h"
    ""  // 结束标记，空字符串表示数组结束
};

// 取消宏定义，避免影响其他代码
#undef CPU_EVENT
#undef PPA_REGISTER_CPU_EVENT2GROUP

// 声明外部函数指针类型
// 使用extern "C"确保C语言链接约定，避免C++名称修饰
extern "C" {
    // PPA库初始化函数指针类型
    // 参数：const char ** - 事件分组数组，int - 事件数量
    // 返回值：ppa::Base* - PPA基础对象指针
    typedef ppa::Base *(FUNC_PPALibInit)(const char **, int);

    // PPA库释放函数指针类型
    // 参数：ppa::Base* & - PPA基础对象指针的引用
    typedef void (FUNC_PPALibRelease)(ppa::Base* &);
}

// 使用ppa命名空间，方便访问PPA的类型和函数
using namespace ppa;

// 静态全局变量声明
// _pfuncPpaRelease: PPA库释放函数的指针
static FUNC_PPALibRelease *_pfuncPpaRelease;

// ppabase: PPA库的全局基础对象指针，用于后续所有PPA操作
// 定义在ppa命名空间中，声明为外部可见
ppa::Base *ppa::ppabase;

// 静态函数：在程序退出时自动释放PPA资源
// 使用atexit注册，确保资源正确清理
static void _ppaReleaseAtExit()
{
    // 调用PPA库的释放函数，传入ppabase指针的引用
    // 这样PPA库可以修改指针（设置为nullptr）
    _pfuncPpaRelease(ppabase);
}

// Windows平台特定的初始化代码
#ifdef _WIN32
#include <windows.h>  // Windows API头文件

// 根据平台架构（32位/64位）选择不同的PPA DLL名称
#if defined(_M_X64) || defined(__x86_64__) || defined(__amd64__)
    // 64位平台
# ifdef UNICODE  // Unicode支持
# define PPA_DLL_NAME L"ppa64.dll"  // 宽字符版本
# else
# define PPA_DLL_NAME "ppa64.dll"   // ANSI版本
# endif
#else
    // 32位平台
# ifdef UNICODE
# define PPA_DLL_NAME L"ppa.dll"
# else
# define PPA_DLL_NAME "ppa.dll"
# endif
#endif // if defined(_M_X64) || defined(__x86_64__) || defined(__amd64__)

// Windows平台的PPA初始化函数
void initializePPA(void)
{
    // 如果已经初始化，直接返回（单例模式）
    if (ppabase)
        return;

    // 动态加载PPA DLL库
    // LoadLibrary: Windows API，加载动态链接库
    HMODULE _ppaLibHandle = LoadLibrary(PPA_DLL_NAME);
    if (!_ppaLibHandle)
        return;  // 加载失败，静默返回

    // 获取PPA库中的函数地址
    // GetProcAddress: Windows API，获取DLL导出函数地址

    // 1. 获取初始化函数地址
    FUNC_PPALibInit *_pfuncPpaInit = (FUNC_PPALibInit*)GetProcAddress(_ppaLibHandle, "InitPpaUtil");

    // 2. 获取释放函数地址
    _pfuncPpaRelease = (FUNC_PPALibRelease*)GetProcAddress(_ppaLibHandle, "DeletePpa");

    // 检查函数地址是否有效
    if (!_pfuncPpaInit || !_pfuncPpaRelease)
    {
        // 函数获取失败，清理资源
        FreeLibrary(_ppaLibHandle);  // 卸载DLL
        return;
    }

    // 调用PPA库的初始化函数
    // 参数1：PPACpuAndGroup - CPU事件分组数组
    // 参数2：PPACpuGroupNums - 事件数量（应该是定义在其他地方）
    ppabase = _pfuncPpaInit(PPACpuAndGroup, PPACpuGroupNums);

    if (!ppabase)  // 初始化失败
    {
        FreeLibrary(_ppaLibHandle);
        return;
    }

    // 注册退出清理函数
    // 确保程序退出时自动释放PPA资源
    atexit(_ppaReleaseAtExit);

    // 注意：这里没有释放_ppaLibHandle
    // 因为DLL需要在程序运行时保持加载状态
}

#else /* Linux、Unix、Cygwin等POSIX系统 */
#include <dlfcn.h>  // 动态链接库操作头文件（POSIX）
#include <stdio.h>  // 标准I/O，用于错误输出

// POSIX系统的PPA库名称定义
#if defined(_M_X64) || defined(__x86_64__) || defined(__amd64__)
    // 64位平台
# define PPA_LIB_NAME "libppa64.so"  // Linux共享库通常以.so结尾
#else
    // 32位平台
# define PPA_LIB_NAME "libppa.so"
#endif

// POSIX系统的PPA初始化函数
void initializePPA(void)
{
    // 检查是否已经初始化
    if (ppabase)
    {
        // 调试信息：PPA已经初始化
        printf("PPA: already initialized\n");
        return;
    }

    // 动态加载PPA共享库
    // dlopen: POSIX动态库加载函数
    // RTLD_LAZY: 延迟绑定，只在需要时解析符号
    void *_ppaDllHandle = dlopen(PPA_LIB_NAME, RTLD_LAZY);
    if (!_ppaDllHandle)
    {
        // 加载失败，输出错误信息
        // dlerror()返回错误描述
        printf("PPA: Unable to load %s: %s\n", PPA_LIB_NAME, dlerror());
        return;
    }

    // 获取PPA库中的函数地址
    // dlsym: POSIX动态库符号查找函数

    // 1. 获取初始化函数地址
    FUNC_PPALibInit *_pfuncPpaInit = (FUNC_PPALibInit*)dlsym(_ppaDllHandle, "InitPpaUtil");

    // 2. 获取释放函数地址
    _pfuncPpaRelease = (FUNC_PPALibRelease*)dlsym(_ppaDllHandle, "DeletePpa");

    // 检查函数地址是否有效
    if (!_pfuncPpaInit || !_pfuncPpaRelease)
    {
        printf("PPA: Function bindings failed: %s\n", dlerror());
        dlclose(_ppaDllHandle);  // 关闭共享库
        return;
    }

    // 调用PPA库的初始化函数
    ppabase = _pfuncPpaInit(PPACpuAndGroup, PPACpuGroupNums);

    if (!ppabase)  // 初始化失败
    {
        printf("PPA: Init failed\n");
        dlclose(_ppaDllHandle);
        return;
    }

    // 注册退出清理函数
    atexit(_ppaReleaseAtExit);

    // 注意：这里也没有调用dlclose，因为库需要保持打开状态
}

#endif /* !_WIN32 */

#endif /* defined(ENABLE_PPA) */
