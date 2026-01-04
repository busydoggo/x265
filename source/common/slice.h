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

#ifndef X265_SLICE_H
#define X265_SLICE_H

#include "common.h"

namespace X265_NS {
// private namespace

class Frame;
class PicList;
class PicYuv;
class MotionReference;

enum SliceType
{
    B_SLICE,
    P_SLICE,
    I_SLICE
};

struct RPS
{
    int  numberOfPictures;
    int  numberOfNegativePictures;
    int  numberOfPositivePictures;

    int  poc[MAX_NUM_REF_PICS];
    int  deltaPOC[MAX_NUM_REF_PICS];
    bool bUsed[MAX_NUM_REF_PICS];

    RPS()
        : numberOfPictures(0)
        , numberOfNegativePictures(0)
        , numberOfPositivePictures(0)
    {
        memset(deltaPOC, 0, sizeof(deltaPOC));
        memset(poc, 0, sizeof(poc));
        memset(bUsed, 0, sizeof(bUsed));
    }

    void sortDeltaPOC();
};

namespace Profile {
    enum Name
    {
        NONE = 0,
        MAIN = 1,
        MAIN10 = 2,
        MAINSTILLPICTURE = 3,
        MAINREXT = 4,
        HIGHTHROUGHPUTREXT = 5,
        MULTIVIEWMAIN = 6,
        SCALABLEMAIN = 7,
        SCALABLEMAIN10 = 8,
        MAINSCC = 9
    };
}

namespace Level {
    enum Tier
    {
        MAIN = 0,
        HIGH = 1,
    };

    // HEVC/H.265 标准等级规格表
    enum Name
    {
        NONE = 0,
        LEVEL1 = 30,
        LEVEL2 = 60,
        LEVEL2_1 = 63,
        LEVEL3 = 90,
        LEVEL3_1 = 93,
        LEVEL4 = 120,
        LEVEL4_1 = 123,
        LEVEL5 = 150,
        LEVEL5_1 = 153,
        LEVEL5_2 = 156,
        LEVEL6 = 180,
        LEVEL6_1 = 183,
        LEVEL6_2 = 186,
        LEVEL6_3 = 189,
        LEVEL7 = 210,
        LEVEL7_1 = 213,
        LEVEL7_2 = 216,
        LEVEL8_5 = 255,
    };
}

struct ProfileTierLevel
{
    int      profileIdc[MAX_LAYERS];
    int      levelIdc;
    uint32_t minCrForLevel;
    uint64_t maxLumaSrForLevel;
    uint32_t bitDepthConstraint;
    int      chromaFormatConstraint;
    bool     tierFlag;
    bool     progressiveSourceFlag;
    bool     interlacedSourceFlag;
    bool     nonPackedConstraintFlag;
    bool     frameOnlyConstraintFlag;
    bool     profileCompatibilityFlag[32];
    bool     intraConstraintFlag;
    bool     onePictureOnlyConstraintFlag;
    bool     lowerBitRateConstraintFlag;
};

struct HRDInfo
{
    uint32_t bitRateScale;
    uint32_t cpbSizeScale;
    uint32_t initialCpbRemovalDelayLength;
    uint32_t cpbRemovalDelayLength;
    uint32_t dpbOutputDelayLength;
    uint32_t bitRateValue;
    uint32_t cpbSizeValue;
    bool     cbrFlag;

    HRDInfo()
        : bitRateScale(0)
        , cpbSizeScale(0)
        , initialCpbRemovalDelayLength(1)
        , cpbRemovalDelayLength(1)
        , dpbOutputDelayLength(1)
        , cbrFlag(false)
    {
    }
};

struct TimingInfo
{
    uint32_t numUnitsInTick;
    uint32_t timeScale;
};

/**
 * VPS - Video Parameter Set (视频参数集)
 * 作用：包含整个视频序列的参数，适用于所有层、子层和图像
 * 在HEVC/H.265标准中，VPS是一个重要的语法结构，描述视频的多层特性
 */
struct VPS
{
    // HRD - Hypothetical Reference Decoder (假设参考解码器) 信息
    // 用于定义解码器的缓冲模型和时序要求
    HRDInfo          hrdParameters;
    // PTL - Profile, Tier, Level (档次、层、等级) 信息
    // 描述视频流的编码档次、层级和等级限制
    ProfileTierLevel ptl;

    // 最大时间子层数 (Maximum Temporal Sub-layers)
    // 表示视频的时间可伸缩性层数，范围1-7
    uint32_t         maxTempSubLayers;

