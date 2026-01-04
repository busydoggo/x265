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
#include "slice.h"
#include "level.h"
#include "svt.h"

namespace X265_NS {
/*
 * LevelSpec 结构体：定义 HEVC/H.265 编码标准的等级规格
 * HEVC 标准将编码能力划分为不同等级，每个等级有特定的限制条件
 */
typedef struct
{
    uint32_t maxLumaSamples;           // 最大亮度样本数（单帧最大像素数）
    uint64_t maxLumaSamplesPerSecond;  // 每秒最大亮度样本数（最大像素吞吐率）
    uint32_t maxBitrateMain;           // Main tier 最大码率（kbps）
    uint32_t maxBitrateHigh;           // High tier 最大码率（kbps）
    uint32_t maxCpbSizeMain;           // Main tier 最大码流缓冲区大小（kb）
    uint32_t maxCpbSizeHigh;           // High tier 最大码流缓冲区大小（kb）
    uint32_t minCompressionRatio;      // 最小压缩比（无损编码时为1）
    Level::Name levelEnum;             // 等级枚举值
    const char* name;                  // 等级名称字符串
    int levelIdc;                      // 等级ID（如10,20,21等）
} LevelSpec;

/*
 * HEVC/H.265 标准等级规格表
 * 根据 ITU-T H.265 标准附录 A.4 定义
 * 每个等级对应不同的处理能力要求
 */
LevelSpec levels[] =
{
    // 等级1: 适用于QCIF等低分辨率视频
    { 36864,      552960,         128,      MAX_UINT, 350,     MAX_UINT, 2, Level::LEVEL1,   "1",   10 },
    // 等级2: 适用于CIF等标清视频
    { 122880,     3686400,        1500,     MAX_UINT, 1500,    MAX_UINT, 2, Level::LEVEL2,   "2",   20 },
    // 等级2.1: 过渡等级
    { 245760,     7372800,        3000,     MAX_UINT, 3000,    MAX_UINT, 2, Level::LEVEL2_1, "2.1", 21 },
    // 等级3: 适用于SD视频
    { 552960,     16588800,       6000,     MAX_UINT, 6000,    MAX_UINT, 2, Level::LEVEL3,   "3",   30 },
    // 等级3.1: 适用于480p视频
    { 983040,     33177600,       10000,    MAX_UINT, 10000,   MAX_UINT, 2, Level::LEVEL3_1, "3.1", 31 },
    // 等级4: 适用于720p视频
    { 2228224,    66846720,       12000,    30000,    12000,   30000,    4, Level::LEVEL4,   "4",   40 },
    // 等级4.1: 适用于1080p视频
    { 2228224,    133693440,      20000,    50000,    20000,   50000,    4, Level::LEVEL4_1, "4.1", 41 },
    // 等级5: 适用于4K视频
    { 8912896,    267386880,      25000,    100000,   25000,   100000,   6, Level::LEVEL5,   "5",   50 },
    // 等级5.1: 更高帧率的4K视频
    { 8912896,    534773760,      40000,    160000,   40000,   160000,   8, Level::LEVEL5_1, "5.1", 51 },
    // 等级5.2: 超高帧率4K视频
    { 8912896,    1069547520,     60000,    240000,   60000,   240000,   8, Level::LEVEL5_2, "5.2", 52 },
    // 等级6: 适用于8K视频
    { 35651584,   1069547520,     60000,    240000,   60000,   240000,   8, Level::LEVEL6,   "6",   60 },
    // 等级6.1: 8K@30fps视频
    { 35651584,   2139095040,     120000,   480000,   120000,  480000,   8, Level::LEVEL6_1, "6.1", 61 },
    // 等级6.2: 8K@60fps视频
    { 35651584,   4278190080U,    240000,   800000,   240000,  800000,   6, Level::LEVEL6_2, "6.2", 62 },
    // 等级6.3: 8K@120fps视频
    { 80216064,   4812963840ULL,  320000,   1600000,  240000,  1600000,  6, Level::LEVEL6_3, "6.3", 63 },
    // 等级7: 扩展的8K视频
    { 142606336,  4812963840ULL,  320000,   1600000,  240000,  1600000,  6, Level::LEVEL7,   "7",   70 },
    // 等级7.1: 更高规格的8K视频
    { 142606336,  8556380160ULL,  480000,   3200000,  480000,  3200000,  6, Level::LEVEL7_1, "7.1", 71 },
    // 等级7.2: 超高规格8K视频
    { 142606336,  17112760320ULL, 960000,   6400000,  960000,  6400000,  6, Level::LEVEL7_2, "7.2", 72 },
    // 等级8.5: 无损编码的特殊等级
    { MAX_UINT, MAX_UINT64, MAX_UINT, MAX_UINT, MAX_UINT, MAX_UINT, 1, Level::LEVEL8_5, "8.5", 85 },
};

/*
 * determineLevel: 根据编码参数自动确定所需的解码器等级
 * 功能：分析视频参数（分辨率、帧率、码率等）并匹配到合适的HEVC等级
 * 输入：param - 编码参数，vps - 视频参数集（将填充等级信息）
 */
void determineLevel(const x265_param &param, VPS& vps)
{
    // Video Parameter Set, 设置 profile-tier-level约束标志
    vps.ptl.onePictureOnlyConstraintFlag = param.totalFrames == 1;  // 单帧图像标志
    vps.ptl.intraConstraintFlag = param.keyframeMax <= 1 || vps.ptl.onePictureOnlyConstraintFlag;  // 全I帧约束
    vps.ptl.bitDepthConstraint = param.internalBitDepth;  // 位深度约束
    vps.ptl.chromaFormatConstraint = param.internalCsp;   // 色度格式约束

    /* TODO: 需要实现高吞吐量（HighThroughput）信令，仅适用于全I帧编码 */
    vps.ptl.lowerBitRateConstraintFlag = true;  // 低码率约束标志

    // 设置最大时间子层数
    vps.maxTempSubLayers = !!param.bEnableTemporalSubLayers ? param.bEnableTemporalSubLayers : 1;

    // 根据编码参数确定profile ID
    if (param.internalCsp == X265_CSP_I420 && param.internalBitDepth <= 10)
    {
        /* 可能是HEVC v1 profile，但需要确认 */
        if (param.internalBitDepth <= 8)
        {
            if (vps.ptl.onePictureOnlyConstraintFlag)
                vps.ptl.profileIdc[0] = Profile::MAINSTILLPICTURE;  // 静态图像profile
            else if (vps.ptl.intraConstraintFlag)
                vps.ptl.profileIdc[0] = Profile::MAINREXT;  // Main Intra profile
            else 
                vps.ptl.profileIdc[0] = Profile::MAIN;  // 标准Main profile

#if ENABLE_ALPHA
            // 如果启用alpha通道且有两层可伸缩编码
            if (param.numScalableLayers == 2)
                vps.ptl.profileIdc[1] = Profile::SCALABLEMAIN;  // 可伸缩Main profile
#endif
        }
        else if (param.internalBitDepth <= 10)
        {
            /* 注意：没有10bit静态图像profile */
            if (vps.ptl.intraConstraintFlag)
                vps.ptl.profileIdc[0] = Profile::MAINREXT;  // Main10 Intra profile
            else
                vps.ptl.profileIdc[0] = Profile::MAIN10;  // Main10 profile

#if ENABLE_ALPHA
            if (param.numScalableLayers == 2)
                vps.ptl.profileIdc[1] = Profile::SCALABLEMAIN10;  // 可伸缩Main10 profile
#endif
        }
    }
    else
        vps.ptl.profileIdc[0] = Profile::MAINREXT;  // Range Extensions profile

// 处理多视角编码
#if ENABLE_MULTIVIEW
    if (param.numViews == 2)
        vps.ptl.profileIdc[1] = Profile::MULTIVIEWMAIN;  // 多视角Main profile
#endif

// 处理屏幕内容编码扩展
#if ENABLE_SCC_EXT
    if (param.bEnableSCC)
        vps.ptl.profileIdc[0] = Profile::MAINSCC;  // 屏幕内容编码profile

    /* 确定哪些profile与此流兼容 */
    if (vps.ptl.profileIdc[0] == Profile::MAINSCC)
    {
        vps.ptl.onePictureOnlyConstraintFlag = false;
        vps.ptl.intraConstraintFlag = param.keyframeMax <= 1 || vps.ptl.onePictureOnlyConstraintFlag;
    }
#endif

    // 初始化profile兼容性标志
    memset(vps.ptl.profileCompatibilityFlag, 0, sizeof(vps.ptl.profileCompatibilityFlag));
    vps.ptl.profileCompatibilityFlag[vps.ptl.profileIdc[0]] = true;  // 设置当前profile为兼容

    // 设置profile间的兼容性关系
    if (vps.ptl.profileIdc[0] == Profile::MAIN10 && param.internalBitDepth == 8)
        vps.ptl.profileCompatibilityFlag[Profile::MAIN] = true;  // Main10兼容Main（8bit时）
    else if (vps.ptl.profileIdc[0] == Profile::MAIN)
        vps.ptl.profileCompatibilityFlag[Profile::MAIN10] = true;  // Main兼容Main10
    else if (vps.ptl.profileIdc[0] == Profile::MAINSTILLPICTURE)
    {
        vps.ptl.profileCompatibilityFlag[Profile::MAIN] = true;    // 静态图像兼容Main
        vps.ptl.profileCompatibilityFlag[Profile::MAIN10] = true;  // 静态图像兼容Main10
    }
    else if (vps.ptl.profileIdc[0] == Profile::MAINREXT)
        vps.ptl.profileCompatibilityFlag[Profile::MAINREXT] = true;  // RExt自兼容
#if ENABLE_SCC_EXT
    else if (vps.ptl.profileIdc[0] == Profile::MAINSCC)
        vps.ptl.profileCompatibilityFlag[Profile::MAINSCC] = true;  // SCC自兼容
#endif

    // 计算视频参数
    uint32_t lumaSamples = param.sourceWidth * param.sourceHeight;  // 总亮度样本数
    uint64_t samplesPerSec = (uint64_t)(lumaSamples * ((double)param.fpsNum / param.fpsDenom));  // 每秒样本数
    uint32_t bitrate = param.rc.vbvMaxBitrate ? param.rc.vbvMaxBitrate : param.rc.bitrate;  // 使用的码率

    // 最大解码图像缓冲区大小（SCC扩展有不同值）
    const uint32_t MaxDpbPicBuf = param.bEnableSCC ? 7 : 6;
    vps.ptl.levelIdc = Level::NONE;  // 初始化为无等级
    vps.ptl.tierFlag = Level::MAIN;  // 默认使用Main tier

    const size_t NumLevels = sizeof(levels) / sizeof(levels[0]);  // 等级总数
    uint32_t i;

    // 处理无损编码情况
    if (param.bLossless)
    {
        i = NumLevels - 1;  // 使用最高等级（8.5）
        vps.ptl.minCrForLevel = 1;           // 最小压缩比为1（无损）
        vps.ptl.maxLumaSrForLevel = MAX_UINT64;  // 最大样本率无限制
        vps.ptl.levelIdc = Level::LEVEL8_5;  // 设置为8.5等级
        vps.ptl.tierFlag = Level::MAIN;      // Main tier
    }
    else if (param.uhdBluray)  // 处理UHD蓝光编码
    {
        i = 8;  // 固定使用等级5
        vps.ptl.levelIdc = levels[i].levelEnum;          // 设置等级
        vps.ptl.tierFlag = Level::HIGH;                  // 使用High tier
        vps.ptl.minCrForLevel = levels[i].minCompressionRatio;      // 最小压缩比
        vps.ptl.maxLumaSrForLevel = levels[i].maxLumaSamplesPerSecond;  // 最大样本率
    }
    else  // 普通编码情况：遍历所有等级找到匹配的
    {
        for (i = 0; i < NumLevels; i++)
        {
            // 检查各项参数是否符合当前等级限制
            if (lumaSamples > levels[i].maxLumaSamples)  // 检查分辨率
                continue;
            else if (samplesPerSec > levels[i].maxLumaSamplesPerSecond)  // 检查帧率
                continue;
            else if (bitrate > levels[i].maxBitrateMain && levels[i].maxBitrateHigh == MAX_UINT)  // 检查Main tier码率
                continue;
            else if (bitrate > levels[i].maxBitrateHigh)  // 检查High tier码率
                continue;
            else if (param.sourceWidth > sqrt(levels[i].maxLumaSamples * 8.0f))  // 检查宽度限制
                continue;
            else if (param.sourceHeight > sqrt(levels[i].maxLumaSamples * 8.0f))  // 检查高度限制
                continue;
            else if (param.levelIdc && param.levelIdc != levels[i].levelIdc)  // 检查用户指定等级
                continue;

            // 计算最大解码图像缓冲区大小
            uint32_t maxDpbSize = MaxDpbPicBuf;
            if (lumaSamples <= (levels[i].maxLumaSamples >> 2))  // 分辨率<=1/4最大
                maxDpbSize = X265_MIN(4 * MaxDpbPicBuf, 16);
            else if (lumaSamples <= (levels[i].maxLumaSamples >> 1))  // 分辨率<=1/2最大
                maxDpbSize = X265_MIN(2 * MaxDpbPicBuf, 16);
            else if (lumaSamples <= ((3 * levels[i].maxLumaSamples) >> 2))  // 分辨率<=3/4最大
                maxDpbSize = X265_MIN((4 * MaxDpbPicBuf) / 3, 16);

            /* 最高时间层的最大解码图像缓冲区大小应小于等于MaxDpbSize */
            if (vps.maxDecPicBuffering[vps.maxTempSubLayers - 1] > maxDpbSize)
                continue;

            /* 对于等级5及以上，CTU大小应为32或64 */
            if (levels[i].levelEnum >= Level::LEVEL5 && param.maxCUSize < 32)
            {
                x265_log(&param, X265_LOG_WARNING, "level %s detected, but CTU size 16 is non-compliant\n", levels[i].name);
                vps.ptl.profileIdc[0] = Profile::NONE;
                vps.ptl.levelIdc = Level::NONE;
                vps.ptl.tierFlag = Level::MAIN;
                x265_log(&param, X265_LOG_INFO, "NONE profile, Level-NONE (Main tier)\n");
                return;
            }

            /* NumPocTotalCurr应小于等于8 */
            int numPocTotalCurr = param.maxNumReferences + vps.numReorderPics[vps.maxTempSubLayers - 1];
            if (numPocTotalCurr > 10)  // 注意：实际标准限制是8，这里放宽到10
            {
                x265_log(&param, X265_LOG_WARNING, "level %s detected, but NumPocTotalCurr (total references) is non-compliant\n", levels[i].name);
                vps.ptl.profileIdc[0] = Profile::NONE;
                vps.ptl.levelIdc = Level::NONE;
                vps.ptl.tierFlag = Level::MAIN;
                x265_log(&param, X265_LOG_INFO, "NONE profile, Level-NONE (Main tier)\n");
                return;
            }

// 检查是否需要使用High tier
#define CHECK_RANGE(value, main, high) (high != MAX_UINT && value > main && value <= high)

            if (CHECK_RANGE(bitrate, levels[i].maxBitrateMain, levels[i].maxBitrateHigh) ||
                CHECK_RANGE((uint32_t)param.rc.vbvBufferSize, levels[i].maxCpbSizeMain, levels[i].maxCpbSizeHigh))
            {
                /* 码率或缓冲区大小超出Main tier范围但在High tier范围内 */
                if (param.bHighTier)  // 如果用户允许High tier
                    vps.ptl.tierFlag = Level::HIGH;  // 使用High tier
                else
                    continue;  // 否则尝试下一等级
            }
            else
                vps.ptl.tierFlag = Level::MAIN;  // 使用Main tier
#undef CHECK_RANGE

            // 设置匹配的等级参数
            vps.ptl.levelIdc = levels[i].levelEnum;
            vps.ptl.minCrForLevel = levels[i].minCompressionRatio;
            vps.ptl.maxLumaSrForLevel = levels[i].maxLumaSamplesPerSecond;
            break;  // 找到匹配等级，退出循环
        }
    }

    // Profile名称映射表
    static const char* profiles[] = { "None", "Main", "Main 10", "Main Still Picture", "RExt", "", "", "", "", "Main Scc" };
    static const char *tiers[]    = { "Main", "High" };  // Tier名称

    char profbuf[64];  // Profile字符串缓冲区
    strcpy(profbuf, profiles[vps.ptl.profileIdc[0]]);  // 复制基础profile名称

    bool bStillPicture = false;  // 静态图像标志

    // 处理RExt profile的详细命名
    if (vps.ptl.profileIdc[0] == Profile::MAINREXT)
    {
        if (vps.ptl.bitDepthConstraint > 12 && vps.ptl.intraConstraintFlag)
        {
            if (vps.ptl.onePictureOnlyConstraintFlag)  // 静态图像
            {
                strcpy(profbuf, "Main 4:4:4 16 Still Picture");
                bStillPicture = true;
            }
            else
                strcpy(profbuf, "Main 4:4:4 16");
        }
        else if (param.internalCsp == X265_CSP_I420)  // 4:2:0格式
        {
            X265_CHECK(vps.ptl.intraConstraintFlag || vps.ptl.bitDepthConstraint > 10, "rext fail\n");
            if (vps.ptl.bitDepthConstraint <= 8)
                strcpy(profbuf, "Main");
            else if (vps.ptl.bitDepthConstraint <= 10)
                strcpy(profbuf, "Main 10");
            else if (vps.ptl.bitDepthConstraint <= 12)
                strcpy(profbuf, "Main 12");
        }
        else if (param.internalCsp == X265_CSP_I422)  // 4:2:2格式
        {
            /* 没有Main 4:2:2 profile，所以必须标记为Main10 4:2:2 */
            if (param.internalBitDepth <= 10)
                strcpy(profbuf, "Main 4:2:2 10");
            else if (vps.ptl.bitDepthConstraint <= 12)
                strcpy(profbuf, "Main 4:2:2 12");
        }
        else if (param.internalCsp == X265_CSP_I444)  // 4:4:4格式
        {
            if (vps.ptl.bitDepthConstraint <= 8)
            {
                if (vps.ptl.onePictureOnlyConstraintFlag)  // 静态图像
                {
                    strcpy(profbuf, "Main 4:4:4 Still Picture");
                    bStillPicture = true;
                }
                else
                    strcpy(profbuf, "Main 4:4:4");
            }
            else if (vps.ptl.bitDepthConstraint <= 10)
                strcpy(profbuf, "Main 4:4:4 10");
            else if (vps.ptl.bitDepthConstraint <= 12)
                strcpy(profbuf, "Main 4:4:4 12");
        }
        else
            strcpy(profbuf, "Unknown");

        if (vps.ptl.intraConstraintFlag && !bStillPicture)  // 全I帧编码但不是静态图像
            strcat(profbuf, " Intra");
    }

// 处理SCC profile的详细命名
#if ENABLE_SCC_EXT
    if (vps.ptl.profileIdc[0] == Profile::MAINSCC)
    {
        if (param.internalCsp == X265_CSP_I420)  // 4:2:0格式
        {
            if (vps.ptl.bitDepthConstraint <= 8)
                strcpy(profbuf, "Main Scc");
            else if (vps.ptl.bitDepthConstraint <= 10)
                strcpy(profbuf, "Main 10 Scc");
        }
        else if (param.internalCsp == X265_CSP_I444)  // 4:4:4格式
        {
            if (vps.ptl.bitDepthConstraint <= 8)
                strcpy(profbuf, "Main 4:4:4 Scc");
            else if (vps.ptl.bitDepthConstraint <= 10)
                strcpy(profbuf, "Main 4:4:4 10 Scc");
        }
    }
#endif

    // 输出profile、level和tier信息
    x265_log(&param, X265_LOG_INFO, "%s profile, Level-%s (%s tier)\n",
             profbuf, levels[i].name, tiers[vps.ptl.tierFlag]);
}

/* 
 * enforceLevel: 强制执行指定的解码器等级要求
 * 功能：确保视频可以被指定等级的解码器解码，必要时降低参数
 * 输入：param - 编码参数（可能会被修改），vps - 视频参数集
 * 输出：bool - 成功返回true，失败返回false
 */
bool enforceLevel(x265_param& param, VPS& vps)
{
    // 设置最大时间子层数
    vps.maxTempSubLayers = !!param.bEnableTemporalSubLayers ? param.bEnableTemporalSubLayers : 1;

    // 为每个时间子层设置重排序图片数和最大解码图片缓冲区
    for (uint32_t i = 0; i < vps.maxTempSubLayers; i++)
    {
        // 计算重排序图片数
        vps.numReorderPics[i] = (i == 0) ? ((param.bBPyramid && param.bframes > 1) ? 2 : !!param.bframes) : i;
        // 计算最大解码图片缓冲区大小
        vps.maxDecPicBuffering[i] = X265_MIN(MAX_NUM_REF, X265_MAX(vps.numReorderPics[i] + 2, (uint32_t)param.maxNumReferences) + 1) + !!param.bEnableSCC;
    }

    // 如果启用了时间子层，需要确保各层参数的一致性
    if (!!param.bEnableTemporalSubLayers)
    {
        for (int i = 0; i < MAX_T_LAYERS - 1; i++)
        {
            // 较低层不能比较高层有更高的重排序图片数
            if (vps.numReorderPics[i + 1] < vps.numReorderPics[i])
            {
                vps.numReorderPics[i + 1] = vps.numReorderPics[i];
            }
            // 重排序图片数应在有效范围内
            if (vps.numReorderPics[i] > vps.maxDecPicBuffering[i] - 1)
            {
                vps.maxDecPicBuffering[i] = vps.numReorderPics[i] + 1;
            }
            // 较低层不能比较高层有更大的解码图片缓冲区
            if (vps.maxDecPicBuffering[i + 1] < vps.maxDecPicBuffering[i])
            {
                vps.maxDecPicBuffering[i + 1] = vps.maxDecPicBuffering[i];
            }
        }

        // 最高层的重排序图片数应在有效范围内
        if (vps.numReorderPics[MAX_T_LAYERS - 1] > vps.maxDecPicBuffering[MAX_T_LAYERS - 1] - 1)
        {
            vps.maxDecPicBuffering[MAX_T_LAYERS - 1] = vps.numReorderPics[MAX_T_LAYERS - 1] + 1;
        }
    }

    /* 用户未指定等级，仅从配置自动检测 */
    if (param.levelIdc <= 0)
        return true;

    // 查找用户指定的等级
    uint32_t level = 0;
    while (levels[level].levelIdc != param.levelIdc && level + 1 < sizeof(levels) / sizeof(levels[0]))
        level++;

    // 检查等级是否存在
    if (levels[level].levelIdc != param.levelIdc)
    {
        x265_log(&param, X265_LOG_ERROR, "specified level %d does not exist\n", param.levelIdc);
        return false;
    }

    LevelSpec& l = levels[level];  // 获取等级规格引用

    // 检查是否允许High tier（该等级支持且用户未禁用）
    bool allowHighTier = l.maxBitrateHigh < MAX_UINT && param.bHighTier;

    // 计算视频参数
    uint32_t lumaSamples = param.sourceWidth * param.sourceHeight;  // 总亮度样本数
    uint64_t samplesPerSec = (uint64_t)(lumaSamples * ((double)param.fpsNum / param.fpsDenom));  // 每秒样本数
    bool ok = true;

    // 检查分辨率是否符合等级要求
    if (lumaSamples > l.maxLumaSamples)
        ok = false;
    else if (param.sourceWidth > sqrt(l.maxLumaSamples * 8.0f))  // 检查宽度
        ok = false;
    else if (param.sourceHeight > sqrt(l.maxLumaSamples * 8.0f))  // 检查高度
        ok = false;

    if (!ok)  // 分辨率超出范围
    {
        x265_log(&param, X265_LOG_ERROR, "picture dimensions are out of range for specified level\n");
        return false;
    }
    else if (samplesPerSec > l.maxLumaSamplesPerSecond)  // 帧率超出范围
    {
        x265_log(&param, X265_LOG_ERROR, "frame rate is out of range for specified level\n");
        return false;
    }

    /* 仅当指定参数超出该等级的最大限制时，才触发码率、VBV缓冲区大小、参考帧数的调整 */

    // 调整VBV最大码率
    if ((uint32_t)param.rc.vbvMaxBitrate > (allowHighTier ? l.maxBitrateHigh : l.maxBitrateMain))
    {
        param.rc.vbvMaxBitrate = allowHighTier ? l.maxBitrateHigh : l.maxBitrateMain;
        x265_log(&param, X265_LOG_WARNING, "lowering VBV max bitrate to %dKbps\n", param.rc.vbvMaxBitrate);
    }

    // 调整VBV缓冲区大小
    if ((uint32_t)param.rc.vbvBufferSize > (allowHighTier ? l.maxCpbSizeHigh : l.maxCpbSizeMain))
    {
        param.rc.vbvBufferSize = allowHighTier ? l.maxCpbSizeHigh : l.maxCpbSizeMain;
        x265_log(&param, X265_LOG_WARNING, "lowering VBV buffer size to %dKb\n", param.rc.vbvBufferSize);
    }

    // 根据码率控制模式进行调整
    switch (param.rc.rateControlMode)
    {
    case X265_RC_ABR:  // 平均码率控制
        if ((uint32_t)param.rc.bitrate > (allowHighTier ? l.maxBitrateHigh : l.maxBitrateMain))
        {
            param.rc.bitrate =  allowHighTier ? l.maxBitrateHigh : l.maxBitrateMain;
            x265_log(&param, X265_LOG_WARNING, "lowering target bitrate to High tier limit of %dKbps\n", param.rc.bitrate);
        }
        break;

    case X265_RC_CQP:  // 恒定QP控制
        x265_log(&param, X265_LOG_ERROR, "Constant QP is inconsistent with specifying a decoder level, no bitrate guarantee is possible.\n");
        return false;  // CQP无法保证码率，与指定等级矛盾

    case X265_RC_CRF:  // 恒定码率因子控制
        if (!param.rc.vbvBufferSize || !param.rc.vbvMaxBitrate)
        {
            // CRF模式下需要启用VBV来保证等级要求
            if (!param.rc.vbvMaxBitrate)
                param.rc.vbvMaxBitrate = allowHighTier ? l.maxBitrateHigh : l.maxBitrateMain;
            if (!param.rc.vbvBufferSize)
                param.rc.vbvBufferSize = allowHighTier ? l.maxCpbSizeHigh : l.maxCpbSizeMain;
            x265_log(&param, X265_LOG_WARNING, "Specifying a decoder level with constant rate factor rate-control requires\n");
            x265_log(&param, X265_LOG_WARNING, "enabling VBV with vbv-bufsize=%dkb vbv-maxrate=%dkbps. VBV outputs are non-deterministic!\n",
                     param.rc.vbvBufferSize, param.rc.vbvMaxBitrate);
        }
        break;

    default:
        x265_log(&param, X265_LOG_ERROR, "Unknown rate control mode is inconsistent with specifying a decoder level\n");
        return false;
    }

    /* 最高时间层的最大解码图片缓冲区大小应小于等于MaxDpbSize */
    const uint32_t MaxDpbPicBuf = param.bEnableSCC ? 7 : 6;  // SCC扩展有不同值
    uint32_t maxDpbSize = MaxDpbPicBuf;

    // 根据分辨率调整最大解码图片缓冲区大小（UHD蓝光除外）
    if (!param.uhdBluray)
    {
        if (lumaSamples <= (l.maxLumaSamples >> 2))  // 分辨率<=1/4最大
            maxDpbSize = X265_MIN(4 * MaxDpbPicBuf, 16);
        else if (lumaSamples <= (l.maxLumaSamples >> 1))  // 分辨率<=1/2最大
            maxDpbSize = X265_MIN(2 * MaxDpbPicBuf, 16);
        else if (lumaSamples <= ((3 * l.maxLumaSamples) >> 2))  // 分辨率<=3/4最大
            maxDpbSize = X265_MIN((4 * MaxDpbPicBuf) / 3, 16);
    }

    // 调整最大参考帧数以满足解码图片缓冲区要求
    int savedRefCount = param.maxNumReferences;  // 保存原始值
    while (vps.maxDecPicBuffering[vps.maxTempSubLayers - 1] > maxDpbSize && param.maxNumReferences > 1)
    {
        param.maxNumReferences--;  // 减少参考帧数
        // 重新计算最大解码图片缓冲区
        vps.maxDecPicBuffering[vps.maxTempSubLayers - 1] = X265_MIN(MAX_NUM_REF, X265_MAX(vps.numReorderPics[vps.maxTempSubLayers - 1] + 1, (uint32_t)param.maxNumReferences) + 1 + !!param.bEnableSCC);
    }

    if (param.maxNumReferences != savedRefCount)  // 如果有调整
        x265_log(&param, X265_LOG_WARNING, "Lowering max references to %d to meet level requirement\n", param.maxNumReferences);

    /* 对于等级5及以上，CTU大小应为32或64 */
    if (param.levelIdc >= 50 && param.maxCUSize < 32)
    {
        param.maxCUSize = 32;  // 提高CTU大小
        x265_log(&param, X265_LOG_WARNING, "Levels 5.0 and above require a maximum CTU size of at least 32, using --ctu 32\n");
    }

    /* NumPocTotalCurr应小于等于8 */
    int numPocTotalCurr = param.maxNumReferences + !!param.bframes;
    if (numPocTotalCurr > 8)
    {
        param.maxNumReferences = 8 - !!param.bframes;  // 调整参考帧数
        x265_log(&param, X265_LOG_WARNING, "Lowering max references to %d to meet numPocTotalCurr requirement\n", param.maxNumReferences);
    }

    return true;  // 所有调整成功
}
}