    // 重排序图像数量 (Number of Reordered Pictures)
    // 对于每个时间子层，解码过程中允许重排序的图像最大数量
    uint32_t         numReorderPics[MAX_T_LAYERS];

    // 最大解码图像缓冲区大小 (Maximum Decoded Picture Buffer)
    // 对于每个时间子层，解码器需要缓冲的图像最大数量
    uint32_t         maxDecPicBuffering[MAX_T_LAYERS];

    // 最大延迟增加量 (Maximum Latency Increase)
    // 对于每个时间子层，相对于最低子层的最大延迟增加
    uint32_t         maxLatencyIncrease[MAX_T_LAYERS];

    // 层数 (Number of Layers)
    // 视频中的总编码层数，用于可伸缩视频编码
    int              m_numLayers;

    // 视图数 (Number of Views)
    // 用于多视图/立体视频编码，表示不同的视角数量
    int              m_numViews;

    // VPS扩展标志 (VPS Extension Flag)
    // 指示是否存在VPS扩展数据
    bool             vps_extension_flag;

// 条件编译：当启用ALPHA通道或多视图功能时
#if (ENABLE_ALPHA || ENABLE_MULTIVIEW)
    // 分割标志 (Splitting Flag)
    // 指示层是否可以被分割
    bool             splitting_flag;

    // 可伸缩性掩码 (Scalability Mask)
    // 位掩码，标识支持的可伸缩性类型
    // MAX_VPS_NUM_SCALABILITY_TYPES = 16 (最大可伸缩性类型数)
    int              m_scalabilityMask[MAX_VPS_NUM_SCALABILITY_TYPES];

    // 可伸缩性类型数量 (Scalability Types Count)
    // 实际使用的可伸缩性类型数量
    int              scalabilityTypes;

    // 维度ID长度 (Dimension ID Length)
    // 每个可伸缩性类型的维度标识符长度（比特数）
    uint8_t          m_dimensionIdLen[MAX_VPS_NUM_SCALABILITY_TYPES];

    // 维度标识符 (Dimension ID)
    // [层索引][可伸缩性类型索引]
    // MAX_VPS_LAYER_ID_PLUS1 = 65 (最大层ID+1)
    uint8_t          m_dimensionId[MAX_VPS_LAYER_ID_PLUS1][MAX_VPS_NUM_SCALABILITY_TYPES];

    // NAL单元头层ID存在标志 (NAL Unit Header Layer ID Present Flag)
    // 指示NAL单元头中是否包含层ID
    bool             m_nuhLayerIdPresentFlag;

    // NAL单元头中的层ID (Layer ID in NAL Unit Header)
    // 每个层在NAL单元头中的标识符
    uint8_t          m_layerIdInNuh[MAX_VPS_LAYER_ID_PLUS1];

    // VPS中的层ID (Layer ID in VPS)
    // 每个层在VPS中的内部标识符
    uint8_t          m_layerIdInVps[MAX_VPS_LAYER_ID_PLUS1];

    // 视图ID长度 (View ID Length)
    // 视图标识符的比特长度
    int              m_viewIdLen;

    // VPS层集数量减1 (VPS Number of Layer Sets Minus 1)
    // 层集总数减1，层集是一组可解码层
    int              m_vpsNumLayerSetsMinus1;

    // ID列表中的层数 (Number of Layers in ID List)
    // 每个层集中包含的层数量
    int              m_numLayersInIdList[1023];
#endif

// 条件编译：当启用多视图功能时
#if ENABLE_MULTIVIEW
    // 层ID包含标志 (Layer ID Included Flag)
    // 指示特定层是否包含在层集中
    // 这是一个二维数组的简化表示，实际应为 m_layerIdIncludedFlag[层集索引][层索引]
    int              m_layerIdIncludedFlag;
#endif
};

struct Window
{
    int  leftOffset;
    int  rightOffset;
    int  topOffset;
    int  bottomOffset;
    bool bEnabled;

    Window()
    {
        bEnabled = false;
    }
};

struct VUI
{
    int        aspectRatioIdc;
    int        sarWidth;
    int        sarHeight;
    int        videoFormat;
    int        colourPrimaries;
    int        transferCharacteristics;
    int        matrixCoefficients;
    int        chromaSampleLocTypeTopField;
    int        chromaSampleLocTypeBottomField;

    bool       aspectRatioInfoPresentFlag;
    bool       overscanInfoPresentFlag;
    bool       overscanAppropriateFlag;
    bool       videoSignalTypePresentFlag;
    bool       videoFullRangeFlag;
    bool       colourDescriptionPresentFlag;
    bool       chromaLocInfoPresentFlag;
    bool       frameFieldInfoPresentFlag;
    bool       fieldSeqFlag;
    bool       hrdParametersPresentFlag;

    HRDInfo    hrdParameters;
    Window     defaultDisplayWindow;
    TimingInfo timingInfo;
};

struct SPS
{
    /* cached PicYuv offset arrays, shared by all instances of
     * PicYuv created by this encoder */
    intptr_t* cuOffsetY;
    intptr_t* cuOffsetC;
    intptr_t* buOffsetY;
    intptr_t* buOffsetC;

    int      chromaFormatIdc;        // use param
    uint32_t picWidthInLumaSamples;  // use param
    uint32_t picHeightInLumaSamples; // use param

    uint32_t numCuInWidth;
    uint32_t numCuInHeight;
    uint32_t numCUsInFrame;
    uint32_t numPartitions;
    uint32_t numPartInCUSize;

    int      log2MinCodingBlockSize;
    int      log2DiffMaxMinCodingBlockSize;
    int      log2MaxPocLsb;

    uint32_t quadtreeTULog2MaxSize;
    uint32_t quadtreeTULog2MinSize;

    uint32_t quadtreeTUMaxDepthInter; // use param
    uint32_t quadtreeTUMaxDepthIntra; // use param

    uint32_t maxAMPDepth;

    uint32_t maxTempSubLayers;   // max number of Temporal Sub layers
    uint32_t maxDecPicBuffering[MAX_T_LAYERS]; // these are dups of VPS values
    uint32_t maxLatencyIncrease[MAX_T_LAYERS];
    int      numReorderPics[MAX_T_LAYERS];

    RPS      spsrps[MAX_NUM_SHORT_TERM_RPS];
    int      spsrpsNum;
    int      numGOPBegin;

    bool     bUseSAO; // use param
    bool     bUseAMP; // use param
    bool     bUseStrongIntraSmoothing; // use param
    bool     bTemporalMVPEnabled;
    bool     bEmitVUITimingInfo;
    bool     bEmitVUIHRDInfo;

    Window   conformanceWindow;
    VUI      vuiParameters;
    bool     sps_extension_flag;

#if ENABLE_MULTIVIEW
    int      setSpsExtOrMaxSubLayersMinus1;
    int      spsInferScalingListFlag;
    int      maxViews;
    bool     vui_parameters_present_flag;
#endif

    SPS()
    {
        memset(this, 0, sizeof(*this));
    }

    ~SPS()
    {
        X265_FREE(cuOffsetY);
        X265_FREE(cuOffsetC);
        X265_FREE(buOffsetY);
        X265_FREE(buOffsetC);
    }
};

struct PPS
{
    uint32_t maxCuDQPDepth;

    int      chromaQpOffset[2];      // use param
    int      deblockingFilterBetaOffsetDiv2;
    int      deblockingFilterTcOffsetDiv2;

    bool     bUseWeightPred;         // use param
    bool     bUseWeightedBiPred;     // use param
    bool     bUseDQP;
    bool     bConstrainedIntraPred;  // use param

    bool     bTransquantBypassEnabled;  // Indicates presence of cu_transquant_bypass_flag in CUs.
    bool     bTransformSkipEnabled;     // use param
    bool     bEntropyCodingSyncEnabled; // use param
    bool     bSignHideEnabled;          // use param

    bool     bDeblockingFilterControlPresent;
    bool     bPicDisableDeblockingFilter;

    int      numRefIdxDefault[2];
    bool     pps_slice_chroma_qp_offsets_present_flag;

    bool     pps_extension_flag;
    int      maxViews;

    int      profileIdc;
};

struct WeightParam
{
    // Explicit weighted prediction parameters parsed in slice header,
    uint32_t log2WeightDenom;
    int      inputWeight;
    int      inputOffset;
    int      wtPresent;

    /* makes a non-h265 weight (i.e. fix7), into an h265 weight */
    void setFromWeightAndOffset(int w, int o, int denom, bool bNormalize)
    {
        inputOffset = o;
        log2WeightDenom = denom;
        inputWeight = w;
        while (bNormalize && log2WeightDenom > 0 && (inputWeight > 127))
        {
            log2WeightDenom--;
            inputWeight >>= 1;
        }

        inputWeight = X265_MIN(inputWeight, 127);
    }
};

#define SET_WEIGHT(w, b, s, d, o) \
    { \
        (w).inputWeight = (s); \
        (w).log2WeightDenom = (d); \
        (w).inputOffset = (o); \
        (w).wtPresent = (b); \
    }

class Slice
{
public:

    const SPS*  m_sps;
    const PPS*  m_pps;
    Frame*      m_refFrameList[2][MAX_NUM_REF + 1];
    PicYuv*     m_refReconPicList[2][MAX_NUM_REF + 1];

    WeightParam m_weightPredTable[2][MAX_NUM_REF][3]; // [list][refIdx][0:Y, 1:U, 2:V]
    MotionReference (*m_mref)[MAX_NUM_REF + 1];
    RPS         m_rps;

    NalUnitType m_nalUnitType;
    SliceType   m_sliceType;
    SliceType   m_origSliceType;
    int         m_sliceQp;
    int         m_chromaQpOffset[2];
    int         m_poc;
    int         m_lastIDR;
    int         m_rpsIdx;

    uint32_t    m_colRefIdx;       // never modified

    int         m_numRefIdx[2];
    int         m_refPOCList[2][MAX_NUM_REF + 1];

    uint32_t    m_maxNumMergeCand; // use param
    uint32_t    m_endCUAddr;

    bool        m_bCheckLDC;       // TODO: is this necessary?
    bool        m_sLFaseFlag;      // loop filter boundary flag
    bool        m_colFromL0Flag;   // collocated picture from List0 or List1 flag
    int         m_bUseSao;

    int         m_iPPSQpMinus26;
    int         numRefIdxDefault[2];
    int         m_iNumRPSInSPS;
    const x265_param *m_param;
    int         m_fieldNum;
    Frame*      m_mcstfRefFrameList[2][MAX_MCSTF_TEMPORAL_WINDOW_LENGTH];

#if  ENABLE_SCC_EXT
    Frame*      m_lastEncPic;
    bool        m_useIntegerMv;
#endif
    bool        m_bTemporalMvp;

    Slice()
    {
        m_lastIDR = 0;
        m_sLFaseFlag = true;
        m_numRefIdx[0] = m_numRefIdx[1] = 0;
        memset(m_refFrameList, 0, sizeof(m_refFrameList));
        memset(m_refReconPicList, 0, sizeof(m_refReconPicList));
        memset(m_refPOCList, 0, sizeof(m_refPOCList));
        disableWeights();
        m_iPPSQpMinus26 = 0;
        numRefIdxDefault[0] = 1;
        numRefIdxDefault[1] = 1;
        m_rpsIdx = -1;
        m_chromaQpOffset[0] = m_chromaQpOffset[1] = 0;
        m_fieldNum = 0;
#if  ENABLE_SCC_EXT
        m_lastEncPic = NULL;
        m_useIntegerMv = false;
#endif
        m_bTemporalMvp = false;
    }

    void disableWeights();

#if ENABLE_MULTIVIEW
    void setRefPicList(PicList& picList, int viewId, PicList& refPicSetInterLayer0, PicList& refPicSetInterLayer1);
    void createInterLayerReferencePictureSet(PicList& picList, PicList& refPicSetInterLayer0, PicList& refPicSetInterLayer1);
#else
    void setRefPicList(PicList& picList, int viewId);
#endif

#if  ENABLE_SCC_EXT
    bool isOnlyCurrentPictureAsReference() const;
#endif

    bool getRapPicFlag() const
    {
        return m_nalUnitType == NAL_UNIT_CODED_SLICE_IDR_W_RADL
            || m_nalUnitType == NAL_UNIT_CODED_SLICE_IDR_N_LP
            || m_nalUnitType == NAL_UNIT_CODED_SLICE_CRA;
    }
    bool getIdrPicFlag() const
    {
        return m_nalUnitType == NAL_UNIT_CODED_SLICE_IDR_W_RADL
            || m_nalUnitType == NAL_UNIT_CODED_SLICE_IDR_N_LP;
    }
    bool isIRAP() const   { return m_nalUnitType >= 16 && m_nalUnitType <= 23; }

    bool isIntra()  const { return m_sliceType == I_SLICE; }

    bool isInterB() const { return m_sliceType == B_SLICE; }

    bool isInterP() const { return m_sliceType == P_SLICE; }

    uint32_t realEndAddress(uint32_t endCUAddr) const;
};

}

#endif // ifndef X265_SLICE_H