// 导出C API
#if EXPORT_C_API

/* 这些函数作为C函数导出（默认） */
using namespace X265_NS;
extern "C" {

#else

/* 这些函数存在于私有命名空间中（多库） */
namespace X265_NS {

#endif

/*
 * x265_param_apply_profile: 应用指定的profile到编码参数
 * 功能：根据profile名称设置相应的编码参数约束
 * 输入：param - 编码参数，profile - profile名称字符串
 * 输出：int - 成功返回0，失败返回-1
 */
int x265_param_apply_profile(x265_param *param, const char *profile)
{
    if (!param || !profile)  // 参数检查
        return 0;

// 处理SVT-HEVC编码器
#ifdef SVT_HEVC
    if (param->bEnableSvtHevc)
    {
        EB_H265_ENC_CONFIGURATION* svtParam = (EB_H265_ENC_CONFIGURATION*)param->svtHevcParam;
        if (!strcmp(profile, "main"))    svtParam->profile = 1;      // Main profile
        else if (!strcmp(profile, "main10"))    svtParam->profile = 2;  // Main10 profile
        else
        {
            x265_log(param, X265_LOG_ERROR, "SVT-HEVC encoder: Unsupported profile %s \n", profile);
            return -1;  // 不支持的profile
        }
        return 0;
    }
#endif

    /* 检查profile的位深要求是否超过内部位深 */
    bool bInvalidDepth = false;

// 检查8位profile
#if X265_DEPTH > 8
    if (!strcmp(profile, "main") || !strcmp(profile, "mainstillpicture") || !strcmp(profile, "msp") ||
        !strcmp(profile, "main444-8") || !strcmp(profile, "main-intra") ||
        !strcmp(profile, "main444-intra") || !strcmp(profile, "main444-stillpicture"))
        bInvalidDepth = true;  // 内部位深高于8位，不支持8位profile
#endif

// 检查10位profile
#if X265_DEPTH > 10
    if (!strcmp(profile, "main10") || !strcmp(profile, "main422-10") || !strcmp(profile, "main444-10") ||
        !strcmp(profile, "main10-intra") || !strcmp(profile, "main422-10-intra") || !strcmp(profile, "main444-10-intra"))
        bInvalidDepth = true;  // 内部位深高于10位，不支持10位profile
#endif

// 检查12位profile
#if X265_DEPTH > 12
    if (!strcmp(profile, "main12") || !strcmp(profile, "main422-12") || !strcmp(profile, "main444-12") ||
        !strcmp(profile, "main12-intra") || !strcmp(profile, "main422-12-intra") || !strcmp(profile, "main444-12-intra"))
        bInvalidDepth = true;  // 内部位深高于12位，不支持12位profile
#endif

    if (bInvalidDepth)  // 位深不匹配
    {
        x265_log(param, X265_LOG_ERROR, "%s profile not supported, internal bit depth %d.\n", profile, X265_DEPTH);
        return -1;
    }

    size_t l = strlen(profile);  // profile名称长度
    // 检查是否为Intra profile（名称以"-intra"结尾或是静态图像profile）
    bool bBoolIntra = (l > 6 && !strcmp(profile + l - 6, "-intra")) ||
                      !strcmp(profile, "mainstillpicture") || !strcmp(profile, "msp");

    if (bBoolIntra)  // 如果是Intra profile
    {
        /* 如果param->totalFrames为1，可能会被检测为静态图像 */
        param->keyframeMax = 1;  // 设置关键帧最大间隔为1（全I帧）
    }

    /* 检查输入颜色空间是否被profile支持 */

    // 检查4:2:0格式的profile
    if (!strcmp(profile, "main") || !strcmp(profile, "main-intra") ||
        !strcmp(profile, "main10") || !strcmp(profile, "main10-intra") ||
        !strcmp(profile, "main12") || !strcmp(profile, "main12-intra") ||
        !strcmp(profile, "mainstillpicture") || !strcmp(profile, "msp") ||
        !strcmp(profile, "main-scc") || !strcmp(profile, "main10-scc"))
    {
        if (param->internalCsp != X265_CSP_I420)  // 要求4:2:0格式
        {
            x265_log(param, X265_LOG_ERROR, "%s profile not compatible with %s input chroma subsampling.\n",
                     profile, x265_source_csp_names[param->internalCsp]);
            return -1;
        }
    }
    // 检查4:2:2格式的profile
    else if (!strcmp(profile, "main422-10") || !strcmp(profile, "main422-10-intra") ||
             !strcmp(profile, "main422-12") || !strcmp(profile, "main422-12-intra"))
    {
        if (param->internalCsp != X265_CSP_I420 && param->internalCsp != X265_CSP_I422)  // 要求4:2:0或4:2:2格式
        {
            x265_log(param, X265_LOG_ERROR, "%s profile not compatible with %s input chroma subsampling.\n",
                     profile, x265_source_csp_names[param->internalCsp]);
            return -1;
        }
    }
    // 检查4:4:4格式的profile（允许所有颜色空间）
    else if (!strcmp(profile, "main444-8") ||
             !strcmp(profile, "main444-intra") || !strcmp(profile, "main444-stillpicture") ||
             !strcmp(profile, "main444-10") || !strcmp(profile, "main444-10-intra") ||
             !strcmp(profile, "main444-12") || !strcmp(profile, "main444-12-intra") ||
             !strcmp(profile, "main444-16-intra") || !strcmp(profile, "main444-16-stillpicture") ||
             !strcmp(profile, "main444-scc") || !strcmp(profile, "main444-10-scc"))
    {
        /* 允许任何颜色空间 */
    }
    else  // 未知profile
    {
        x265_log(param, X265_LOG_ERROR, "unknown profile <%s>\n", profile);
        return -1;
    }

    return 0;  // 成功
}
}  // 结束extern "C"或命名空间